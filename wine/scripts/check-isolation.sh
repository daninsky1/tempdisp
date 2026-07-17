#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"

if (($# > 1)); then
    printf 'Usage: %s [LOG_FILE]\n' "$0" >&2
    exit 2
fi

if (($# == 1)); then
    log_path="$1"
else
    timestamp="$(date --utc +'%Y%m%dT%H%M%SZ')"
    log_path="$PROJECT_ROOT/wine/logs/isolation-check-$timestamp.log"
fi

case "$log_path" in
    "$PROJECT_ROOT"/wine/logs/*) ;;
    *) printf 'Isolation log must be inside wine/logs: %s\n' "$log_path" >&2; exit 2 ;;
esac
if [[ -e "$log_path" || -L "$log_path" ]]; then
    printf 'Refusing to overwrite isolation log: %s\n' "$log_path" >&2
    exit 1
fi

printf 'Isolation log: %s\n' "$log_path"
"$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$log_path" --probe-only --
