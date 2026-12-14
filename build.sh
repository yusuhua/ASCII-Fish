#!/usr/bin/env bash
# Build ascii-fish -> merge 16MB flash binary -> copy to Windows Desktop
# Usage: bash build.sh [windows-user]
if [ "${BASH_SOURCE[0]:-}" != "$0" ]; then
    bash "${BASH_SOURCE[0]}" "$@"
    return $?
fi

set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

DEFAULT_TARGET="esp32s3"
TARGET="${IDF_TARGET:-}"
CACHED_TARGET=""
if [ -f build/CMakeCache.txt ]; then
    CACHED_TARGET="$(sed -n 's/^IDF_TARGET:STRING=//p' build/CMakeCache.txt | head -n 1)"
fi

if [ -n "$TARGET" ] && [ -n "$CACHED_TARGET" ] && [ "$TARGET" != "$CACHED_TARGET" ]; then
    echo "[ERROR] Project configured for $CACHED_TARGET, conflicts with IDF_TARGET=$TARGET" >&2
    echo "        Run: idf.py set-target $TARGET" >&2
    exit 1
fi

TARGET="${TARGET:-${CACHED_TARGET:-$DEFAULT_TARGET}}"
NAME="$(sed -n 's/^project[[:space:]]*(\([^ )]*\).*/\1/p' CMakeLists.txt | tail -n 1)"
WIN_USER="${1:-}"
if [ -z "$WIN_USER" ]; then
    WIN_USER="$(cmd.exe /c 'echo %USERNAME%' 2>/dev/null | tr -d '\r' || true)"
fi
OUT_DIR="${OUT_DIR:-/mnt/c/Users/$WIN_USER/Desktop/$NAME}"

if [ -z "$NAME" ]; then
    echo "[ERROR] Failed to parse project name from CMakeLists.txt" >&2
    exit 1
fi

IDF_ACTIVATE="${IDF_ACTIVATE:-$HOME/.espressif/tools/activate_idf_v5.5.4.sh}"

if [ -n "${IDF_PATH:-}" ] && [ -n "${IDF_TOOLS_PATH:-}" ] && command -v idf.py >/dev/null 2>&1; then
    idf() { idf.py "$@"; }
else
    if [ ! -f "$IDF_ACTIVATE" ]; then
        echo "[ERROR] IDF activate script not found: $IDF_ACTIVATE" >&2
        exit 1
    fi
    idf() { IDF_ACT="$IDF_ACTIVATE" bash -c 'source "$IDF_ACT" 1>&2; idf.py "$@"' bash "$@"; }
fi

echo
echo "==== Start: $(date) ===="
echo " Target : $TARGET"
echo " App    : $NAME"
echo " Output : ${WIN_USER:+$OUT_DIR}"
echo

if [ ! -f build/CMakeCache.txt ]; then
    idf set-target "$TARGET"
fi

rm -f build/merged-binary.bin
idf -DIDF_TARGET="$TARGET" merge-bin

if [ -n "$WIN_USER" ]; then
    mkdir -p "$OUT_DIR"
    cp build/merged-binary.bin "$OUT_DIR/main.bin"
    cp "build/$NAME.bin"       "$OUT_DIR/$NAME.bin"
fi

echo
echo "==== Finish: $(date) ===="
