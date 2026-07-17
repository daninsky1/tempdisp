#!/usr/bin/env bash

# Runs inside Firejail. It never opens a device node. Any target node that is
# still accessible causes failure before the requested command can execute.

set -Eeuo pipefail

expected_nodes=()
expected_sysfs=()
probe_only=0
status_file=""

while (($#)); do
    case "$1" in
        --expected-node)
            (($# >= 2)) || exit 2
            expected_nodes+=("$2")
            shift 2
            ;;
        --expected-sysfs)
            (($# >= 2)) || exit 2
            expected_sysfs+=("$2")
            shift 2
            ;;
        --probe-only)
            probe_only=1
            shift
            ;;
        --status-file)
            (($# >= 2)) || exit 2
            status_file="$2"
            shift 2
            ;;
        --)
            shift
            break
            ;;
        *)
            printf 'CHECK parser result=FAIL detail=unknown_argument:%s\n' "$1"
            exit 2
            ;;
    esac
done

failures=0
network_interfaces=()
while IFS=: read -r interface _; do
    interface="${interface//[[:space:]]/}"
    [[ -n "$interface" ]] && network_interfaces+=("$interface")
done < <(tail -n +3 /proc/net/dev)
printf 'SANDBOX network_interfaces=%s\n' "$(IFS=,; printf '%s' "${network_interfaces[*]}")"
for interface in "${network_interfaces[@]}"; do
    if [[ "$interface" != lo ]]; then
        printf 'CHECK network_only_loopback result=FAIL detail=visible:%s\n' "$interface"
        ((failures += 1))
    fi
done
if ((${#network_interfaces[@]} == 1)) && [[ "${network_interfaces[0]}" == lo ]]; then
    printf 'CHECK network_only_loopback result=PASS\n'
elif ((${#network_interfaces[@]} == 0)); then
    printf 'CHECK network_only_loopback result=PASS detail=no_interfaces_visible\n'
fi

visible_hidraw=()
for path in /dev/hidraw*; do
    [[ -e "$path" || -L "$path" ]] && visible_hidraw+=("$path")
done
printf 'SANDBOX visible_hidraw=%s\n' "$(IFS=,; printf '%s' "${visible_hidraw[*]:-none}")"

visible_tty=()
for path in /dev/ttyACM*; do
    [[ -e "$path" || -L "$path" ]] && visible_tty+=("$path")
done
printf 'SANDBOX visible_ttyACM=%s\n' "$(IFS=,; printf '%s' "${visible_tty[*]:-none}")"

visible_usb=()
for path in /dev/bus/usb/*/*; do
    [[ -e "$path" || -L "$path" ]] && visible_usb+=("$path")
done
printf 'SANDBOX visible_usb_nodes=%s\n' "$(IFS=,; printf '%s' "${visible_usb[*]:-none}")"

for path in "${expected_nodes[@]}"; do
    if [[ ! -e "$path" && ! -L "$path" ]]; then
        printf 'CHECK aqua_node_unavailable result=PASS detail=absent path=%s\n' "$path"
    elif [[ -r "$path" || -w "$path" ]]; then
        # -r/-w use an access check only; they do not open the device.
        printf 'CHECK aqua_node_unavailable result=FAIL detail=accessible path=%s\n' "$path"
        ((failures += 1))
    else
        printf 'CHECK aqua_node_unavailable result=PASS detail=present_but_inaccessible path=%s\n' "$path"
    fi
done

inherited_matches=0
for fd in /proc/self/fd/*; do
    fd_target="$(readlink -f -- "$fd" 2>/dev/null || true)"
    [[ -n "$fd_target" ]] || continue
    for path in "${expected_nodes[@]}"; do
        if [[ "$fd_target" == "$path" ]]; then
            printf 'CHECK inherited_aqua_fd_absent result=FAIL fd=%s target=%s\n' "$fd" "$fd_target"
            ((inherited_matches += 1))
            ((failures += 1))
        fi
    done
done
if ((inherited_matches == 0)); then
    printf 'CHECK inherited_aqua_fd_absent result=PASS\n'
fi

if [[ -e /dev/aqua-120x || -L /dev/aqua-120x ]]; then
    printf 'CHECK stable_symlink_absent result=FAIL path=/dev/aqua-120x\n'
    ((failures += 1))
else
    printf 'CHECK stable_symlink_absent result=PASS path=/dev/aqua-120x\n'
fi

if [[ -e /dev/bus/usb || -L /dev/bus/usb ]]; then
    printf 'CHECK usb_bus_hidden result=FAIL path=/dev/bus/usb\n'
    ((failures += 1))
else
    printf 'CHECK usb_bus_hidden result=PASS path=/dev/bus/usb\n'
fi

for path in "${expected_sysfs[@]}"; do
    if [[ -r "$path/idVendor" && -r "$path/idProduct" ]]; then
        IFS= read -r vendor <"$path/idVendor"
        IFS= read -r product <"$path/idProduct"
        if [[ "${vendor,,}" == 1a86 && "${product,,}" == 484a ]]; then
            printf 'CHECK aqua_sysfs_identity_hidden result=FAIL path=%s\n' "$path"
            ((failures += 1))
        else
            printf 'CHECK aqua_sysfs_identity_hidden result=PASS detail=different_identity path=%s\n' "$path"
        fi
    else
        printf 'CHECK aqua_sysfs_identity_hidden result=PASS detail=identity_absent_or_inaccessible path=%s\n' "$path"
    fi
done

sysfs_matches=0
while IFS= read -r -d '' vendor_path; do
    parent="${vendor_path%/idVendor}"
    [[ -r "$parent/idProduct" ]] || continue
    IFS= read -r vendor <"$vendor_path"
    IFS= read -r product <"$parent/idProduct"
    if [[ "${vendor,,}" == 1a86 && "${product,,}" == 484a ]]; then
        printf 'CHECK aqua_vid_pid_absent_from_sysfs result=FAIL path=%s\n' "$parent"
        ((sysfs_matches += 1))
        ((failures += 1))
    fi
done < <(find /sys -xdev -type f -name idVendor -print0 2>/dev/null)
if ((sysfs_matches == 0)); then
    printf 'CHECK aqua_vid_pid_absent_from_sysfs result=PASS\n'
fi

if ((failures != 0)); then
    printf 'ISOLATION result=FAIL failures=%d command_not_executed=yes\n' "$failures"
    if [[ -n "$status_file" ]]; then
        printf '1\n' >"$status_file"
    fi
    exit 1
fi
printf 'ISOLATION result=PASS command_not_executed=%s\n' "$([[ "$probe_only" == 1 ]] && printf yes || printf no)"

if ((probe_only)); then
    if [[ -n "$status_file" ]]; then
        printf '0\n' >"$status_file"
    fi
    exit 0
fi
if (($# == 0)); then
    printf 'CHECK command result=FAIL detail=missing_command\n'
    exit 2
fi
printf 'CHECK command_gate result=PASS action=exec\n'
set +e
"$@"
command_status=$?
set -e
printf 'COMMAND exit_status=%d\n' "$command_status"
if [[ -n "$status_file" ]]; then
    printf '%d\n' "$command_status" >"$status_file"
fi
exit "$command_status"
