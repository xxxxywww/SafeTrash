# SafeTrash v3 — Linux 스마트 휴지통

이예원 (2023100273) · 시스템프로그래밍 1인 프로젝트

SafeTrash는 Linux에서 일반 파일을 즉시 삭제하지 않고 사용자 전용 휴지통으로 이동하여 복구할 수 있는 C11 기반 CLI 도구이다. 목록, 복원, 영구 삭제와 동시 접근 제어 및 중단 복구를 지원한다. 교수님 시연 피드백에 따라 설치와 휴지통 용량 관리 기능을 추가했다.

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

`make`는 일반 실행 파일 `safetrash`를 생성한다. `make test`는 테스트용 `safetrash-test`도 빌드하고 명세의 23개 테스트를 실행한다. 모든 테스트는 개인 파일과 분리된 임시 HOME을 사용한다. `bash tests/demo.sh`는 단계마다 Enter를 받아 시연하고, `DEMO_AUTO=1 bash tests/demo.sh`는 자동 진행한다. 시연용 임시 HOME은 결과 확인을 위해 남겨 두며 경로를 마지막에 출력한다. 결과 JSON은 `tests/results.json`에 덮어쓴다. `PARTIAL`/`SKIP`은 완전 통과가 아니다. `make test`의 종료 코드 0은 FAIL 없음만 의미한다.

## 명령어

```bash
./safetrash delete PATH
./safetrash list
./safetrash restore ID
./safetrash purge ID
./safetrash capacity
./safetrash capacity 100
./safetrash capacity off
```

일반 파일만, 휴지통과 같은 장치(st_dev)에서 지원한다. 디렉터리 및 마지막 경로 요소가 심볼릭 링크인 경우 거부한다. 영구 삭제는 실제 파일을 제거하므로 시연용 파일에만 적용한다. `purge`에서 y와 Enter로 확정, n 또는 EOF로 취소한다. 목록 시각은 UTC이며 ID는 32자리 16진수다. 종료 코드: 0 성공(취소 포함), 1 작업 오류, 2 사용법 오류, 128+시그널 번호(SIGINT 130 / SIGTERM 143).

## 코드 구조

| 파일 | 구현 |
|---|---|
| src/main.c | 명령 파싱, 저장소 초기화, 시그널, 정리 |
| src/trash.c | delete/list/restore/purge 및 자동 영구 삭제 공통 처리 |
| src/capacity.c | 용량 설정, 사용량 합산, 오래된 항목 정리 |
| install.sh | CLI 빌드 및 사용자 경로 설치 |
| src/lock.c | fcntl 공통 배타 잠금 |
| src/metadata.c | ID 예약, 길이 기반 메타데이터, 원자적 갱신 |
| src/recovery.c | PENDING 상태 검사 및 복구 |
| src/io.c | 부분 read/write, EINTR, 디렉터리 fsync, 테스트 중단 지점 |
| include/safetrash.h | 구조체, 상태 및 함수 선언 |
| tests/run_tests.py | 테스트 명세 23개 자동 실행 |
| tests/demo.sh | 시연 순서 자동화 |

## 설치 및 실제 사용 (교수님 피드백 반영 1)

Ubuntu 또는 WSL2에서 GCC와 Make를 설치하고 저장소를 내려받는다.

```bash
sudo apt update
sudo apt install build-essential
git clone https://github.com/xxxxywww/SafeTrash.git
cd SafeTrash
bash install.sh
export PATH="$HOME/.local/bin:$PATH"
safetrash --help
```

이미 압축을 푼 상태라면 clone 없이 프로젝트 폴더에서 `bash install.sh`를 실행한다. 스크립트는 일반 빌드만 생성하여 `~/.local/bin/safetrash`에 설치한다. 관리자 권한을 요구하지 않으며 셸 설정도 자동 변경하지 않는다. PATH를 영구 적용하려면 위 export 줄을 사용자 셸 설정 파일에 직접 추가한다. 재설치하면 실행 파일만 갱신한다. 별도 경로는 `PREFIX=/절대경로 bash install.sh`로 지정할 수 있다. 설치 제거는 `rm -- "$HOME/.local/bin/safetrash"`로 실행 파일만 제거한다. 휴지통 데이터는 그대로 유지된다.

## 휴지통 용량 관리 (교수님 피드백 반영 2)

```bash
safetrash capacity          # 사용량 및 한도 조회 (bytes)
safetrash capacity 100      # 100 MiB = 104857600 bytes
safetrash capacity off      # 제한 해제
```

- 기본은 무제한이며 사용자가 양의 정수 MiB 값을 지정했을 때만 자동 영구 삭제가 활성화된다. 설정은 `$HOME/.safetrash/capacity` (0600)에 바이트 단위로 저장된다.
- 실제 보관 파일의 논리적 크기(`stat.st_size`) 합계를 계산한다. 메타데이터·파일시스템 할당 블록·여유 디스크 공간은 한도에 포함하지 않는다.
- 새 파일이 한도보다 크면 원본과 기존 보관 파일을 바꾸지 않고 거부한다. 현재 사용량보다 낮은 한도 설정도 거부한다.
- 사용량이 한도와 같으면 유지한다. 초과하면 신규 파일의 이동 및 ACTIVE 기록 완료 후 기존 항목을 오래된 삭제 시각 순서로 정리한다. 시각은 나노초까지 비교하고 동일하면 ID 순으로 정렬한다.
- 신규 파일은 자동 정리 대상에서 제외되며 자동 삭제 ID는 stderr로 출력된다. 정리는 기존 PURGE_PENDING → unlink → 기록 제거 경로를 재사용한다.
- 전체 작업은 공통 잠금으로 보호한다. 기존 데이터 또는 설정 손상이 발견되면 자동 정리를 시작하지 않는다. 한도를 활성화하면 오래된 항목이 별도 확인 없이 **영구 삭제**되므로 필요 파일은 먼저 복원한다.
- 강제 종료나 I/O 오류 시 사용량이 일시적으로 한도를 초과할 수 있다. 다음 실행은 미완료 기록을 복구하고, 다음 정상 delete에서 용량 관리를 다시 적용한다. 이미 영구 삭제된 항목은 롤백되지 않는다.

