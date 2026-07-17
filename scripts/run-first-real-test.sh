#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
AQUACTL="$PROJECT_ROOT/build-make/aquactl"
CAPTURE_DIR="$PROJECT_ROOT/captures/real-device"
PCAP="$CAPTURE_DIR/first-frame.pcap"
LOG="$CAPTURE_DIR/first-frame.log"
METADATA="$CAPTURE_DIR/first-frame-metadata.md"
USB_DUMP="$CAPTURE_DIR/first-frame-usbmon.txt"
KERNEL_LOG="$CAPTURE_DIR/first-frame-kernel.log"
STOP_FILE="$CAPTURE_DIR/.stop-usbmon"

if [[ ${EUID} -eq 0 ]]; then
    echo "ERROR: this script and aquactl must run as a normal user" >&2
    exit 1
fi
if [[ ! -x "$AQUACTL" ]]; then
    echo "ERROR: build-make/aquactl is missing; build the project first" >&2
    exit 1
fi
for command in tcpdump sudo fuser sha256sum od; do
    command -v "$command" >/dev/null || {
        echo "ERROR: required command not found: $command" >&2
        exit 1
    }
done

mkdir -p "$CAPTURE_DIR"
for output in "$PCAP" "$LOG" "$METADATA" "$USB_DUMP" "$KERNEL_LOG"; do
    if [[ -e "$output" || -L "$output" ]]; then
        echo "ERROR: refusing to overwrite existing capture artifact: $output" >&2
        exit 1
    fi
done
rm -f "$STOP_FILE"
: >"$LOG"
: >"$PCAP"

mapfile -t INSPECTION < <("$AQUACTL" inspect-device)
mapfile -t DEVICES < <(printf '%s\n' "${INSPECTION[@]}" |
    sed -n 's/^device="\([^"]*\)".*/\1/p')
