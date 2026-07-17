#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
readonly CAPTURE_DIR="$PROJECT_ROOT/captures"
readonly SHORT_LOG="$CAPTURE_DIR/hid-passive-60s.log"
readonly LONG_LOG="$CAPTURE_DIR/hid-passive-300s.log"
readonly CPU_LOAD_DELAY_SECONDS=90
readonly CPU_LOAD_SECONDS=30

monitor=""
capture_pid=""

timestamp_utc() {
    date --utc +'%Y-%m-%dT%H:%M:%S.%NZ'
}

cleanup() {
    if [[ -n "$capture_pid" ]] && kill -0 "$capture_pid" 2>/dev/null; then
        kill -TERM "$capture_pid"
        wait "$capture_pid" || true
    fi
}
trap cleanup EXIT INT TERM

for candidate in "$PROJECT_ROOT/build/aqua-monitor" "$PROJECT_ROOT/build-make/aqua-monitor"; do
    if [[ -x "$candidate" ]]; then
        monitor="$candidate"
        break
    fi
done
if [[ -z "$monitor" ]]; then
    printf 'aqua-monitor was not found. Build the project first.\n' >&2
    exit 1
fi

mkdir -p "$CAPTURE_DIR"
for log in "$SHORT_LOG" "$LONG_LOG"; do
    if [[ -e "$log" || -L "$log" ]]; then
        printf 'Refusing to overwrite or append to an existing capture: %s\n' "$log" >&2
        printf 'Move it to an archive location and run again.\n' >&2
        exit 1
    fi
done

printf 'Starting passive 60-second HID capture with %s\n' "$monitor"
"$monitor" --duration 60 --output "$SHORT_LOG"

printf 'Starting passive 300-second HID capture.\n'
printf 'CPU load will start after %d idle seconds and last %d seconds.\n' \
    "$CPU_LOAD_DELAY_SECONDS" "$CPU_LOAD_SECONDS"
"$monitor" --duration 300 --output "$LONG_LOG" &
capture_pid=$!

# Use short sleeps so device/access failures are detected promptly.
elapsed=0
while ((elapsed < CPU_LOAD_DELAY_SECONDS)); do
    sleep 30
    elapsed=$((elapsed + 30))
    if ! kill -0 "$capture_pid" 2>/dev/null; then
        wait "$capture_pid"
        printf 'The 300-second capture ended before the CPU-load interval.\n' >&2
        exit 1
    fi
done

printf '# event=cpu-load-start ts=%s generator=bash-arithmetic duration_s=%d\n' \
    "$(timestamp_utc)" "$CPU_LOAD_SECONDS" >>"$LONG_LOG"

load_ends=$((SECONDS + CPU_LOAD_SECONDS))
value=1
while ((SECONDS < load_ends)); do
    for ((iteration = 0; iteration < 100000; ++iteration)); do
        value=$(((value * 1103515245 + 12345) & 2147483647))
    done
done

printf '# event=cpu-load-end ts=%s generator=bash-arithmetic result=%d\n' \
    "$(timestamp_utc)" "$value" >>"$LONG_LOG"

wait "$capture_pid"
capture_pid=""
trap - EXIT INT TERM

printf 'Passive captures completed successfully:\n'
printf '  %s\n' "$SHORT_LOG" "$LONG_LOG"
