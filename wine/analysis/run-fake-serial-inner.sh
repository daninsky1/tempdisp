#!/usr/bin/env bash

# This script is designed to run only after run-in-aqua-sandbox.sh's probe.
set -Eeuo pipefail

readonly ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
attempt="${1:-controlled1}"
[[ "$attempt" =~ ^[a-zA-Z0-9_-]+$ ]] || { printf 'Invalid attempt id\n' >&2; exit 2; }
readonly PREFIX="$ROOT/wine/prefix-runtime64"
readonly FAKE="$ROOT/wine/analysis/fake-serial"
readonly CAPTURES="$ROOT/captures/fake-serial"
case "$attempt" in
    case-a|case-b|case-c)
        readonly PROGRAM="$ROOT/wine/analysis/patched/$attempt/Lineng Tech.exe"
        ;;
    case-a-write)
        readonly PROGRAM="$ROOT/wine/analysis/patched/case-a/Lineng Tech.exe"
        ;;
    *)
        readonly PROGRAM="$ROOT/wine/analysis/patched/Lineng Tech/Lineng Tech.exe"
        ;;
esac
readonly APP_PTY="$FAKE/app.pty"
readonly PEER_PTY="$FAKE/capture.pty"
readonly CAPTURE_LOG="$CAPTURES/pty-$attempt.log"
readonly APP_LOG="$CAPTURES/application-$attempt.log"
readonly SOCAT_LOG="$CAPTURES/socat-$attempt.log"

if ((EUID == 0)); then
    printf 'Refusing to run fake serial session as root.\n' >&2
    exit 1
fi
mkdir -p "$FAKE" "$CAPTURES"
for path in "$APP_PTY" "$PEER_PTY" "$CAPTURE_LOG" "$APP_LOG" "$SOCAT_LOG"; do
    if [[ -e "$path" || -L "$path" ]]; then
        printf 'Refusing to overwrite fake serial artifact: %s\n' "$path" >&2
        exit 1
    fi
done

socat -lf "$SOCAT_LOG" \
    "PTY,raw,echo=0,link=$APP_PTY" \
    "PTY,raw,echo=0,link=$PEER_PTY" &
socat_pid=$!
app_pid=""
capture_pid=""
cleanup() {
    [[ -z "$app_pid" ]] || kill "$app_pid" 2>/dev/null || true
    [[ -z "$capture_pid" ]] || kill "$capture_pid" 2>/dev/null || true
    kill "$socat_pid" 2>/dev/null || true
    wait "$socat_pid" 2>/dev/null || true
    rm -f -- "$PREFIX/dosdevices/com9" "$APP_PTY" "$PEER_PTY"
}
trap cleanup EXIT

for _ in $(seq 1 50); do
    [[ -L "$APP_PTY" && -L "$PEER_PTY" ]] && break
    sleep 0.05
done
[[ -L "$APP_PTY" && -L "$PEER_PTY" ]] || { printf 'socat did not create PTYs\n' >&2; exit 1; }

ln -s "$(readlink -f -- "$APP_PTY")" "$PREFIX/dosdevices/com9"
export WINEPREFIX="$PREFIX"
export WINEARCH=win64
export WINESERVER=/usr/lib/x86_64-linux-gnu/wine/wineserver
if [[ "$attempt" == "case-a-write" ]]; then
    export WINEDEBUG=+timestamp,+file,+comm
else
    export WINEDEBUG=+comm
fi

"$ROOT/wine/analysis/capture-pty.py" "$PEER_PTY" "$CAPTURE_LOG" --duration 18 &
capture_pid=$!

# QSerialPortInfo on Windows consults the serial device map. The Wine prefix is
# disposable and already isolated; this maps only COM9 to the PTY created above.
wine64 reg add 'HKLM\HARDWARE\DEVICEMAP\SERIALCOMM' \
    /v '\Device\Serial9' /t REG_SZ /d COM9 /f >>"$APP_LOG" 2>&1

set +e
timeout --signal=TERM --kill-after=3s 15s wine64 "$PROGRAM" >>"$APP_LOG" 2>&1 &
app_pid=$!
wait "$app_pid"
app_status=$?
app_pid=""
wait "$capture_pid"
capture_status=$?
capture_pid=""
set -e
printf 'application_exit_status=%d\ncapture_exit_status=%d\n' "$app_status" "$capture_status" >>"$APP_LOG"
exit 0
