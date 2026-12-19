#!/usr/bin/env bash
# Install only the normal CLI binary for the current user.
set -euo pipefail
BASE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
PREFIX=${PREFIX:-"$HOME/.local"}
[[ "$PREFIX" == /* ]] || { echo "PREFIX must be an absolute path" >&2; exit 2; }
for tool in gcc make install mktemp mv; do
    command -v "$tool" >/dev/null || { echo "Missing dependency: $tool (Ubuntu: sudo apt install build-essential)" >&2; exit 1; }
done
make -C "$BASE" -B safetrash
BIN_DIR="$PREFIX/bin"
mkdir -p -- "$BIN_DIR"
DEST="$BIN_DIR/safetrash"
if [[ -L "$DEST" || ( -e "$DEST" && ! -f "$DEST" ) ]]; then
    echo "Refusing to replace non-regular destination: $DEST" >&2
    exit 1
fi
TMP=$(mktemp "$BIN_DIR/.safetrash-install.XXXXXX")
trap 'rm -f -- "$TMP"' EXIT
install -m 0755 -- "$BASE/safetrash" "$TMP"
mv -fT -- "$TMP" "$DEST"
printf 'Installed: %s\n' "$DEST"
printf 'If needed, add to PATH: export PATH=%q:$PATH\n' "$BIN_DIR"
printf 'Verify: safetrash --help\n'
printf 'Uninstall (keeps trash data): rm -- %q\n' "$DEST"
