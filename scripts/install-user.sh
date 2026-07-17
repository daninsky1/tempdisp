#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
build_dir="${project_root}/build-user"
binary_dir="${HOME}/.local/bin"
unit_dir="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user"

if [[ ${EUID} -eq 0 ]]; then
    echo "error: install-user.sh must run as the desktop user, never root" >&2
    exit 1
fi
if ! command -v systemctl >/dev/null 2>&1; then
    echo "error: systemctl is required" >&2
    exit 1
fi

echo "Building aqua-daemon in ${build_dir}"
cmake -S "${project_root}" -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${build_dir}" --target aqua-daemon

echo "Installing ${binary_dir}/aqua-daemon"
install -d -m 0755 "${binary_dir}" "${unit_dir}"
install -m 0755 "${build_dir}/aqua-daemon" "${binary_dir}/aqua-daemon"
install -m 0644 "${project_root}/systemd/aqua-daemon.service" \
    "${unit_dir}/aqua-daemon.service"

echo "Enabling and restarting aqua-daemon.service"
systemctl --user daemon-reload
systemctl --user enable aqua-daemon.service
systemctl --user restart aqua-daemon.service

echo "enabled=$(systemctl --user is-enabled aqua-daemon.service)"
echo "active=$(systemctl --user is-active aqua-daemon.service || true)"
echo "binary_sha256=$(sha256sum "${binary_dir}/aqua-daemon" | cut -d' ' -f1)"
echo "Logs: journalctl --user -u aqua-daemon.service -f"
