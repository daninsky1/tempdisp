#!/usr/bin/env bash

set -Eeuo pipefail

process_log=""
duration=45
while (($#)); do
    case "$1" in
        --process-log) process_log="$2"; shift 2 ;;
        --duration) duration="$2"; shift 2 ;;
        --) shift; break ;;
        *) printf 'Unknown observer argument: %s\n' "$1" >&2; exit 2 ;;
    esac
done
if [[ -z "$process_log" || ! "$duration" =~ ^[1-9][0-9]*$ || $# == 0 ]]; then
    printf 'Usage: %s --process-log FILE --duration SECONDS -- COMMAND...\n' "$0" >&2
    exit 2
fi
if [[ -e "$process_log" || -L "$process_log" ]]; then
    printf 'Refusing to overwrite observer log: %s\n' "$process_log" >&2
    exit 1
fi

printf 'observer_start_utc=%s duration_limit=%s\n' \
    "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$duration" >"$process_log"
timeout --signal=TERM --kill-after=5s "${duration}s" "$@" &
command_pid=$!
set +e
while kill -0 "$command_pid" 2>/dev/null; do
    printf '\nSAMPLE utc=%s command_pid=%d\n' \
        "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$command_pid" >>"$process_log"
    ps -eo pid,ppid,user,stat,comm,args >>"$process_log"
    sleep 1
done
wait "$command_pid"
status=$?
set -e
printf 'observer_end_utc=%s exit_status=%d\n' \
    "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$status" >>"$process_log"
exit "$status"
