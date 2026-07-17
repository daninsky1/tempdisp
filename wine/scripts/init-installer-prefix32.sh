#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
readonly PREFIX="$PROJECT_ROOT/wine/prefix"
readonly LOG="$PROJECT_ROOT/wine/logs/wineboot-installer32.log"
readonly ISOLATION_LOG="$PROJECT_ROOT/wine/logs/isolation-wineboot-installer32.log"
readonly TEMP_DIR="$PROJECT_ROOT/wine/tmp/wineboot-installer32"

if ((EUID == 0)); then
    printf 'Refusing to initialize Wine as root.\n' >&2
    exit 1
fi
if [[ -e "$PREFIX/system.reg" || -e "$PREFIX/user.reg" ]]; then
    printf 'Installer prefix already initialized: %s\n' "$PREFIX" >&2
    exit 1
fi
for output in "$LOG" "$ISOLATION_LOG"; do
    if [[ -e "$output" || -L "$output" ]]; then
        printf 'Refusing to overwrite prefix artifact: %s\n' "$output" >&2
        exit 1
    fi
done

mkdir -p "$PREFIX" "$TEMP_DIR" "$(dirname -- "$LOG")"
export WINEPREFIX="$PREFIX"
export WINEARCH=win32
export WINEDEBUG=-all
export WINESERVER=/usr/lib/i386-linux-gnu/wine/wineserver
export TMPDIR="$TEMP_DIR"

printf 'prefix=%s\narchitecture=win32\nstart_utc=%s\n' \
    "$PREFIX" "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" >"$LOG"
set +e
"$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$ISOLATION_LOG" -- \
    "$SCRIPT_DIR/run-wine-and-wait.sh" --stdout-log "$LOG" --stderr-log "$LOG" -- \
    wine32 wineboot --init
status=$?
set -e
printf 'end_utc=%s\nexit_status=%d\n' \
    "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$status" >>"$LOG"

if ((status == 0)) && [[ -f "$PREFIX/system.reg" ]] && \
   grep -q '^#arch=win32' "$PREFIX/system.reg" && \
   [[ -f "$PREFIX/drive_c/windows/system32/kernel32.dll" ]]; then
    printf 'prefix_validation=PASS\n' >>"$LOG"
else
    printf 'prefix_validation=FAIL\n' >>"$LOG"
    ((status == 0)) && status=65
fi
exit "$status"
