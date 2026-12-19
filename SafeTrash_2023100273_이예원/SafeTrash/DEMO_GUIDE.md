# SafeTrash v3 최종 시연 가이드

시스템프로그래밍 · 2023100273 이예원 · 권장 5~7분 (교수 지정 시간은 공지에 없음)

## 0. 시연 전 준비 (Windows 기준)

WSL이 없다면 관리자 PowerShell에서 `wsl --install -d Ubuntu` 실행 후 안내에 따라 재부팅·초기 설정한다. 이미 Ubuntu가 있으면 실행한다. ZIP을 압축 해제한 `SafeTrash` 폴더를 WSL의 홈 디렉터리로 복사한다. 예를 들어 Windows 다운로드 폴더의 압축 해제 경로를 확인한 뒤 `cp -r "/mnt/c/Users/윈도우계정/Downloads/SafeTrash" ~/`를 실행한다. 실제 계정명과 폴더 경로로 바꿔야 한다. `cd ~/SafeTrash`로 이동한 후 아래 명령을 실행한다.

```bash
sudo apt update
sudo apt install build-essential python3 strace
make clean
make
make test
```

TEST-23까지 확인하고 `docs/SafeTrash_spec_v3.xlsx`의 Test 시트 실제 결과와 통과 여부를 자신의 실행 결과에 맞게 수정한다. 수업 전 실행이 완료되어야 한다.

## 1. 시연 시작

```bash
bash tests/demo.sh
```

각 단계에서 설명하고 Enter를 누르면 된다. 명령어 및 결과가 출력된다. 스크립트는 개인 HOME을 변경하지 않으며 실행 중에만 별도의 임시 HOME을 사용한다.

| 단계 | 화면에 표시되는 결과 | 발표할 설명 |
|---|---|---|
| 빌드 | GCC 컴파일 명령 / 실행 파일 생성 | C 언어와 Linux 시스템 호출을 기반으로 구현했습니다. |
| 1 정상 삭제·복원 | 원본 내용, 고유 ID, 목록, 보관 파일, 복원 내용 | rename으로 이동하고 원본 경로와 삭제 시간을 기록합니다. 복원 후 파일 내용이 동일하며 목록에서 제거됩니다. |
| 2 예외 | File exists, 잘못된 경로·ID 오류, 기존/보관 내용 | renameat2의 RENAME_NOREPLACE를 사용해 기존 파일을 덮어쓰지 않습니다. 충돌을 해소하면 다시 복원할 수 있습니다. |
| 3 영구 삭제 | n 취소, y 확정, 복원 실패 | 확인 입력이 있을 때만 unlink로 영구 삭제합니다. |
| 4 동시 실행 | 서로 다른 ID, File A/B 각각 복원 | 두 프로세스가 공통 .lock에 fcntl 배타 잠금을 획득해 저장소 접근을 직렬화합니다. |
| 5 비정상 종료 | TEST STOP, SIGKILL, recovered, 복원 내용 | 이동 전에 PENDING 상태를 기록하므로 프로세스가 강제 종료되어도 다음 실행에서 실제 파일을 확인해 기록을 복구합니다. |
| 6 설치 및 용량 관리 | 사용자 단위 설치, capacity 사용량 및 자동 정리 ID | 교수님 피드백에 따라 일반 CLI 설치와 오래된 파일 자동 정리를 추가했습니다. |
| 7 전체 테스트 | 23개 결과, PASS/FAIL/PARTIAL/SKIP | 부분 I/O, EINTR, 시그널, 다른 파일시스템, 권한 오류도 별도 자동 테스트로 확인합니다. |

## 2. 시작 및 마무리 대본

안녕하세요. 2023100273 이예원입니다. SafeTrash는 Linux에서 실수로 삭제한 파일을 복구할 수 있도록 만든 명령행 휴지통 도구입니다. 일반 파일을 사용자 전용 저장소로 이동하며, 목록 조회와 복원, 영구 삭제 기능을 제공합니다. 정상 동작뿐만 아니라 동시 접근과 비정상 종료에서도 데이터 손실을 최소화하도록 설계했습니다. 지금부터 컴파일과 주요 기능, 예외 처리, 중단 복구를 시연하겠습니다.

(각 단계에서는 위 표의 설명을 읽고 실제 화면을 확인합니다.)

정리하면 SafeTrash는 파일 이동과 메타데이터 기록, 공통 잠금, 상태 기반 복구를 결합한 시스템 도구입니다. 자식 프로세스나 별도의 IPC 객체는 생성하지 않으며, 파일 디스크립터와 잠금을 정리하도록 구현했습니다. 자동 테스트 결과는 화면과 테스트 명세서에 기록했습니다. 이상으로 시연을 마치겠습니다.

