#!/usr/bin/env bash
set -euo pipefail

binary_path="${HOME}/.local/bin/aqua-daemon"
unit_path="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user/aqua-daemon.service"

if [[ ${EUID} -eq 0 ]]; then
    echo "error: uninstall-user.sh must run as the desktop user, never root" >&2
    exit 1
fi

systemctl --user disable --now aqua-daemon.service 2>/dev/null || true
rm -f -- "${unit_path}" "${binary_path}"
systemctl --user daemon-reload
systemctl --user reset-failed aqua-daemon.service 2>/dev/null || true
echo "aqua-daemon user installation removed"
