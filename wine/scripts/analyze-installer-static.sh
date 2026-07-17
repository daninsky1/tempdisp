#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
readonly INSTALLER="$PROJECT_ROOT/PCH-AQAX.exe"
readonly LOG="$PROJECT_ROOT/wine/logs/static-analysis.log"
readonly ASCII_STRINGS="$PROJECT_ROOT/wine/extracted/PCH-AQAX.strings-ascii.txt"
readonly UTF16_STRINGS="$PROJECT_ROOT/wine/extracted/PCH-AQAX.strings-utf16le.txt"
readonly OBJDUMP="$PROJECT_ROOT/wine/extracted/PCH-AQAX.objdump.txt"
readonly EXIFTOOL="$PROJECT_ROOT/wine/extracted/PCH-AQAX.exiftool.txt"

if [[ ! -f "$INSTALLER" ]]; then
    printf 'Installer not found: %s\n' "$INSTALLER" >&2
    exit 1
fi

for output in "$LOG" "$ASCII_STRINGS" "$UTF16_STRINGS" "$OBJDUMP" "$EXIFTOOL"; do
    if [[ -e "$output" || -L "$output" ]]; then
        printf 'Refusing to overwrite existing analysis artifact: %s\n' "$output" >&2
        exit 1
    fi
done

log_command() {
    printf '\n$' >>"$LOG"
    printf ' %q' "$@" >>"$LOG"
    printf '\n' >>"$LOG"
    if "$@" >>"$LOG" 2>&1; then
        printf '[exit=0]\n' >>"$LOG"
    else
        status=$?
        printf '[exit=%d]\n' "$status" >>"$LOG"
    fi
}

printf 'Static analysis of PCH-AQAX.exe\n' >"$LOG"
printf 'Generated UTC: %s\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')" >>"$LOG"
printf 'Safety: installer was not executed.\n' >>"$LOG"

log_command stat -c 'path=%n size=%s mtime=%y mode=%A owner=%U:%G' "$INSTALLER"
log_command sha256sum "$INSTALLER"
log_command sha1sum "$INSTALLER"
log_command file "$INSTALLER"

printf '\n$ objdump -f -p -x %q > %q\n' "$INSTALLER" "$OBJDUMP" >>"$LOG"
if objdump -f -p -x "$INSTALLER" >"$OBJDUMP" 2>&1; then
    printf '[exit=0]\n' >>"$LOG"
else
    printf '[exit=%d]\n' "$?" >>"$LOG"
fi

printf '\n$ exiftool %q > %q\n' "$INSTALLER" "$EXIFTOOL" >>"$LOG"
if exiftool "$INSTALLER" >"$EXIFTOOL" 2>&1; then
    printf '[exit=0]\n' >>"$LOG"
else
    printf '[exit=%d]\n' "$?" >>"$LOG"
fi

printf '\n$ strings -a -n 4 %q > %q\n' "$INSTALLER" "$ASCII_STRINGS" >>"$LOG"
if strings -a -n 4 "$INSTALLER" >"$ASCII_STRINGS" 2>&1; then
    printf '[exit=0]\n' >>"$LOG"
else
    printf '[exit=%d]\n' "$?" >>"$LOG"
fi

printf '\n$ strings -a -e l -n 4 %q > %q\n' "$INSTALLER" "$UTF16_STRINGS" >>"$LOG"
if strings -a -e l -n 4 "$INSTALLER" >"$UTF16_STRINGS" 2>&1; then
    printf '[exit=0]\n' >>"$LOG"
else
    printf '[exit=%d]\n' "$?" >>"$LOG"
fi

readonly INDICATORS='Inno Setup|Nullsoft|NSIS|InstallShield|Windows Installer|MSI|7-Zip|SFX|mscoree|\.NET|CLR|Qt[56]|python[0-9]|Electron|app\.asar|VCRUNTIME|MSVCP|hid\.dll|hidapi|SetupDi|HidD_|HidP_|CreateFile|ReadFile|WriteFile|DeviceIoControl|WinUSB|libusb|SerialPort|SetCommState|GetCommState|COMMTIMEOUTS|VID_1A86|PID_484A|1a86|484a|firmware|temperature|display|screen|LCD'

printf '\nIndicator matches (ASCII strings):\n' >>"$LOG"
grep -Eina "$INDICATORS" "$ASCII_STRINGS" >>"$LOG" 2>&1 || true
printf '\nIndicator matches (UTF-16LE strings):\n' >>"$LOG"
grep -Eina "$INDICATORS" "$UTF16_STRINGS" >>"$LOG" 2>&1 || true
printf '\nRelevant PE/import lines:\n' >>"$LOG"
grep -Eina 'architecture:|file format|DLL Name:|Subsystem|AddressOfEntryPoint|ImageBase|mscoree|hid|setupapi|cfgmgr32|winusb|libusb|kernel32|CreateFile|ReadFile|WriteFile|DeviceIoControl' "$OBJDUMP" >>"$LOG" 2>&1 || true

printf '\nStatic analysis completed without executing the installer.\n' >>"$LOG"
printf 'Created %s\n' "$LOG"
