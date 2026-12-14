# SafeTrash v2 — Linux 스마트 휴지통

이예원 (2023100273) · 시스템프로그래밍 1인 프로젝트

## 실행 환경

Linux 또는 Windows의 WSL2 Ubuntu. GCC, GNU Make, Python 3, Bash가 필요하다. `renameat2(RENAME_NOREPLACE)`를 지원하는 Linux 커널과 파일시스템이 필요하다. Windows의 `/mnt/c` 대신 WSL 내부의 `~/` 또는 `/tmp`에서 실습하는 것을 권장한다.

```bash
# Ubuntu/WSL에서 필요한 경우 설치
sudo apt update
sudo apt install build-essential python3 strace unzip
# ZIP 압축을 풀고 SafeTrash 디렉터리로 이동한 후
make clean
make
./safetrash --help
make test
bash tests/demo.sh
```

`make`는 일반 실행 파일 `safetrash`를 생성한다. `make test`는 테스트용 `safetrash-test`도 빌드하고 명세의 15개 테스트를 실행한다. 모든 테스트는 개인 파일과 분리된 임시 HOME을 사용한다. `bash tests/demo.sh`는 단계마다 Enter를 받아 시연하고, `DEMO_AUTO=1 bash tests/demo.sh`는 자동 진행한다. 시연용 임시 HOME은 결과 확인을 위해 남겨 두며 경로를 마지막에 출력한다. 결과 JSON은 `tests/results.json`에 덮어쓴다. `PARTIAL`/`SKIP`은 완전 통과가 아니다. `make test`의 종료 코드 0은 FAIL 없음만 의미한다.

## 명령어

```bash
./safetrash delete PATH
./safetrash list
./safetrash restore ID
./safetrash purge ID
```

일반 파일만, 휴지통과 같은 장치(st_dev)에서 지원한다. 디렉터리 및 마지막 경로 요소가 심볼릭 링크인 경우 거부한다. 영구 삭제는 실제 파일을 제거하므로 시연용 파일에만 적용한다. `purge`에서 y와 Enter로 확정, n 또는 EOF로 취소한다. 목록 시각은 UTC이며 ID는 32자리 16진수다. 종료 코드: 0 성공(취소 포함), 1 작업 오류, 2 사용법 오류, 128+시그널 번호(SIGINT 130 / SIGTERM 143).

## 코드 구조

| 파일 | 구현 |
|---|---|
| src/main.c | 명령 파싱, 저장소 초기화, 시그널, 정리 |
| src/trash.c | delete/list/restore/purge |
| src/lock.c | fcntl 공통 배타 잠금 |
| src/metadata.c | ID 예약, 길이 기반 메타데이터, 원자적 갱신 |
| src/recovery.c | PENDING 상태 검사 및 복구 |
| src/io.c | 부분 read/write, EINTR, 디렉터리 fsync, 테스트 중단 지점 |
| include/safetrash.h | 구조체, 상태 및 함수 선언 |
| tests/run_tests.py | 테스트 명세 15개 자동 실행 |
| tests/demo.sh | 시연 순서 자동화 |

## 저장 및 복구

`$HOME/.safetrash`와 `files/`, `info/`는 소유자 전용 0700, `.lock`과 메타데이터는 0600으로 관리한다. `.lock`은 삭제하거나 교체하지 않는다. 모든 명령은 공통 잠금 획득 후 복구를 먼저 실행한다. ID 예약용 `.reserve-*`와 기록 저장용 `.tmp-*`는 잠금 하에서 사용한다. 다음 실행에서 남은 임시 기록만 정리한다. 메타데이터는 고정 헤더(매직 값, 상태, 삭제 시각, 경로 바이트 길이)와 실제 경로 바이트를 저장한다. 현재 실행 환경의 바이너리 형식이며 다른 아키텍처로 저장소를 옮기는 기능은 없다.

- 삭제: DELETE_PENDING 저장 → rename → 디렉터리 동기화 → ACTIVE 저장.
- 복원: RESTORE_PENDING 저장 → renameat2(RENAME_NOREPLACE) → 디렉터리 동기화 → 기록 제거.
- 영구 삭제: 사용자 확인 → PURGE_PENDING 저장 → unlink → 디렉터리 동기화 → 기록 제거.
- 복구: 보관 파일이 남아 있으면 ACTIVE로 복구한다. 파일이 이동되거나 영구 삭제되어 없으면 상태와 원본 존재 여부를 확인하여 기록을 정리한다. 손상 또는 모호한 기록은 보존하고 오류를 보고한다.

SIGINT/SIGTERM 핸들러는 플래그만 설정한다. 진행 중인 상태 전환은 가능한 안전한 경계까지 완료하고 FD와 잠금을 정리한다. SIGKILL은 처리할 수 없으므로 재실행 복구로 대응한다. 자식 프로세스와 별도 IPC 객체는 C 프로그램에서 만들지 않는다. 테스트 스크립트만 외부 프로세스를 생성하고 회수한다.

## 테스트 빌드 전용 기능

```bash
make safetrash-test
SAFETRASH_TEST_STOP=delete-after-move ./safetrash-test delete PATH
# 다른 터미널에서 출력된 PID를 대상으로 kill -KILL PID
```

지원 지점: `delete-after-move`, `restore-after-move`, `purge-after-unlink`. `SAFETRASH_TEST_IO=1`은 메타데이터 읽기/쓰기에 최대 3바이트 및 EINTR를 주입한다. 일반 빌드에는 이 기능이 포함되지 않는다. SIGKILL 테스트는 프로세스 중단 복구 검증이며 실제 전원 차단 실험은 아니다.

## 검증 결과 및 제한

Debian 13 / Linux 6.18.64 / GCC 14.2.0에서 14 PASS, 0 FAIL, 1 PARTIAL. TEST-15는 권한 오류, 원본 보존 및 후속 명령 실행을 확인했으나 strace 미설치로 명세의 FD 추적이 남았다. Ubuntu에서 strace 설치 후 `make test`를 다시 실행해 결과를 확인하고 명세서의 TEST-15를 실제 결과에 맞게 갱신한다. 사용자의 실제 PC 및 WSL 환경은 아직 검증하지 않았다. 전원 장애, 외부 프로그램의 원본/저장소 동시 변경, 손상 기록 자동 수리, 디렉터리·다른 장치 이동은 지원 또는 보장하지 않는다. 동일 사용자가 저장소를 수동 변경하지 않는다는 전제다.