## 교수님 피드백 반영 내역

| 피드백 | 반영 내용 | 검증 |
|---|---|---|
| 설치/다운로드 편의성 | GitHub clone 및 install.sh로 사용자 단위 설치 | TEST-16 |
| 휴지통 용량 관리 | capacity 명령과 한도 초과 시 오래된 항목 자동 정리 | TEST-17~23 |

## 저장 및 복구

`$HOME/.safetrash`와 `files/`, `info/`는 소유자 전용 0700, `.lock`과 메타데이터는 0600으로 관리한다. `.lock`은 삭제하거나 교체하지 않는다. 모든 명령은 공통 잠금 획득 후 복구를 먼저 실행한다. ID 예약용 `.reserve-*`와 기록 저장용 `.tmp-*`는 잠금 하에서 사용한다. 다음 실행에서 남은 임시 기록만 정리한다. 메타데이터는 고정 헤더(매직 값, 상태, 삭제 시각(초·나노초), 경로 바이트 길이)와 실제 경로 바이트를 저장한다. 기존 v2 기록의 나노초 필드는 0으로 취급한다. 현재 실행 환경의 바이너리 형식이며 다른 아키텍처로 저장소를 옮기는 기능은 없다.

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

2026-12-19 Debian 13 / Linux 6.18.64 / GCC 14.2.0 / Python 3.12.16에서 v3 테스트 23개 실행: **22 PASS, 0 FAIL, 1 PARTIAL, 0 SKIP**. 신규 TEST-16~23은 모두 통과했다. TEST-15는 권한 오류·원본 보존·후속 명령 실행을 확인했으나 실행 환경의 ptrace 제한으로 strace FD 추적만 미검증이다. 사용자 WSL에서 strace 설치 후 make test로 재검증한다. v2 시연 캡처의 15 PASS는 v3 결과와 별개이다.

외부 프로그램의 파일·저장소 동시 변경, 손상 기록 자동 수리, 실제 전원 장애, 디렉터리 및 다른 장치 이동은 지원 또는 보장하지 않는다. 논리적 크기 기준 용량 제한은 디스크 여유 공간 확보 보장이 아니다. 동일 사용자가 저장소를 수동 변경하지 않는다는 전제이다.

기존 SafeTrash 발표자료(PPTX)는 v2 당시의 발표 및 시연 기록을 보존한 자료이다. v3 교수님 피드백 반영 내용과 최신 테스트 결과는 이 README, 사용자 시나리오 v3, 명세서 v3, 시연 가이드 및 테스트 로그를 기준으로 한다.

## 시연 재현

프로젝트 루트에서 아래 명령을 실행한다. 각 단계에서 Enter로 진행하거나 자동 모드를 사용한다.

```bash
bash tests/demo.sh
DEMO_AUTO=1 bash tests/demo.sh
```

| 시연 상황 | 스크립트 단계 | 결과 확인 |
|---|---|---|
| 정상 실행 및 검증 | 1 | delete → list → restore, 원본 내용 동일 |
| 잘못된 입력 | 2 | 충돌·없는 경로·잘못된 ID 거부 및 데이터 보존 |
| 영구 삭제 | 3 | 취소 시 보존, 확정 시 삭제 |
| 동시 실행 | 4 | 서로 다른 ID 및 File A/B 내용 보존 |
| 중단 및 복구 | 5 | SIGKILL 후 재실행, 목록 복구 및 파일 복원 |
| 설치 및 용량 관리 | 6 | 설치 경로에서 실행, oldest 항목 정리, 최종 900,000바이트 |
| 전체 테스트 | 7 | 23개 테스트 결과 출력 |

## 최종 제출 문서

- [사용자 시나리오](docs/SafeTrash_user-scenario_v3.md)
- [요구사항·기능·테스트 명세](docs/SafeTrash_spec_v3.xlsx)
- [최종 보고서 PDF](docs/SafeTrash_report.pdf) / [LaTeX 원본](docs/SafeTrash_report.tex)
- 유스케이스·시퀀스 다이어그램 및 시연 캡처: docs/
- 기존 발표자료: slides/
- [시연 절차](DEMO_GUIDE.md) 및 테스트 결과: tests/

보고서는 XeLaTeX를 사용한다. TeX Live의 XeLaTeX 및 ko.TeX를 설치한 환경(또는 Noto CJK 글꼴이 설치된 XeLaTeX 환경)에서 다음 명령으로 목차를 포함한 PDF를 재생성할 수 있다.

```bash
cd docs
xelatex -halt-on-error SafeTrash_report.tex
xelatex -halt-on-error SafeTrash_report.tex
```

이 프로젝트는 DB를 사용하지 않으며 별도 데이터베이스 설정이나 초기 데이터 입력이 필요하지 않다.
