#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
readonly PREFIX="$PROJECT_ROOT/wine/prefix"
readonly LOG="$PROJECT_ROOT/wine/logs/wineboot-init.log"
readonly ISOLATION_LOG="$PROJECT_ROOT/wine/logs/isolation-wineboot.log"
readonly TEMP_DIR="$PROJECT_ROOT/wine/tmp/wineboot"

if ((EUID == 0)); then
    printf 'Refusing to initialize Wine as root.\n' >&2
    exit 1
fi
case "$PREFIX" in
    "$PROJECT_ROOT"/wine/prefix) ;;
    *) printf 'Unsafe WINEPREFIX: %s\n' "$PREFIX" >&2; exit 1 ;;
esac
if [[ "$PREFIX" == "$HOME/.wine" || "$PREFIX" == "$HOME"/.wine/* ]]; then
    printf 'Refusing to use ~/.wine.\n' >&2
    exit 1
fi
for output in "$LOG" "$ISOLATION_LOG"; do
    if [[ -e "$output" || -L "$output" ]]; then
        printf 'Refusing to overwrite Wine initialization artifact: %s\n' "$output" >&2
        exit 1
    fi
done
if [[ -e "$PREFIX/system.reg" || -e "$PREFIX/user.reg" ]]; then
    printf 'Prefix already appears initialized: %s\n' "$PREFIX" >&2
    exit 1
fi

mkdir -p "$PREFIX" "$TEMP_DIR" "$(dirname -- "$LOG")"

export WINEPREFIX="$PREFIX"
export WINEARCH=win64
export WINEDEBUG=-all
export WINESERVER=/usr/lib/x86_64-linux-gnu/wine/wineserver
export TMPDIR="$TEMP_DIR"

{
    printf 'wine_binary=%s\n' "$(command -v wineboot)"
    printf 'wine_version_query=deferred_until_isolation_is_validated\n'
    printf 'start_utc=%s\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')"
    printf 'prefix=%s\narchitecture=win64\nnetwork=none\nprivate_dev=yes\n' "$PREFIX"
} >"$LOG"

set +e
"$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$ISOLATION_LOG" -- \
    "$SCRIPT_DIR/run-wine-and-wait.sh" --stdout-log "$LOG" --stderr-log "$LOG" -- \
    wineboot --init
status=$?
set -e

printf 'end_utc=%s\nexit_status=%d\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$status" >>"$LOG"
if ((status == 0)) && [[ -f "$PREFIX/system.reg" && -f "$PREFIX/drive_c/windows/system32/kernel32.dll" ]]; then
    printf 'prefix_validation=PASS\n' >>"$LOG"
else
    printf 'prefix_validation=FAIL\n' >>"$LOG"
    ((status == 0)) && status=65
fi
exit "$status"
