# Linux proof of concept

## Safety boundary

`aquactl` defaults to memory-buffer operations only. `inspect-device` reads `/sys/class/tty` and the USB ancestry in sysfs without opening the reported `/dev` node. The generic `transmit` command exits with status 4 and the message `TRANSMISSION BLOCKED`.

The explicitly reviewed `transmit-once` path requires
`--confirm-real-device`, a sysfs-validated direct character node, and the
literal interactive response `SEND-ONE-FRAME`. It samples Linux sensors, makes
one `write(23)` call, never retries a partial write, drains only bytes already
accepted, and closes immediately. It refuses root execution.

The temporary `transmit-sequence-test` path is also explicit and hard-coded. It
was used once to send exactly five frames (31-35 C) at 1 Hz, with no automatic
retry or unbounded loop. The physical display showed all five values without
flicker, then blanked a few seconds after the sequence stopped. Generic
`transmit` remains blocked.

No command accepts an arbitrary path such as `/dev/ttyS0`. Every transport path
must use a result returned by the validated discovery path: USB ancestor VID
`1a86`, PID `484a`, tty name `ttyACM*`, kernel driver `cdc_acm`, and CDC control
interface 0. The associated USB data interface is owned by the same CDC ACM
function.

## Components

- `aqua/protocol.hpp` and `protocol.cpp`: pure 23-byte codec, explicit big-endian operations, and XOR at offsets 2–22 only;
- `aqua/sensors.hpp` and `sensors.cpp`: read-only Linux sensor collection, independent from framing;
- `aqua/serial.hpp` and `serial.cpp`: exact sysfs identity filtering and termios configuration/write helpers;
- `aquactl`: buffer CLI and read-only device inspection.
- `aqua-daemon`: foreground, non-root CPU-temperature updater for `systemd --user`.

The serial configuration helper is tested on a pseudoterminal and has been
confirmed in bounded physical tests: 1,000,000 baud, 8 data bits, no parity, 1
stop bit, and neither hardware nor software flow control.

## Commands

```sh
aquactl encode --cpu-temp 10 --gpu-temp 20 --ram-usage 30
aquactl decode '74 00 08 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 16 1c'
aquactl dry-run --cpu-temp 10 --gpu-temp 20 --ram-usage 30
aquactl dry-run --sensors
aquactl inspect-device
```

Numeric options are range-checked against their protocol widths. Decimal and `0x`-prefixed hexadecimal input are accepted. `decode` rejects a frame unless it has exactly 23 bytes, command `0x74`, and a unit flag of 0 or 1. The codec models that byte after the official application's `isShowFah` field: 0 means Celsius and 1 means Fahrenheit. The application's distinct `isConnected` state only gates transmission and is not encoded in this frame.

`dry-run` prints the typed input values, logical frame, transmitted frame, byte count, and a decode of that transmitted frame. It also prints `serial_opened=no bytes_written=0`.

## Linux sensor mapping

| Protocol field | Linux source | Method |
|---|---|---|
| CPU temperature | `/sys/class/hwmon` | dynamically find `k10temp`; prefer `Tdie`, then `Tctl`; convert millidegrees and round to degrees |
| CPU utilization | `/proc/stat` | two aggregate CPU samples; calculate non-idle delta over total delta |
| CPU frequency | `/sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq` | dynamically average available policies and convert kHz to MHz |
| RAM utilization | `/proc/meminfo` | `(MemTotal - MemAvailable) / MemTotal` |

CPU fan, GPU utilization/frequency, VRAM used/total, GPU fan, and GPU temperature are not implemented. They remain exactly zero unless the user explicitly provides a dry-run value. No value is fabricated.

## Validation

The C++ tests reproduce Cases A, B, and C exactly, test maximum 16- and 32-bit
fields, endian order, encode/decode round trips, malformed frames, and XOR
boundaries. A separate test invokes `scripts/protocol_codec.py` as an
independent oracle. Serial settings are validated against a disposable
pseudoterminal and bounded real-device usbmon captures. The 31-35 C sequence is
documented in `captures/real-device/fifth-sequence-31-35-metadata.md`.

## User daemon

The first daemon MVP deliberately narrows sensor collection to `k10temp` CPU
temperature. It sets byte 1 from the configured display unit using the official
application's convention (`isShowFah=0` for Celsius and `isShowFah=1` for
Fahrenheit), leaves all other fields zero, waits six seconds after opening the
validated CDC tty, and refreshes at 1 Hz. The prior `connected` name for this
byte has been retired: connection is a separate local state in the official
application. The current Linux path keeps the numeric CPU field in Celsius
in C mode. In F mode it sets `isShowFah=1` and sends the rounded converted
numeric value as a compatibility fallback. The compiled official QML sends a
converted value once on the Fahrenheit click, then every later
`onData_cpu_tempChanged` update writes raw Celsius again while leaving the
selector enabled. The tested 120X kept its `C` suffix during an operational
C-to-F transition, so the fallback changes only the useful number and may
trigger its high-temperature color. On SIGTERM or SIGINT it closes the tty
without a shutdown frame. Installation, lifecycle, reconnect behavior and
commands are documented in `daemon.md`.
