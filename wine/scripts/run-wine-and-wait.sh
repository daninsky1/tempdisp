#!/usr/bin/env bash

# Run only after probe-aqua-sandbox.sh has validated the current Firejail.
# It waits for the foreground command, then shuts down this prefix's wineserver
# so no process inherits log descriptors or survives the isolation window.

set -Eeuo pipefail

stdout_log=""
stderr_log=""
while (($#)); do
    case "$1" in
        --stdout-log)
            (($# >= 2)) || exit 2
            stdout_log="$2"
            shift 2
            ;;
        --stderr-log)
            (($# >= 2)) || exit 2
            stderr_log="$2"
            shift 2
            ;;
        --)
            shift
            break
            ;;
        *)
            printf 'Unknown Wine runner argument: %s\n' "$1" >&2
            exit 2
            ;;
    esac
done
if (($# == 0)); then
    printf 'Wine runner requires a command.\n' >&2
    exit 2
fi

wine_server="${WINESERVER:-}"
if [[ -n "$wine_server" && ! -x "$wine_server" ]]; then
    printf 'Configured WINESERVER is not executable: %s\n' "$wine_server" >>"${stderr_log:-/dev/stderr}"
    exit 69
fi
if [[ -z "$wine_server" ]]; then
    wine_server="$(command -v wineserver 2>/dev/null || true)"
fi
if [[ -z "$wine_server" ]]; then
    for candidate in /usr/lib/x86_64-linux-gnu/wine/wineserver \
                     /usr/lib/*/wine/wineserver /usr/lib64/wine/wineserver; do
        if [[ -x "$candidate" ]]; then
            wine_server="$candidate"
            break
        fi
    done
fi
if [[ -z "$wine_server" ]]; then
    printf 'Wine server executable not found.\n' >>"${stderr_log:-/dev/stderr}"
    exit 69
fi

set +e
if [[ -n "$stdout_log" && -n "$stderr_log" ]]; then
    "$@" >>"$stdout_log" 2>>"$stderr_log"
elif [[ -n "$stdout_log" ]]; then
    "$@" >>"$stdout_log" 2>&1
else
    "$@"
fi
command_status=$?

# WINEPREFIX is inherited from the guarded caller, so this only addresses the
# dedicated project prefix. Cleanup failures are logged and treated as errors.
"$wine_server" -k >>"${stdout_log:-/dev/null}" 2>>"${stderr_log:-/dev/null}"
kill_status=$?
"$wine_server" -w >>"${stdout_log:-/dev/null}" 2>>"${stderr_log:-/dev/null}"
wait_status=$?
set -e

printf 'WINE_COMMAND exit_status=%d wineserver_kill_status=%d wineserver_wait_status=%d\n' \
    "$command_status" "$kill_status" "$wait_status" >>"${stdout_log:-/dev/stdout}"

if ((command_status != 0)); then
    exit "$command_status"
fi
if ((kill_status != 0 || wait_status != 0)); then
    exit 70
fi
exit 0
