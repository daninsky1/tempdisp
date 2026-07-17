#!/usr/bin/env bash

# Shared, read-only host discovery for the Aqua 120X isolation wrapper.
# This file is sourced; it does not open any device node.

readonly AQUA_USB_VID="1a86"
readonly AQUA_USB_PID="484a"
readonly AQUA_HID_INTERFACE="02"

AQUA_USB_LINKS=()
AQUA_USB_REAL_PATHS=()
AQUA_INTERFACES=()
AQUA_HIDRAW_NODES=()
AQUA_KEYBOARD_HIDRAW_NODES=()
AQUA_TTY_NODES=()
AQUA_USB_NODES=()
AQUA_DEVICE_LINKS=()

aqua_add_unique() {
    local -n destination="$1"
    local candidate="$2"
    local existing
    for existing in "${destination[@]}"; do
        [[ "$existing" == "$candidate" ]] && return 0
    done
    destination+=("$candidate")
}

aqua_is_below() {
    local candidate="$1"
    local ancestor="$2"
    [[ "$candidate" == "$ancestor" || "$candidate" == "$ancestor"/* ]]
}

aqua_discover_host() {
    local sys_usb_root="/sys/bus/usb/devices"
    local sys_hidraw_root="/sys/class/hidraw"
    local sys_tty_root="/sys/class/tty"
    local dev_root="/dev"

    if [[ "${AQUA_ISOLATION_TESTING:-0}" == 1 ]]; then
        sys_usb_root="${AQUA_TEST_SYS_USB_ROOT:?missing AQUA_TEST_SYS_USB_ROOT}"
        sys_hidraw_root="${AQUA_TEST_SYS_HIDRAW_ROOT:?missing AQUA_TEST_SYS_HIDRAW_ROOT}"
        sys_tty_root="${AQUA_TEST_SYS_TTY_ROOT:?missing AQUA_TEST_SYS_TTY_ROOT}"
        dev_root="${AQUA_TEST_DEV_ROOT:?missing AQUA_TEST_DEV_ROOT}"
    fi

    AQUA_USB_LINKS=()
    AQUA_USB_REAL_PATHS=()
    AQUA_INTERFACES=()
    AQUA_HIDRAW_NODES=()
    AQUA_KEYBOARD_HIDRAW_NODES=()
    AQUA_TTY_NODES=()
    AQUA_USB_NODES=()
    AQUA_DEVICE_LINKS=()

    local usb_link vendor product usb_real bus_number device_number usb_node
    local interface_link interface_number interface_class interface_real hidraw_link hidraw_real
    local tty_link tty_real node link resolved target
    shopt -s nullglob

    for usb_link in "$sys_usb_root"/*; do
        [[ -r "$usb_link/idVendor" && -r "$usb_link/idProduct" ]] || continue
        IFS= read -r vendor <"$usb_link/idVendor"
        IFS= read -r product <"$usb_link/idProduct"
        vendor="${vendor,,}"
        product="${product,,}"
        [[ "$vendor" == "$AQUA_USB_VID" && "$product" == "$AQUA_USB_PID" ]] || continue

        usb_real="$(readlink -f -- "$usb_link")"
        [[ -n "$usb_real" && -d "$usb_real" ]] || continue
        aqua_add_unique AQUA_USB_LINKS "$usb_link"
        aqua_add_unique AQUA_USB_REAL_PATHS "$usb_real"

        if [[ -r "$usb_link/busnum" && -r "$usb_link/devnum" ]]; then
            IFS= read -r bus_number <"$usb_link/busnum"
            IFS= read -r device_number <"$usb_link/devnum"
            if [[ "$bus_number" =~ ^[0-9]+$ && "$device_number" =~ ^[0-9]+$ ]]; then
                printf -v usb_node '%s/bus/usb/%03d/%03d' \
                    "$dev_root" "$((10#$bus_number))" "$((10#$device_number))"
                aqua_add_unique AQUA_USB_NODES "$usb_node"
            fi
        fi

        for interface_link in "$usb_link":*; do
            [[ -r "$interface_link/bInterfaceNumber" && -r "$interface_link/bInterfaceClass" ]] || continue
            IFS= read -r interface_number <"$interface_link/bInterfaceNumber"
            IFS= read -r interface_class <"$interface_link/bInterfaceClass"
            interface_number="${interface_number,,}"
            interface_class="${interface_class,,}"
            interface_real="$(readlink -f -- "$interface_link")"
            [[ -n "$interface_real" ]] || continue

            if [[ "$interface_class" == "03" || \
                  "$interface_class" == "02" || "$interface_class" == "0a" ]]; then
                aqua_add_unique AQUA_INTERFACES \
                    "$interface_link|number=$interface_number|class=$interface_class|real=$interface_real"
            fi

            if [[ "$interface_class" == "03" ]]; then
                for hidraw_link in "$sys_hidraw_root"/hidraw*; do
                    [[ -e "$hidraw_link/device" || -L "$hidraw_link/device" ]] || continue
                    hidraw_real="$(readlink -f -- "$hidraw_link/device")"
                    aqua_is_below "$hidraw_real" "$interface_real" || continue
                    node="$dev_root/$(basename -- "$hidraw_link")"
                    if [[ "$interface_number" == "$AQUA_HID_INTERFACE" ]]; then
                        aqua_add_unique AQUA_HIDRAW_NODES "$node"
                    else
                        # Every other HID interface below the exact Aqua USB
                        # ancestor is blocked too. In particular, interface 03
                        # is the keyboard HID and must never be used by Wine.
                        aqua_add_unique AQUA_KEYBOARD_HIDRAW_NODES "$node"
                    fi
                done
            fi

            if [[ "$interface_class" == "02" || "$interface_class" == "0a" ]]; then
                for tty_link in "$sys_tty_root"/ttyACM*; do
                    [[ -e "$tty_link/device" || -L "$tty_link/device" ]] || continue
                    tty_real="$(readlink -f -- "$tty_link/device")"
                    aqua_is_below "$tty_real" "$interface_real" || continue
                    node="$dev_root/$(basename -- "$tty_link")"
                    aqua_add_unique AQUA_TTY_NODES "$node"
                done
            fi
        done
    done

    # This stable project-specific link is blocked even when absent or broken.
    aqua_add_unique AQUA_DEVICE_LINKS "$dev_root/aqua-120x"

    # Discover every /dev symlink that resolves to one of the exact Aqua nodes.
    while IFS= read -r -d '' link; do
        resolved="$(readlink -f -- "$link" 2>/dev/null || true)"
        [[ -n "$resolved" ]] || continue
        for target in "${AQUA_HIDRAW_NODES[@]}" "${AQUA_KEYBOARD_HIDRAW_NODES[@]}" \
                      "${AQUA_TTY_NODES[@]}" "${AQUA_USB_NODES[@]}"; do
            [[ "$resolved" == "$target" ]] || continue
            aqua_add_unique AQUA_DEVICE_LINKS "$link"
        done
    done < <(find "$dev_root" -xdev -type l -print0 2>/dev/null)
}

aqua_log_host_discovery() {
    local item
    printf 'HOST identity vid=%s pid=%s hid_interface=%s\n' \
        "$AQUA_USB_VID" "$AQUA_USB_PID" "$AQUA_HID_INTERFACE"
    if ((${#AQUA_USB_LINKS[@]} == 0)); then
        printf 'HOST aqua_devices=0\n'
    fi
    for item in "${AQUA_USB_LINKS[@]}"; do printf 'HOST usb_sysfs=%s\n' "$item"; done
    for item in "${AQUA_USB_REAL_PATHS[@]}"; do printf 'HOST usb_ancestor=%s\n' "$item"; done
    for item in "${AQUA_INTERFACES[@]}"; do printf 'HOST interface=%s\n' "$item"; done
    for item in "${AQUA_HIDRAW_NODES[@]}"; do printf 'HOST aqua_hidraw=%s\n' "$item"; done
    for item in "${AQUA_KEYBOARD_HIDRAW_NODES[@]}"; do printf 'HOST aqua_keyboard_hidraw=%s\n' "$item"; done
    for item in "${AQUA_TTY_NODES[@]}"; do printf 'HOST aqua_tty=%s\n' "$item"; done
    for item in "${AQUA_USB_NODES[@]}"; do printf 'HOST aqua_usb_node=%s\n' "$item"; done
    for item in "${AQUA_DEVICE_LINKS[@]}"; do printf 'HOST aqua_symlink=%s\n' "$item"; done
}