## 3. 직접 명령을 입력해야 하는 경우

프로젝트 폴더에서 실행 파일 경로를 저장한 뒤 별도의 HOME을 사용하는 서브셸을 시작한다.

```bash
make clean && make && make safetrash-test
export S="$PWD/safetrash" T="$PWD/safetrash-test"
bash
export HOME="$(mktemp -d /tmp/safetrash-demo.XXXXXX)"
cd "$HOME"
printf 'Hello SafeTrash\n' > report.txt
"$S" delete report.txt
"$S" list
ID=$("$S" list | awk 'NR==2 {print $1}')
"$S" restore "$ID"
cat report.txt
"$S" list
# 충돌 검사
"$S" delete report.txt
ID=$("$S" list | awk 'NR==2 {print $1}')
echo 'new' > report.txt
"$S" restore "$ID"
cat report.txt
mv report.txt new_report.txt
"$S" restore "$ID"
# 중단 복구
SAFETRASH_TEST_STOP=delete-after-move "$T" delete report.txt &
PID=$!
# TEST STOP 메시지를 확인한 후 다음 명령 실행
kill -KILL "$PID"
wait "$PID" 2>/dev/null || true
"$S" list
ID=$("$S" list | awk 'NR==2 {print $1}')
"$S" restore "$ID"
cat report.txt
exit
```

## 4. 예상 질문

- rm과 차이? rm은 디렉터리 항목을 제거하지만 SafeTrash는 동일 파일시스템 내에서 이동하고 원래 경로를 기록한다.
- rename을 쓰는 이유? 같은 파일시스템 내의 파일 이름/위치 이동은 원자적으로 수행된다. 다른 장치의 파일은 거부한다.
- 왜 fcntl인가? 여러 프로그램 인스턴스가 같은 저장소를 공유하므로 전체 작업을 배타 잠금으로 직렬화한다. 프로세스 종료 시 잠금도 해제된다.
- 왜 PENDING을 먼저 쓰나? 기록과 파일 이동은 하나의 원자적 연산이 아니어서 중간 종료를 판별할 상태가 필요하다.
- 왜 임시 기록과 fsync인가? 기록을 다 쓰기 전에 기존 기록을 손상시키지 않도록 하고, 파일 및 디렉터리 변경의 저장 안정성을 높인다.
- EINTR는 어떻게 처리하나? read_exact/write_all은 처리한 바이트 수를 누적하고 EINTR 시 재시도하며 EOF는 별도 분기한다. 잠금 대기 중 종료 요청은 실패로 빠져나온다.
- SIGKILL을 잡을 수 있는가? 아니다. 다음 실행에서 미완료 상태를 검사한다. SIGINT/SIGTERM은 핸들러가 종료 플래그만 설정한다.
- IPC는 어디에 쓰나? 별도 IPC 객체를 만들지 않는다. 파일 잠금으로 프로세스 간 공유 저장소에 대한 접근을 보호한다.
- 제한은? 일반 파일만, 동일 파일시스템만 지원한다. 외부 프로세스의 직접 변경이나 전원 장애를 완전 보장하지 않는다.

## 5. 교수님 피드백 추가 시연

기존 시연 이후 개인 데이터와 분리된 임시 HOME에서 다음을 실행한다.

```bash
BASE="$PWD"
(
  export HOME="$(mktemp -d /tmp/safetrash-feedback.XXXXXX)"
  PREFIX="$HOME/.local" bash "$BASE/install.sh"
  export PATH="$HOME/.local/bin:$PATH"
  cd "$HOME"
  safetrash --help
  safetrash capacity
  safetrash capacity 1
  for name in old middle newest; do
    head -c 450000 /dev/zero > "$name.txt"
    safetrash delete "$name.txt"
  done
  safetrash list
  safetrash capacity
  safetrash capacity off
  echo "임시 HOME: $HOME"
)
```

예상 결과: 설치가 성공하고 세 번째 파일을 보관할 때 가장 오래된 파일 ID가 Auto-purged로 출력된다. 목록에 두 항목만 남고 최종 사용량은 900,000바이트이다. 기본은 자동 삭제 비활성화이며 한도를 설정하면 오래된 항목이 영구 삭제될 수 있다.

## 6. 제출 확인

C 소스, 헤더, Makefile, README, 테스트 코드, 시연 가이드, docs/에 시나리오 v3, 명세 v3, 최종 보고서 TEX/PDF, UML 그림과 시연 캡처를 포함하고 slides/에 기존 발표자료를 보존했다. 계정 ID도 포함되어 있다. 빌드 결과물은 제출 ZIP에서 제외하여 교수님 환경에서 재빌드하도록 구성했다. GitHub의 저장소에 제출하고 교수님 계정을 collaborator로 등록한다.