if [[ ${#DEVICES[@]} -ne 1 ]]; then
    echo "ERROR: expected exactly one validated Aqua CDC tty; found ${#DEVICES[@]}" | tee -a "$LOG" >&2
    exit 1
fi
DEVICE="${DEVICES[0]}"
if [[ ! -c "$DEVICE" || -L "$DEVICE" ]]; then
    echo "ERROR: validated tty is absent, not a character node, or is a symlink: $DEVICE" | tee -a "$LOG" >&2
    exit 1
fi
if [[ ! -w "$DEVICE" ]]; then
    echo "ERROR: normal user cannot write the validated tty; refusing to use sudo for aquactl: $DEVICE" |
        tee -a "$LOG" >&2
    exit 1
fi

TTY_NAME="$(basename -- "$DEVICE")"
INTERFACE_PATH="$(readlink -f -- "/sys/class/tty/$TTY_NAME/device")"
USB_PATH="$INTERFACE_PATH"
while [[ "$USB_PATH" != / ]]; do
    if [[ -r "$USB_PATH/idVendor" && -r "$USB_PATH/idProduct" ]]; then
        break
    fi
    USB_PATH="$(dirname -- "$USB_PATH")"
done
if [[ "$(<"$USB_PATH/idVendor")" != 1a86 || "$(<"$USB_PATH/idProduct")" != 484a ]]; then
    echo "ERROR: sysfs USB ancestor is not 1a86:484a" | tee -a "$LOG" >&2
    exit 1
fi
if [[ "$(basename -- "$(readlink -f -- "$INTERFACE_PATH/driver")")" != cdc_acm ]]; then
    echo "ERROR: tty driver is not cdc_acm" | tee -a "$LOG" >&2
    exit 1
fi
BUS="$(<"$USB_PATH/busnum")"
DEVNUM="$(<"$USB_PATH/devnum")"
INTERFACE="$(<"$INTERFACE_PATH/bInterfaceNumber")"

if USERS="$(fuser "$DEVICE" 2>/dev/null)"; then
    echo "ERROR: another process is using $DEVICE: $USERS" | tee -a "$LOG" >&2
    exit 1
fi

{
    echo "preflight_timestamp=$(date --utc +%Y-%m-%dT%H:%M:%S.%NZ)"
    echo "user=$(id -un) uid=$EUID"
    echo "device=$DEVICE"
    echo "sysfs_interface=$INTERFACE_PATH"
    echo "sysfs_usb_ancestor=$USB_PATH"
    echo "vid=1a86 pid=484a interface=$INTERFACE driver=cdc_acm"
    echo "usb_bus=$BUS usb_device=$DEVNUM"
    echo "node_symlink=no node_type=character-device"
    echo "port_users=none"
} | tee -a "$LOG"

# Privilege is confined to loading usbmon and the short-lived capture wrapper.
sudo -n modprobe usbmon
if ! sudo -n tcpdump -D | grep -Eq "(^|[.[:space:]])usbmon${BUS}([[:space:]]|$)"; then
    echo "ERROR: tcpdump does not expose usbmon$BUS" | tee -a "$LOG" >&2
    exit 1
fi

CAPTURE_STARTED="$(date --utc +%Y-%m-%dT%H:%M:%S.%NZ)"
sudo -n bash -c '
    set -eu
    output=$1
    stop_file=$2
    interface=$3
    tcpdump -i "$interface" -U -s 0 -w "$output" >"${output}.tcpdump.log" 2>&1 &
    capture_pid=$!
    trap '\''kill -INT "$capture_pid" 2>/dev/null || true; wait "$capture_pid" 2>/dev/null || true'\'' EXIT INT TERM
    while [[ ! -e "$stop_file" ]]; do sleep 0.05; done
' bash "$PCAP" "$STOP_FILE" "usbmon$BUS" &
CAPTURE_WRAPPER_PID=$!

stop_capture() {
    : >"$STOP_FILE"
    wait "$CAPTURE_WRAPPER_PID" 2>/dev/null || true
}
trap stop_capture EXIT INT TERM
sleep 0.25

set +e
"$AQUACTL" transmit-once --device "$DEVICE" --confirm-real-device 2>&1 | tee -a "$LOG"
AQUACTL_STATUS=${PIPESTATUS[0]}
set -e
stop_capture
trap - EXIT INT TERM
CAPTURE_STOPPED="$(date --utc +%Y-%m-%dT%H:%M:%S.%NZ)"

tcpdump -nn -tttt -vvv -XX -r "$PCAP" >"$USB_DUMP" 2>&1 || true
journalctl -k --since "$CAPTURE_STARTED" --until "$CAPTURE_STOPPED" --no-pager >"$KERNEL_LOG" 2>&1 || true

FRAME_HEX="$(sed -n 's/^transmitted_frame=//p' "$LOG" | tail -n 1 | tr -d ' ')"
PCAP_HEX="$(od -An -tx1 -v "$PCAP" | tr -d ' \n')"
PAYLOAD_MATCHES=0
REMAINDER="$PCAP_HEX"
if [[ -n "$FRAME_HEX" ]]; then
    while [[ "$REMAINDER" == *"$FRAME_HEX"* ]]; do
        REMAINDER="${REMAINDER#*"$FRAME_HEX"}"
        ((PAYLOAD_MATCHES += 1))
    done
fi
PCAP_SHA256="$(sha256sum "$PCAP" | awk '{print $1}')"
WRITE_RETURN="$(sed -n 's/^write_return=//p' "$LOG" | tail -n 1)"
WRITE_CALLS="$(sed -n 's/^write_calls=\([0-9]*\).*/\1/p' "$LOG" | tail -n 1)"

cat >"$METADATA" <<EOF
# First real Aqua 120X frame

- Capture started: $CAPTURE_STARTED
- Capture stopped: $CAPTURE_STOPPED
- Device: \`$DEVICE\`
- Sysfs interface: \`$INTERFACE_PATH\`
- USB ancestor: \`$USB_PATH\`
- Identity: VID \`1a86\`, PID \`484a\`, interface \`$INTERFACE\`, driver \`cdc_acm\`
- USB address: bus \`$BUS\`, device \`$DEVNUM\`
- Requested termios: 1,000,000 baud, 8N1, no flow control
- aquactl exit status: \`$AQUACTL_STATUS\`
- write return: \`${WRITE_RETURN:-not-reached}\`
- userspace write calls: \`${WRITE_CALLS:-0}\`
- transmitted payload: \`${FRAME_HEX:-not-sent}\`
- exact payload occurrences in raw pcap: \`$PAYLOAD_MATCHES\`
- pcap SHA-256: \`$PCAP_SHA256\`
- usbmon dump: \`first-frame-usbmon.txt\`
- kernel log window: \`first-frame-kernel.log\`

The raw occurrence count is corroborated manually against the decoded usbmon
URB records before claiming success. Visual confirmation is supplied separately
by the user.
EOF

{
    echo "capture_started=$CAPTURE_STARTED"
    echo "capture_stopped=$CAPTURE_STOPPED"
    echo "pcap_sha256=$PCAP_SHA256"
    echo "payload_occurrences=$PAYLOAD_MATCHES"
    echo "aquactl_exit_status=$AQUACTL_STATUS"
} | tee -a "$LOG"

if [[ $AQUACTL_STATUS -ne 0 || "$WRITE_RETURN" != 23 || "$WRITE_CALLS" != 1 || $PAYLOAD_MATCHES -ne 1 ]]; then
    echo "ERROR: first-frame success criteria were not all met; no retry will be attempted" | tee -a "$LOG" >&2
    exit 1
fi

echo "SUCCESS: exactly one 23-byte frame was written and found once in usbmon" | tee -a "$LOG"
