#!/usr/bin/env bash
set -euo pipefail

readonly expected_ubuntu_version="26.04"
readonly state_root="${XDG_STATE_HOME:-${HOME}/.local/state}/tempdisp/dev-dependencies"
readonly packages=(
    build-essential
    cmake
    pkg-config
    libgtk-4-dev
    libhidapi-dev
    catch2
    python3
    usbutils
    udev
)
readonly runtime_roots=(libgtk-4-1 libhidapi-hidraw0 libstdc++6)

usage() {
    echo "Usage: $0 install|status|remove|recover"
    echo "  install  installs the Ubuntu 26.04 development dependencies and records new packages"
    echo "  status   shows recorded packages and whether they remain installed"
    echo "  remove   removes only recorded build packages, preserving runtime libraries"
    echo "  recover  rebuilds a missing record from the latest matching APT transaction"
}

require_supported_host() {
    if [[ ! -r /etc/os-release ]]; then
        echo "error: /etc/os-release is unavailable" >&2
        exit 1
    fi
    # shellcheck disable=SC1091
    source /etc/os-release
    if [[ ${ID:-} != ubuntu || ${VERSION_ID:-} != "${expected_ubuntu_version}" ]]; then
        echo "error: this script supports Ubuntu ${expected_ubuntu_version}; found ${ID:-unknown} ${VERSION_ID:-unknown}" >&2
        exit 1
    fi
    host_arch="$(dpkg --print-architecture)"
    manifest="${state_root}/ubuntu-${VERSION_ID}-${host_arch}.packages"
    metadata="${state_root}/ubuntu-${VERSION_ID}-${host_arch}.metadata"
}

snapshot_installed() {
    dpkg-query -W -f='${binary:Package}\t${db:Status-Abbrev}\n' 2>/dev/null |
        awk '$2 ~ /^ii/ {print $1}' |
        sort -u
}

