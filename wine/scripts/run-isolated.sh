#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
readonly INSTALL_PREFIX="$PROJECT_ROOT/wine/prefix"
readonly PREFIX="$PROJECT_ROOT/wine/prefix-runtime64"
readonly LOG="$PROJECT_ROOT/wine/logs/run.log"
readonly DEBUG_LOG="$PROJECT_ROOT/wine/logs/wine-run-debug.log"
readonly ISOLATION_LOG="$PROJECT_ROOT/wine/logs/isolation-run.log"
readonly PROCESS_LOG="$PROJECT_ROOT/wine/logs/process-tree-run.log"
readonly STRACE_PREFIX="$PROJECT_ROOT/wine/logs/strace-run"

if ((EUID == 0)); then
    printf 'Refusing to run Wine as root.\n' >&2
    exit 1
fi
if (($# != 1)); then
    printf 'Usage: %s /absolute/path/to/installed.exe\n' "$0" >&2
    exit 2
fi

program="$1"
case "$program" in
    "$INSTALL_PREFIX"/drive_c/*) ;;
    *) printf 'Program must be inside the isolated install prefix: %s\n' "$program" >&2; exit 1 ;;
esac
if [[ ! -f "$program" ]]; then
    printf 'Program not found: %s\n' "$program" >&2
    exit 1
fi
for output in "$LOG" "$DEBUG_LOG" "$ISOLATION_LOG" "$PROCESS_LOG"; do
    if [[ -e "$output" || -L "$output" ]]; then
        printf 'Refusing to overwrite run artifact: %s\n' "$output" >&2
        exit 1
    fi
done

export WINEPREFIX="$PREFIX"
export WINEARCH=win64
export WINEDEBUG=+process,+module,+loaddll,+file,+setupapi,+comm
export WINESERVER=/usr/lib/x86_64-linux-gnu/wine/wineserver

printf 'program=%s\nsha256=%s\nstart_utc=%s\nnetwork=none\nprivate_dev=yes\n' \
    "$program" "$(sha256sum "$program" | awk '{print $1}')" \
    "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" >"$LOG"

set +e
"$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$ISOLATION_LOG" \
    --read-only "$program" -- \
    "$SCRIPT_DIR/run-wine-and-wait.sh" --stdout-log "$LOG" --stderr-log "$DEBUG_LOG" -- \
    "$SCRIPT_DIR/run-observed.sh" --process-log "$PROCESS_LOG" --duration 45 -- \
    strace -ff -ttt -s 256 -yy -o "$STRACE_PREFIX" \
    -e trace=openat,open,close,readlink,statx,newfstatat,access,execve,clone,fork,vfork,connect,socket,sendto,recvfrom,write,ioctl \
    wine64 "$program"
status=$?
set -e

printf 'end_utc=%s\nexit_status=%d\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$status" >>"$LOG"
if ((status == 124)); then
    printf 'run_validation=PASS reason=controlled_timeout\n' >>"$LOG"
    exit 0
fi
exit "$status"
