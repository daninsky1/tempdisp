#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
readonly PREFIX="$PROJECT_ROOT/wine/prefix"
readonly REGISTRY_DIR="$PROJECT_ROOT/wine/extracted/registry"

attempt=""
if (($#)); then
    if (($# != 2)) || [[ "$1" != --attempt ]]; then
        printf 'Usage: %s [--attempt SAFE_NAME]\n' "$0" >&2
        exit 2
    fi
    attempt="$2"
    if [[ ! "$attempt" =~ ^[a-z0-9][a-z0-9_-]*$ ]]; then
        printf 'Unsafe attempt name: %s\n' "$attempt" >&2
        exit 2
    fi
fi
if [[ -n "$attempt" ]]; then
    BEFORE="$PROJECT_ROOT/wine/snapshots/before-install-$attempt.txt"
    AFTER="$PROJECT_ROOT/wine/snapshots/after-install-$attempt.txt"
    DIFF="$PROJECT_ROOT/wine/logs/install-diff-$attempt.md"
    REGISTRY_LOG="$PROJECT_ROOT/wine/logs/registry-export-$attempt.log"
    ISOLATION_LOG="$PROJECT_ROOT/wine/logs/isolation-registry-$attempt.log"
else
    BEFORE="$PROJECT_ROOT/wine/snapshots/before-install.txt"
    AFTER="$PROJECT_ROOT/wine/snapshots/after-install.txt"
    DIFF="$PROJECT_ROOT/wine/logs/install-diff.md"
    REGISTRY_LOG="$PROJECT_ROOT/wine/logs/registry-export.log"
    ISOLATION_LOG="$PROJECT_ROOT/wine/logs/isolation-registry.log"
fi
readonly BEFORE AFTER DIFF REGISTRY_LOG ISOLATION_LOG

if ((EUID == 0)); then
    printf 'Refusing to audit Wine as root.\n' >&2
    exit 1
fi
if [[ ! -f "$BEFORE" ]]; then
    printf 'Missing pre-install snapshot: %s\n' "$BEFORE" >&2
    exit 1
fi
for output in "$AFTER" "$DIFF" "$REGISTRY_LOG" "$ISOLATION_LOG"; do
    if [[ -e "$output" || -L "$output" ]]; then
        printf 'Refusing to overwrite audit artifact: %s\n' "$output" >&2
        exit 1
    fi
done

"$SCRIPT_DIR/snapshot-prefix.sh" "$AFTER"
python3 "$SCRIPT_DIR/compare-snapshots.py" "$BEFORE" "$AFTER" "$DIFF"
mkdir -p "$REGISTRY_DIR"
export WINEPREFIX="$PREFIX"
export WINEARCH=win32
export WINEDEBUG=-all
export WINESERVER=/usr/lib/i386-linux-gnu/wine/wineserver

keys=(
    'HKCU\Software\Classes\.myp'
    'HKCU\Software\Classes\LinengTechFile.myp'
    'HKCU\Software\Classes\Applications\Lineng Tech.exe'
    'HKCU\Software\Microsoft\Windows\CurrentVersion\Run'
    'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall'
    'HKLM\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall'
)
names=(file-extension file-association application-class user-run uninstall-64 uninstall-32)

{
    printf 'Registry export UTC: %s\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')"
    printf 'Only application-related keys from the isolated prefix are requested.\n'
} >"$REGISTRY_LOG"

for index in "${!keys[@]}"; do
    output="$REGISTRY_DIR/${names[$index]}.reg"
    windows_output="Z:${output//\//\\}"
    set +e
    "$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$ISOLATION_LOG" -- \
        "$SCRIPT_DIR/run-wine-and-wait.sh" --stdout-log "$REGISTRY_LOG" \
        --stderr-log "$REGISTRY_LOG" -- \
        wine32 reg export "${keys[$index]}" "$windows_output" /y
    status=$?
    set -e
    printf '%s status=%d output=%s\n' "${keys[$index]}" "$status" "$output" >>"$REGISTRY_LOG"
done

for term in Lineng AQAX Aqua Pichau; do
    "$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$ISOLATION_LOG" -- \
        "$SCRIPT_DIR/run-wine-and-wait.sh" --stdout-log "$REGISTRY_LOG" \
        --stderr-log "$REGISTRY_LOG" -- \
        wine32 reg query 'HKLM\System\CurrentControlSet\Services' /f "$term" /s || true
done

printf 'Created %s, %s and selective registry exports.\n' "$AFTER" "$DIFF"
