#!/usr/bin/env bash
set -euo pipefail

binary_path="${HOME}/.local/bin/aqua-daemon"
gui_path="${HOME}/.local/bin/tempdisp"
unit_path="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user/tempdisp.service"
legacy_unit_path="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user/aqua-daemon.service"
application_dir="${XDG_DATA_HOME:-${HOME}/.local/share}/applications"
desktop_path="${application_dir}/io.github.daninsky1.tempdisp.desktop"

if [[ ${EUID} -eq 0 ]]; then
    echo "error: uninstall-user.sh must run as the desktop user, never root" >&2
    exit 1
fi

systemctl --user disable --now tempdisp.service 2>/dev/null || true
systemctl --user disable --now aqua-daemon.service 2>/dev/null || true
rm -f -- "${unit_path}" "${legacy_unit_path}" "${binary_path}" "${gui_path}" "${desktop_path}"
systemctl --user daemon-reload
systemctl --user reset-failed tempdisp.service aqua-daemon.service 2>/dev/null || true
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${application_dir}"
fi
echo "TempDisp user installation removed; settings were preserved in ${XDG_CONFIG_HOME:-${HOME}/.config}/tempdisp"
