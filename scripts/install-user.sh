#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
build_dir="${project_root}/build-user"
binary_dir="${HOME}/.local/bin"
unit_dir="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user"
application_dir="${XDG_DATA_HOME:-${HOME}/.local/share}/applications"
legacy_unit_path="${unit_dir}/aqua-daemon.service"

if [[ ${EUID} -eq 0 ]]; then
    echo "error: install-user.sh must run as the desktop user, never root" >&2
    exit 1
fi
if ! command -v systemctl >/dev/null 2>&1; then
    echo "error: systemctl is required" >&2
    exit 1
fi

echo "Building aqua-daemon and tempdisp in ${build_dir}"
cmake --fresh -S "${project_root}" -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${build_dir}" --target aqua-daemon tempdisp

echo "Installing aqua-daemon, tempdisp, and the desktop launcher"
install -d -m 0755 "${binary_dir}" "${unit_dir}" "${application_dir}"
install -m 0755 "${build_dir}/aqua-daemon" "${binary_dir}/aqua-daemon"
install -m 0755 "${build_dir}/tempdisp" "${binary_dir}/tempdisp"
install -m 0644 "${project_root}/systemd/tempdisp.service" \
    "${unit_dir}/tempdisp.service"
install -m 0644 "${project_root}/data/io.github.daninsky1.tempdisp.desktop" \
    "${application_dir}/io.github.daninsky1.tempdisp.desktop"
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${application_dir}"
fi

echo "Migrating aqua-daemon.service to tempdisp.service"
systemctl --user disable --now aqua-daemon.service 2>/dev/null || true
rm -f -- "${legacy_unit_path}"
systemctl --user daemon-reload
systemctl --user reset-failed aqua-daemon.service 2>/dev/null || true
systemctl --user enable tempdisp.service
systemctl --user restart tempdisp.service

echo "enabled=$(systemctl --user is-enabled tempdisp.service)"
echo "active=$(systemctl --user is-active tempdisp.service || true)"
echo "binary_sha256=$(sha256sum "${binary_dir}/aqua-daemon" | cut -d' ' -f1)"
echo "gui=${binary_dir}/tempdisp"
echo "Logs: journalctl --user -u tempdisp.service -f"