recover_matching_apt_transaction() {
    local history=/var/log/apt/history.log
    [[ -r ${history} ]] || return 0
    awk -v requested="${packages[*]}" '
        /^Start-Date:/ { matching = 0 }
        /^Commandline: / {
            command = substr($0, 14)
            matching = index(command, "apt-get install --no-install-recommends --no-upgrade " requested) > 0
        }
        matching && /^Install: / {
            remaining = substr($0, 10)
            while (match(remaining, /(^|, )[a-z0-9][a-z0-9+.-]*:[a-z0-9][a-z0-9-]* \(/)) {
                package = substr(remaining, RSTART, RLENGTH)
                sub(/^, /, "", package)
                sub(/ \($/, "", package)
                print package
                remaining = substr(remaining, RSTART + RLENGTH)
            }
        }
    ' "${history}" |
        while IFS= read -r logged_package; do
            local native_name="${logged_package%:${host_arch}}"
            dpkg-query -W -f='${binary:Package}\n' "${native_name}" 2>/dev/null ||
                echo "${native_name}"
        done |
        sort -u
}

package_is_installed() {
    dpkg-query -W -f='${db:Status-Abbrev}' "$1" 2>/dev/null | grep -q '^ii'
}

install_dependencies() {
    mkdir -p "${state_root}"
    local temporary_dir
    temporary_dir="$(mktemp -d)"
    trap 'rm -rf -- "${temporary_dir}"' RETURN
    local pending="${state_root}/ubuntu-${expected_ubuntu_version}-${host_arch}.pending-before"
    if [[ -f ${pending} ]]; then
        cp "${pending}" "${temporary_dir}/before"
        echo "Recovering the package snapshot left by an interrupted installation."
    else
        snapshot_installed >"${temporary_dir}/before"
        install -m 0600 "${temporary_dir}/before" "${pending}"
    fi

    sudo apt-get update
    sudo apt-get install --no-install-recommends --no-upgrade "${packages[@]}"

    snapshot_installed >"${temporary_dir}/after"
    comm -13 "${temporary_dir}/before" "${temporary_dir}/after" >"${temporary_dir}/new"
    if [[ ! -f ${manifest} && ! -s ${temporary_dir}/new ]]; then
        recover_matching_apt_transaction >"${temporary_dir}/new"
    fi
    if [[ -f ${manifest} ]]; then
        sort -u "${manifest}" "${temporary_dir}/new" >"${temporary_dir}/merged"
    else
        cp "${temporary_dir}/new" "${temporary_dir}/merged"
    fi
    install -m 0600 "${temporary_dir}/merged" "${manifest}"
    {
        echo "installed_at=$(date --iso-8601=seconds)"
        echo "ubuntu_version=${expected_ubuntu_version}"
        echo "architecture=${host_arch}"
        printf 'requested_packages=%s\n' "${packages[*]}"
        echo "gtk_version=$(pkg-config --modversion gtk4)"
    } >"${metadata}"
    chmod 0600 "${metadata}"
    rm -f -- "${pending}"

    echo "Dependency installation complete. Newly installed packages recorded in:"
    echo "  ${manifest}"
    if [[ -s ${temporary_dir}/new ]]; then
        sed 's/^/  + /' "${temporary_dir}/new"
    else
        echo "  No new packages were needed."
    fi
}

show_status() {
    if [[ ! -f ${manifest} ]]; then
        echo "No dependency record exists for Ubuntu ${expected_ubuntu_version} (${host_arch})."
        return 0
    fi
    echo "Recorded dependency state: ${manifest}"
    while IFS= read -r package; do
        [[ -z ${package} ]] && continue
        if package_is_installed "${package}"; then
            echo "  installed  ${package}"
        else
            echo "  removed    ${package}"
        fi
    done <"${manifest}"
}

recover_dependency_record() {
    mkdir -p "${state_root}"
    local temporary
    temporary="$(mktemp)"
    trap 'rm -f -- "${temporary}"' RETURN
    recover_matching_apt_transaction >"${temporary}"
    if [[ ! -s ${temporary} ]]; then
        echo "error: no matching TempDisp APT installation was found in /var/log/apt/history.log" >&2
        exit 1
    fi
    if [[ -f ${manifest} ]]; then
        sort -u "${manifest}" "${temporary}" >"${temporary}.merged"
        install -m 0600 "${temporary}.merged" "${manifest}"
        rm -f -- "${temporary}.merged"
    else
        install -m 0600 "${temporary}" "${manifest}"
    fi
    {
        echo "recovered_at=$(date --iso-8601=seconds)"
        echo "ubuntu_version=${expected_ubuntu_version}"
        echo "architecture=${host_arch}"
        printf 'requested_packages=%s\n' "${packages[*]}"
        echo "gtk_version=$(pkg-config --modversion gtk4)"
    } >"${metadata}"
    chmod 0600 "${metadata}"
    echo "Recovered dependency record from APT history: ${manifest}"
    show_status
}

remove_dependencies() {
    if [[ ! -f ${manifest} ]]; then
        echo "error: no dependency record exists; refusing an untracked removal" >&2
        exit 1
    fi

    local temporary_dir
    temporary_dir="$(mktemp -d)"
    trap 'rm -rf -- "${temporary_dir}"' RETURN

    local installed_runtime_roots=()
    local root
    for root in "${runtime_roots[@]}"; do
        if package_is_installed "${root}"; then
            installed_runtime_roots+=("${root}")
        fi
    done
    if ((${#installed_runtime_roots[@]} > 0)); then
        apt-cache depends --recurse --installed --important "${installed_runtime_roots[@]}" |
            awk '/^[^ ]/ {print $1}' |
            sed "s/:${host_arch}$//" |
            sort -u >"${temporary_dir}/runtime-closure"
    else
        : >"${temporary_dir}/runtime-closure"
    fi

    while IFS= read -r package; do
        [[ -z ${package} ]] && continue
        local canonical_package="${package%:${host_arch}}"
        if package_is_installed "${package}" &&
            ! grep -Fqx -- "${canonical_package}" "${temporary_dir}/runtime-closure"; then
            echo "${package}"
        fi
    done <"${manifest}" | sort -u >"${temporary_dir}/candidates"

    mapfile -t candidates <"${temporary_dir}/candidates"
    if ((${#candidates[@]} == 0)); then
        echo "No recorded build dependency remains removable. Runtime libraries were preserved."
        return 0
    fi

    apt-get --simulate purge -- "${candidates[@]}" >"${temporary_dir}/simulation"
    awk '/^(Remv|Purg) / {print $2}' "${temporary_dir}/simulation" |
        sort -u >"${temporary_dir}/proposed"
    sed "s/:${host_arch}$//" "${temporary_dir}/candidates" |
        sort -u >"${temporary_dir}/candidates-canonical"
    sed "s/:${host_arch}$//" "${temporary_dir}/proposed" |
        sort -u >"${temporary_dir}/proposed-canonical"
    if [[ -n $(comm -13 "${temporary_dir}/candidates-canonical" "${temporary_dir}/proposed-canonical") ]]; then
        echo "error: APT would remove a package that was not recorded by TempDisp; refusing" >&2
        comm -13 "${temporary_dir}/candidates-canonical" "${temporary_dir}/proposed-canonical" |
            sed 's/^/  protected: /' >&2
        exit 1
    fi

    echo "Removing recorded build-only packages:"
    sed 's/^/  - /' "${temporary_dir}/proposed"
    sudo apt-get purge -- "${candidates[@]}"
    echo "Build dependency cleanup complete. GTK/HIDAPI runtime dependencies were preserved."
}

if (($# != 1)); then
    usage >&2
    exit 2
fi

require_supported_host
case "$1" in
    install) install_dependencies ;;
    status) show_status ;;
    remove) remove_dependencies ;;
    recover) recover_dependency_record ;;
    -h|--help|help) usage ;;
    *) usage >&2; exit 2 ;;
esac
