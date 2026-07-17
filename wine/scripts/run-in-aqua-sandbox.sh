#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/aqua-isolation-common.sh"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"

log_path=""
probe_only=0
read_only_paths=()

while (($#)); do
    case "$1" in
        --log)
            (($# >= 2)) || exit 2
            log_path="$2"
            shift 2
            ;;
        --read-only)
            (($# >= 2)) || exit 2
            read_only_paths+=("$2")
            shift 2
            ;;
        --probe-only)
            probe_only=1
            shift
            ;;
        --)
            shift
            break
            ;;
        *)
            printf 'Unknown wrapper argument: %s\n' "$1" >&2
            exit 2
            ;;
    esac
done

if ((EUID == 0)); then
    printf 'Refusing to run an Aqua Wine sandbox as root.\n' >&2
    exit 1
fi
if ! command -v firejail >/dev/null 2>&1; then
    printf 'firejail is required for Aqua isolation.\n' >&2
    exit 1
fi
if ((!probe_only && $# == 0)); then
    printf 'No command supplied after --.\n' >&2
    exit 2
fi
if [[ -n "$log_path" ]]; then
    mkdir -p "$(dirname -- "$log_path")"
    touch "$log_path"
fi

aqua_wrapper_log() {
    printf '%s\n' "$*"
    if [[ -n "$log_path" ]]; then
        printf '%s\n' "$*" >>"$log_path"
    fi
}

aqua_wrapper_log "ISOLATION_LOG start_utc=$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')"
# Test fixtures must never influence the production wrapper.
unset AQUA_ISOLATION_TESTING AQUA_TEST_SYS_USB_ROOT AQUA_TEST_SYS_HIDRAW_ROOT \
    AQUA_TEST_SYS_TTY_ROOT AQUA_TEST_DEV_ROOT
aqua_discover_host
if [[ -n "$log_path" ]]; then
    aqua_log_host_discovery | tee -a "$log_path"
else
    aqua_log_host_discovery
fi

firejail_args=(
    --noprofile --quiet --net=none --private-dev --nonewprivs --caps.drop=all
    --blacklist=/sys/bus/usb
    --blacklist=/run/udev
    --blacklist=/dev/bus/usb
)
probe_args=()
mkdir -p "$PROJECT_ROOT/wine/tmp"
status_file="$(mktemp "$PROJECT_ROOT/wine/tmp/isolation-status.XXXXXX")"
trap 'rm -f -- "$status_file"' EXIT
probe_args+=(--status-file "$status_file")
item=""
for item in "${AQUA_USB_REAL_PATHS[@]}"; do
    firejail_args+=("--blacklist=$item")
    probe_args+=(--expected-sysfs "$item")
    aqua_wrapper_log "BLOCK sysfs=$item"
done
for item in "${AQUA_USB_LINKS[@]}"; do
    probe_args+=(--expected-sysfs "$item")
done
for item in "${AQUA_HIDRAW_NODES[@]}" "${AQUA_KEYBOARD_HIDRAW_NODES[@]}" \
            "${AQUA_TTY_NODES[@]}" \
            "${AQUA_USB_NODES[@]}" "${AQUA_DEVICE_LINKS[@]}"; do
    firejail_args+=("--blacklist=$item")
    probe_args+=(--expected-node "$item")
    aqua_wrapper_log "BLOCK device=$item"
done
for item in "${read_only_paths[@]}"; do
    firejail_args+=("--read-only=$item")
    aqua_wrapper_log "BLOCK read_only=$item"
done
aqua_wrapper_log 'BLOCK device_tree=/dev/bus/usb'
aqua_wrapper_log 'BLOCK sysfs_bus=/sys/bus/usb'
aqua_wrapper_log 'BLOCK udev_database=/run/udev'

if ((probe_only)); then
    probe_args+=(--probe-only)
fi
probe_args+=(--)

set +e
if [[ -n "$log_path" ]]; then
    firejail "${firejail_args[@]}" /bin/bash "$SCRIPT_DIR/probe-aqua-sandbox.sh" \
        "${probe_args[@]}" "$@" >>"$log_path" 2>&1
else
    firejail "${firejail_args[@]}" /bin/bash "$SCRIPT_DIR/probe-aqua-sandbox.sh" \
        "${probe_args[@]}" "$@"
fi
status=$?
set -e
if [[ -s "$status_file" ]]; then
    IFS= read -r inner_status <"$status_file"
    if [[ "$inner_status" =~ ^[0-9]+$ ]]; then
        status="$inner_status"
    else
        status=71
    fi
else
    status=72
fi
if [[ -n "$log_path" ]]; then
    cat -- "$log_path"
fi
aqua_wrapper_log "ISOLATION_LOG end_utc=$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ') exit_status=$status"
exit "$status"
