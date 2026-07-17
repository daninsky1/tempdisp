#!/usr/bin/env bash

set -Eeuo pipefail

readonly TEST_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$TEST_DIR/../.." && pwd)"
fixture="$(mktemp -d /tmp/aqua-isolation-test.XXXXXX)"
trap 'rm -rf -- "$fixture"' EXIT

sys="$fixture/sys"
dev="$fixture/dev"
usb="$sys/devices/usb1/1-7"
mkdir -p "$sys/bus/usb/devices" "$sys/class/hidraw" "$sys/class/tty" \
    "$usb/1-7:1.0" "$usb/1-7:1.1" \
    "$usb/1-7:1.2/0003:1A86:484A.0001" \
    "$usb/1-7:1.3/0003:1A86:484A.0002" \
    "$sys/devices/usb1/1-8/1-8:1.2/0003:9999:9999.0003" \
    "$dev/bus/usb/001" "$dev/serial/by-id"

printf '1a86\n' >"$usb/idVendor"
printf '484a\n' >"$usb/idProduct"
printf '1\n' >"$usb/busnum"
printf '9\n' >"$usb/devnum"
printf '00\n' >"$usb/1-7:1.0/bInterfaceNumber"
printf '02\n' >"$usb/1-7:1.0/bInterfaceClass"
printf '01\n' >"$usb/1-7:1.1/bInterfaceNumber"
printf '0a\n' >"$usb/1-7:1.1/bInterfaceClass"
printf '02\n' >"$usb/1-7:1.2/bInterfaceNumber"
printf '03\n' >"$usb/1-7:1.2/bInterfaceClass"
printf '03\n' >"$usb/1-7:1.3/bInterfaceNumber"
printf '03\n' >"$usb/1-7:1.3/bInterfaceClass"

ln -s ../../../devices/usb1/1-7 "$sys/bus/usb/devices/1-7"
ln -s ../../../devices/usb1/1-7/1-7:1.0 "$sys/bus/usb/devices/1-7:1.0"
ln -s ../../../devices/usb1/1-7/1-7:1.1 "$sys/bus/usb/devices/1-7:1.1"
ln -s ../../../devices/usb1/1-7/1-7:1.2 "$sys/bus/usb/devices/1-7:1.2"
ln -s ../../../devices/usb1/1-7/1-7:1.3 "$sys/bus/usb/devices/1-7:1.3"

mkdir -p "$sys/class/hidraw/hidraw9" "$sys/class/hidraw/hidraw10" "$sys/class/hidraw/hidraw11"
ln -s "$usb/1-7:1.2/0003:1A86:484A.0001" "$sys/class/hidraw/hidraw9/device"
ln -s "$usb/1-7:1.3/0003:1A86:484A.0002" "$sys/class/hidraw/hidraw10/device"
ln -s "$sys/devices/usb1/1-8/1-8:1.2/0003:9999:9999.0003" "$sys/class/hidraw/hidraw11/device"
mkdir -p "$sys/class/tty/ttyACM9"
ln -s "$usb/1-7:1.0" "$sys/class/tty/ttyACM9/device"

touch "$dev/hidraw9" "$dev/hidraw10" "$dev/hidraw11" "$dev/ttyACM9" "$dev/bus/usb/001/009"
ln -s "$dev/ttyACM9" "$dev/serial/by-id/aqua"

export AQUA_ISOLATION_TESTING=1
export AQUA_TEST_SYS_USB_ROOT="$sys/bus/usb/devices"
export AQUA_TEST_SYS_HIDRAW_ROOT="$sys/class/hidraw"
export AQUA_TEST_SYS_TTY_ROOT="$sys/class/tty"
export AQUA_TEST_DEV_ROOT="$dev"
source "$PROJECT_ROOT/wine/scripts/aqua-isolation-common.sh"
aqua_discover_host

[[ "${AQUA_HIDRAW_NODES[*]}" == "$dev/hidraw9" ]]
[[ "${AQUA_KEYBOARD_HIDRAW_NODES[*]}" == "$dev/hidraw10" ]]
[[ " ${AQUA_HIDRAW_NODES[*]} " != *" $dev/hidraw11 "* ]]
[[ " ${AQUA_KEYBOARD_HIDRAW_NODES[*]} " != *" $dev/hidraw11 "* ]]
[[ "${AQUA_TTY_NODES[*]}" == "$dev/ttyACM9" ]]
[[ "${AQUA_USB_NODES[*]}" == "$dev/bus/usb/001/009" ]]
[[ " ${AQUA_DEVICE_LINKS[*]} " == *" $dev/serial/by-id/aqua "* ]]
[[ " ${AQUA_INTERFACES[*]} " == *"number=02|class=03"* ]]
[[ " ${AQUA_INTERFACES[*]} " == *"number=03|class=03"* ]]

printf 'PASS: Aqua vendor/keyboard HID, CDC tty, USB node and symlinks discovered; unrelated hidraw ignored.\n'
