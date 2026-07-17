# Windows capture guide for the Aqua 120X

This is the Windows-specific companion to `protocol-capture.md`. Do not replay packets during this phase.

## What to monitor

- Process: installed `Lineng Tech.exe` (x86-64 Qt 6), not the Inno installer `PCH-AQAX.exe`.
- Device: the complete USB composite device `VID_1A86&PID_484A`.
- Primary static hypothesis: CDC data interface 1, bulk OUT `0x02` and bulk IN `0x83`.
- Secondary verification: vendor HID interface 2, interrupt OUT `0x04` and interrupt IN `0x84`.
- Excluded from interaction: keyboard HID interface 3.

The executable imports `Qt6SerialPort.dll`, enumerates `QSerialPortInfo::availablePorts()`, compares vendor/product IDs and configures 1,000,000 baud, 8 data bits, no parity, one stop bit and no flow control. No direct HID/SetupAPI/WinUSB/libusb evidence was found in the main executable.

## Minimum captures

1. Application closed, 30 seconds.
2. Application launch, then idle for 60 seconds.
3. One temperature/display refresh under stable idle conditions.
4. Short CPU load with no UI action, recording load start/end timestamps.
5. Normal application shutdown.

Repeat the launch/idle trial at least three times. Save each run separately with a timestamped action log. Capture the target root hub, then filter only after recording so endpoint-zero initialization and all composite interfaces remain available.

## Questions the capture must answer

- Does `Lineng Tech.exe` produce CDC bulk OUT data, HID OUT data or both?
- Is the requested CDC line coding 1,000,000/8N1?
- Is the recurring application message exactly 23 bytes?
- Does its first byte equal `0x74`, and does byte 1 track connected/display-active state? (Real 120X testing later confirmed value `1`.)
- Does de-XORing offsets 2..22 with `0x02` produce plausible CPU/GPU/RAM fields in the documented order?
- Are there replies, acknowledgements, counters, lengths or checksums outside that candidate message?
- What initialization precedes periodic updates, and what teardown follows shutdown?

Only observed answers with packet numbers belong in `protocol.md`. The absence of main-executable HID imports is not enough to conclude that HID is unused.
