#!/usr/bin/env bash
# 시연은 개인 파일과 분리된 임시 HOME에서만 수행한다.
set -euo pipefail
BASE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
make -C "$BASE" clean
make -C "$BASE" all safetrash-test
export HOME=$(mktemp -d "${TMPDIR:-/tmp}/safetrash-demo.XXXXXX")
cd "$HOME"
S="$BASE/safetrash"; T="$BASE/safetrash-test"
# 테스트용 환경변수의 외부 영향을 제거한다.
unset SAFETRASH_TEST_STOP SAFETRASH_TEST_IO
PID=''
cleanup(){ if [[ -n $PID ]]; then kill -KILL "$PID" 2>/dev/null || true; wait "$PID" 2>/dev/null || true; fi; printf '\n시연용 HOME: %s (확인 후 직접 정리)\n' "$HOME"; }
trap cleanup EXIT
step(){ printf '\n===== %s =====\n' "$1"; if [[ ${1:-} && ${DEMO_AUTO:-0} != 1 && -t 0 ]]; then read -r -p 'Enter를 누르면 시작합니다. ' _; fi; }
cmd(){ printf '+ '; printf '%q ' "$@"; printf '\n'; "$@"; }
fail(){ if cmd "$@"; then echo '예상과 달리 성공함' >&2; exit 1; else echo '예상된 오류 반환'; fi; }
del(){ local out; printf '+ safetrash delete %q\n' "$1" >&2; out=$("$S" delete "$1"); printf '%s\n' "$out" >&2; printf '%s\n' "${out##* }"; }
step '1. 정상 삭제 / 목록 / 복원'
printf 'Hello SafeTrash\n' > report.txt
cmd cat report.txt
ID=$(del report.txt)
test ! -e report.txt
cmd "$S" list
cmd cat "$HOME/.safetrash/files/$ID"
cmd "$S" restore "$ID"
cmd cat report.txt
cmd "$S" list
step '2. 복원 충돌 및 잘못된 입력'
ID=$(del report.txt)
printf 'New file\n' > report.txt
fail "$S" restore "$ID"
cmd cat report.txt
cmd cat "$HOME/.safetrash/files/$ID"
fail "$S" delete missing.txt
fail "$S" delete .
fail "$S" restore invalid_id
cmd mv report.txt new_report.txt
cmd "$S" restore "$ID"
cmd cat report.txt new_report.txt
step '3. 영구 삭제 취소 / 확정'
ID=$(del new_report.txt)
printf 'n\n' | cmd "$S" purge "$ID"
cmd "$S" list
printf 'y\n' | cmd "$S" purge "$ID"
fail "$S" restore "$ID"
step '4. 두 프로세스 동시 삭제'
mkdir folder1 folder2
printf 'File A\n' > folder1/test.txt
printf 'File B\n' > folder2/test.txt
cmd "$S" delete folder1/test.txt & P1=$!
cmd "$S" delete folder2/test.txt & P2=$!
wait "$P1"; wait "$P2"
cmd "$S" list
while IFS=$'\t' read -r id time path; do
    [[ $id == ID ]] && continue
    cmd "$S" restore "$id"
done < <("$S" list)
cmd cat folder1/test.txt folder2/test.txt
step '5. 이동 직후 SIGKILL / 재실행 복구'
printf 'Crash recovery data\n' > crash.txt
printf '+ SAFETRASH_TEST_STOP=delete-after-move safetrash-test delete crash.txt &\n'
SAFETRASH_TEST_STOP=delete-after-move "$T" delete crash.txt & PID=$!
for ((j=0;j<100;j++)); do
    state=$(ps -o stat= -p "$PID" || true)
    [[ $state == T* ]] && break
    sleep .05
done
[[ $state == T* ]]
cmd kill -KILL "$PID"
wait "$PID" 2>/dev/null || true; PID=''
cmd "$S" list
ID=$("$S" list | awk 'NR==2 {print $1}')
[[ -n $ID ]]
cmd "$S" restore "$ID"
cmd cat crash.txt
step '6. 교수님 피드백: 설치 및 용량 관리'
cmd env PREFIX="$HOME/.local" bash "$BASE/install.sh"
export PATH="$HOME/.local/bin:$PATH"
cmd safetrash --help
cmd safetrash capacity
cmd safetrash capacity 1
for name in old middle newest; do
    head -c 450000 /dev/zero > "$name.txt"
    cmd safetrash delete "$name.txt"
done
cmd safetrash list
cmd safetrash capacity
cmd safetrash capacity off
step '7. 전체 자동 테스트 (23개)'
cmd make -C "$BASE" test
printf '\n시연 종료. 테스트 결과는 tests/results.json에 기록됩니다.\n'
