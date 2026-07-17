#!/usr/bin/env bash

set -Eeuo pipefail

readonly VID="1a86"
readonly PID="484a"
readonly SYS_USB="/sys/bus/usb/devices"
readonly SYS_HIDRAW="/sys/class/hidraw"

section() {
    printf '\n===== %s =====\n' "$1"
}

run_read_only() {
    printf '\n$'
    printf ' %q' "$@"
    printf '\n'
    if ! "$@"; then
        printf '[warning] command failed; inspection continues\n' >&2
    fi
}

for command in lsusb usb-devices udevadm find readlink od stat; do
    if ! command -v "$command" >/dev/null 2>&1; then
        printf 'Missing required command: %s\n' "$command" >&2
        exit 1
    fi
done

mapfile -t devices < <(
    for candidate in "$SYS_USB"/*; do
        [[ -f "$candidate/idVendor" && -f "$candidate/idProduct" ]] || continue
        [[ "$(<"$candidate/idVendor")" == "$VID" ]] || continue
        [[ "$(<"$candidate/idProduct")" == "$PID" ]] || continue
        printf '%s\n' "$candidate"
    done
)

if ((${#devices[@]} == 0)); then
    printf 'Pichau Aqua 120X (%s:%s) was not found. No device was accessed.\n' "$VID" "$PID" >&2
    exit 2
fi

section "Safety scope"
printf 'Read-only inspection. Target VID:PID: %s:%s\n' "$VID" "$PID"
printf 'No device node is opened for output and no udev trigger is issued.\n'
printf 'Matched sysfs devices:\n'
printf '  %s\n' "${devices[@]}"

section "Host and dependencies"
run_read_only uname -a
run_read_only lsb_release -a
for command in lsusb usb-devices udevadm usbhid-dump hid-decode cmake pkg-config; do
    if path="$(command -v "$command" 2>/dev/null)"; then
        printf '%-16s %s\n' "$command" "$path"
    else
        printf '%-16s missing (optional unless noted above)\n' "$command"
    fi
done

section "lsusb"
run_read_only lsusb

section "lsusb -v (strictly filtered by VID:PID)"
run_read_only lsusb -v -d "$VID:$PID"

section "lsusb topology"
run_read_only lsusb -t

section "usb-devices"
run_read_only usb-devices

for device in "${devices[@]}"; do
    device_real="$(readlink -f "$device")"
    device_name="$(basename "$device")"

    section "USB device $device_name"
    for attribute in idVendor idProduct manufacturer product serial version speed busnum devnum \
                     bDeviceClass bDeviceSubClass bDeviceProtocol bNumInterfaces bMaxPower; do
        if [[ -r "$device/$attribute" ]]; then
            printf '%-24s %s\n' "$attribute" "$(<"$device/$attribute")"
        fi
    done
    run_read_only udevadm info --query=all --path="$device"
    run_read_only udevadm info --attribute-walk --path="$device"

    section "Interfaces and endpoints for $device_name"
    for interface in "$SYS_USB/$device_name":*; do
        [[ -e "$interface" ]] || continue
        printf '\nInterface %s\n' "$(basename "$interface")"
        for attribute in bInterfaceNumber bAlternateSetting bNumEndpoints bInterfaceClass \
                         bInterfaceSubClass bInterfaceProtocol; do
            if [[ -r "$interface/$attribute" ]]; then
                printf '  %-22s %s\n' "$attribute" "$(<"$interface/$attribute")"
            fi
        done
        if [[ -L "$interface/driver" ]]; then
            printf '  %-22s %s\n' driver "$(basename "$(readlink -f "$interface/driver")")"
        else
            printf '  %-22s %s\n' driver none
        fi
        for endpoint in "$interface"/ep_*; do
            [[ -d "$endpoint" ]] || continue
            printf '  Endpoint %s\n' "$(basename "$endpoint")"
            for attribute in bEndpointAddress bmAttributes wMaxPacketSize bInterval direction type; do
                if [[ -r "$endpoint/$attribute" ]]; then
                    printf '    %-20s %s\n' "$attribute" "$(<"$endpoint/$attribute")"
                fi
            done
        done
        run_read_only udevadm info --query=all --path="$interface"
    done

    section "hidraw nodes and cached report descriptors for $device_name"
    for hidraw in "$SYS_HIDRAW"/hidraw*; do
        [[ -e "$hidraw" ]] || continue
        hid_device="$(readlink -f "$hidraw/device")"
        [[ "$hid_device" == "$device_real"/* ]] || continue
        node="$(basename "$hidraw")"
        printf '\n%s -> %s\n' "$node" "$hid_device"
        if [[ -r "$hidraw/device/uevent" ]]; then
            run_read_only sed -n 1,120p "$hidraw/device/uevent"
        fi
        if [[ -r "$hidraw/device/report_descriptor" ]]; then
            printf 'Report descriptor (hex):\n'
            run_read_only od -An -v -tx1 "$hidraw/device/report_descriptor"
        else
            printf 'Report descriptor is not readable.\n'
        fi
        run_read_only udevadm test-builtin usb_id "$hidraw"
        if [[ -e "/dev/$node" ]]; then
            run_read_only stat -c '%A %U:%G %t:%T %n' "/dev/$node"
        else
            printf '/dev/%s is not visible in this environment.\n' "$node"
        fi
    done

    section "CDC ACM nodes for $device_name"
    for tty in /sys/class/tty/ttyACM*; do
        [[ -e "$tty" ]] || continue
        tty_device="$(readlink -f "$tty/device")"
        [[ "$tty_device" == "$device_real"/* ]] || continue
        printf '%s -> %s\n' "$(basename "$tty")" "$tty_device"
        if [[ -e "/dev/$(basename "$tty")" ]]; then
            run_read_only stat -c '%A %U:%G %t:%T %n' "/dev/$(basename "$tty")"
        fi
    done
done

section "Summary"
printf 'Inspection completed without writing to USB.\n'
printf 'Review every matched identity before any future protocol experiment.\n'
