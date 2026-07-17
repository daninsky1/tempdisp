#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
readonly PREFIX="$PROJECT_ROOT/wine/prefix"
readonly INSTALLER="$PROJECT_ROOT/PCH-AQAX.exe"
readonly LOG_DIR="$PROJECT_ROOT/wine/logs"
readonly TEMP_DIR="$PROJECT_ROOT/wine/tmp/install"
readonly EXPECTED_SHA256="abde89555188bd8768fc68e013370772393155e19489cd3cd0c2dffd156c6bde"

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
    INSTALL_LOG="$LOG_DIR/install-$attempt.log"
    DEBUG_LOG="$LOG_DIR/wine-install-$attempt-debug.log"
    ISOLATION_LOG="$LOG_DIR/isolation-install-$attempt.log"
else
    INSTALL_LOG="$LOG_DIR/install.log"
    DEBUG_LOG="$LOG_DIR/wine-install-debug.log"
    ISOLATION_LOG="$LOG_DIR/isolation-install.log"
fi
readonly INSTALL_LOG DEBUG_LOG ISOLATION_LOG

if ((EUID == 0)); then
    printf 'Refusing to run Wine as root.\n' >&2
    exit 1
fi

case "$PREFIX" in
    "$PROJECT_ROOT"/wine/prefix) ;;
    *) printf 'Unsafe WINEPREFIX: %s\n' "$PREFIX" >&2; exit 1 ;;
esac
if [[ "$PREFIX" == "$HOME/.wine" || "$PREFIX" == "$HOME"/.wine/* ]]; then
    printf 'Refusing to use the default Wine prefix.\n' >&2
    exit 1
fi
if [[ ! -f "$INSTALLER" ]]; then
    printf 'Installer not found: %s\n' "$INSTALLER" >&2
    exit 1
fi
installer_hash="$(sha256sum "$INSTALLER" | awk '{print $1}')"
if [[ "$installer_hash" != "$EXPECTED_SHA256" ]]; then
    printf 'Installer hash mismatch; refusing execution: %s\n' "$installer_hash" >&2
    exit 1
fi
if [[ ! -d "$PREFIX/drive_c" ]]; then
    printf 'Prefix is not initialized: %s\n' "$PREFIX" >&2
    exit 1
fi
for output in "$INSTALL_LOG" "$DEBUG_LOG" "$ISOLATION_LOG"; do
    if [[ -e "$output" || -L "$output" ]]; then
        printf 'Refusing to overwrite install artifact: %s\n' "$output" >&2
        exit 1
    fi
done

mkdir -p "$LOG_DIR" "$TEMP_DIR"

printf 'installer_sha256_before=%s\n' "$installer_hash" >"$INSTALL_LOG"
printf 'attempt=%s\n' "${attempt:-initial}" >>"$INSTALL_LOG"
printf 'start_utc=%s\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" >>"$INSTALL_LOG"
printf 'prefix=%s\narchitecture=win32\nnetwork=none\nprivate_dev=yes\n' "$PREFIX" >>"$INSTALL_LOG"

export WINEPREFIX="$PREFIX"
export WINEARCH=win32
export WINEDEBUG=-all
export WINESERVER=/usr/lib/i386-linux-gnu/wine/wineserver
export TMPDIR="$TEMP_DIR"

set +e
"$SCRIPT_DIR/run-in-aqua-sandbox.sh" --log "$ISOLATION_LOG" \
    --read-only "$INSTALLER" -- \
    "$SCRIPT_DIR/run-wine-and-wait.sh" --stdout-log "$INSTALL_LOG" \
    --stderr-log "$DEBUG_LOG" -- wine32 "$INSTALLER" \
    /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- \
    '/MERGETASKS=!desktopicon'
status=$?
set -e

printf 'end_utc=%s\nexit_status=%d\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" "$status" >>"$INSTALL_LOG"
printf 'installer_sha256_after=%s\n' "$(sha256sum "$INSTALLER" | awk '{print $1}')" >>"$INSTALL_LOG"
installed_program=""
for candidate in \
    "$PREFIX/drive_c/Program Files (x86)/Lineng Tech/Lineng Tech.exe" \
    "$PREFIX/drive_c/Program Files/Lineng Tech/Lineng Tech.exe"; do
    if [[ -f "$candidate" ]]; then
        installed_program="$candidate"
        break
    fi
done
if [[ -n "$installed_program" ]]; then
    printf 'install_validation=PASS\ninstalled_program=%s\n' "$installed_program" >>"$INSTALL_LOG"
    printf 'installed_program_sha256=%s\n' \
        "$(sha256sum "$installed_program" | awk '{print $1}')" >>"$INSTALL_LOG"
    installed_architecture="$(file -b "$installed_program")"
    printf 'installed_program_architecture=%s\n' "$installed_architecture" >>"$INSTALL_LOG"
else
    printf 'install_validation=FAIL reason=main_executable_missing\n' >>"$INSTALL_LOG"
    printf 'installed_program=\ninstalled_program_sha256=\ninstalled_program_architecture=\n' >>"$INSTALL_LOG"
    ((status == 0)) && status=66
fi
exit "$status"
