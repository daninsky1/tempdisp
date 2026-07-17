# USB enumeration: Pichau Aqua 120X

Date of observation: 2026-07-16
Host: Ubuntu 26.04 LTS, Linux 7.0.0-27-generic, x86-64
Device location during inspection: bus 001, device 004, physical port `1-7`

All observations in this document were obtained with descriptor and sysfs reads. No output report, control write, bulk write, serial write, or random packet was sent.

## Identity

| Field | Value |
|---|---|
| VID | `0x1a86` (QinHeng Electronics/WCH) |
| PID | `0x484a` |
| Manufacturer | `gz-hjzn` |
| Product | `Temp-DISP` |
| Serial | `2025-03-21` |
| USB version | 1.10 |
| Device release | 0.01 |
| Speed | Full Speed, 12 Mbit/s |
| Configuration | 1, bus powered, remote wakeup |
| Maximum current | 100 mA |

Stable identity should use VID and PID. The serial may be useful to distinguish multiple units, but must not be assumed identical across devices. Bus/device numbers and `hidrawN` are dynamic and must never be hard-coded.

## Configuration and interfaces

The device is composite (`bDeviceClass=0`) with four interfaces and the udev signature `:020201:0a0000:030000:030101:`.

| Interface | Class/subclass/protocol | Kernel driver | Endpoints | Interpretation |
|---:|---|---|---|---|
| 0 | `02/02/01` | `cdc_acm` | `0x81` interrupt IN, 64 B, 1 ms | CDC ACM control |
| 1 | `0a/00/00` | `cdc_acm` | `0x02` bulk OUT, 64 B; `0x83` bulk IN, 64 B | CDC ACM data (`ttyACM0` observed) |
| 2 | `03/00/00` | `usbhid`/`hid-generic` | `0x04` interrupt OUT, 64 B, 1 ms; `0x84` interrupt IN, 64 B, 1 ms | Vendor-defined HID; display protocol candidate |
| 3 | `03/01/01` | `usbhid`/`hid-generic` | `0x85` interrupt IN, 8 B, 10 ms | Boot keyboard HID; ignore for display control |

The CDC function conforms to CDC 1.10 and advertises line coding and serial state. Its presence does not prove that the proprietary software uses it. Captures must determine whether the display traffic is HID interface 2, CDC interface 1, or both.

## HID report descriptors

Interface 2 was exposed as `hidraw5` during this observation. Its 34-byte descriptor is:

```text
06 00 ff 09 01 a1 01 09 02 26 ff 00 75 08 15 00
95 40 81 06 09 02 15 00 26 ff 00 75 08 95 40 91
06 c0
```

Decoded meaning:

- Usage Page `0xff00` (vendor-defined), Usage `0x01`, Application Collection.
- No Report ID is declared.
- Input: Usage `0x02`, logical range 0..255, 8-bit fields, count 64, flags `Data,Variable,Relative`.
- Output: Usage `0x02`, logical range 0..255, 8-bit fields, count 64, flags `Data,Variable,Relative`.
- Therefore the HID payload is exactly 64 bytes in each direction. The descriptor defines only the transport shape, not the application protocol.

Interface 3 was exposed as `hidraw6`. Its 62-byte descriptor is:

```text
05 01 09 06 a1 01 05 07 19 e0 29 e7 15 00 25 01
75 01 95 08 81 02 95 01 75 08 81 01 95 03 75 01
05 08 19 01 29 03 91 02 95 05 75 01 91 01 95 06
75 08 26 ff 00 05 07 19 00 29 91 81 00 c0
```

This is a conventional boot-keyboard report: modifier bits, reserved byte, six keycodes, and three LED output bits. It is not the display transport and must not be opened by the daemon.

## sysfs and udev mapping

Observed mapping (dynamic names shown only as evidence):

```text
/sys/bus/usb/devices/1-7
├── 1-7:1.0 -> cdc_acm -> ttyACM0
├── 1-7:1.1 -> cdc_acm
├── 1-7:1.2 -> usbhid -> hidraw5 (ID_USB_INTERFACE_NUM=02)
└── 1-7:1.3 -> usbhid -> hidraw6 (ID_USB_INTERFACE_NUM=03)
```

The proposed rule in `udev/70-aqua-driver.rules` matches all of:

- subsystem `hidraw`;
- VID `1a86`;
- PID `484a`;
- `ID_USB_INTERFACE_NUM=02`.

It deliberately excludes interface 3 and creates `/dev/aqua-120x`. The property is imported by Ubuntu's `60-persistent-hidraw.rules`. Installation and `udevadm trigger` were intentionally not performed in this phase.

## Commands used and purpose

| Command | Purpose |
|---|---|
| `lsusb` | list USB identities; sandboxed access returned libusb error -99 |
| `lsusb -v -d 1a86:484a` | read configuration, interface, endpoint and HID descriptor metadata only for the target |
| `lsusb -t` | map physical topology and bound kernel drivers |
| `usb-devices` | obtain kernel-formatted descriptors and endpoint summary |
| `udevadm info --query=all --path=...` | correlate USB device and each interface with udev properties |
| `udevadm info --attribute-walk --path=...` | find stable rule-match attributes |
| `udevadm test-builtin usb_id /sys/class/hidraw/...` | verify per-interface udev properties without triggering an event |
| reads below `/sys/bus/usb/devices` | inspect identity, class, driver and endpoint attributes |
| reads below `/sys/class/hidraw` | map hidraw nodes and read the report descriptors cached by `usbhid` |

`lsusb -v` could not open the device node as the unprivileged execution environment, so it marked report descriptors unavailable. The same descriptors were successfully read from sysfs, where the kernel had already cached them.
