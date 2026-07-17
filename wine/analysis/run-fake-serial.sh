#!/usr/bin/env bash

set -Eeuo pipefail
readonly ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
attempt="${1:-controlled1}"
[[ "$attempt" =~ ^[a-zA-Z0-9_-]+$ ]] || { printf 'Invalid attempt id\n' >&2; exit 2; }
readonly LOG="$ROOT/wine/logs/isolation-fake-serial-$attempt.log"
case "$attempt" in
    case-a|case-b|case-c)
        program="$ROOT/wine/analysis/patched/$attempt/Lineng Tech.exe"
        ;;
    case-a-write)
        program="$ROOT/wine/analysis/patched/case-a/Lineng Tech.exe"
        ;;
    *)
        program="$ROOT/wine/analysis/patched/Lineng Tech/Lineng Tech.exe"
        ;;
esac

if [[ -e "$LOG" || -L "$LOG" ]]; then
    printf 'Refusing to overwrite isolation log: %s\n' "$LOG" >&2
    exit 1
fi
exec "$ROOT/wine/scripts/run-in-aqua-sandbox.sh" --log "$LOG" \
    --read-only "$program" -- \
    "$ROOT/wine/analysis/run-fake-serial-inner.sh" "$attempt"
