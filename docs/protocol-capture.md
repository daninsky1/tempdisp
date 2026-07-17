# Safe protocol-capture strategy

This phase begins only after passive enumeration, which is now documented. Capture the official Windows application's existing USB traffic; do not generate experimental Linux packets.

## Preparation

1. Use a Windows host or a Windows installation with the cooler attached directly. Prefer physical Windows for the first capture so USB passthrough does not alter timing or driver behavior.
2. Install Wireshark with USBPcap and the official Pichau software from trusted sources.
3. In Windows Device Manager and USBPcap, confirm `VID_1A86&PID_484A`, manufacturer/product, serial, hub and port. Do not select a device based only on its changing address.
4. Close unrelated software that communicates with USB HID/serial devices. Do not disconnect input devices unnecessarily.
5. Record Windows version, official software version, cooler firmware/release, USBPcap/Wireshark versions and UTC/local timestamps.
6. In Device Manager, record which `COMx` belongs to `VID_1A86&PID_484A`. Static analysis shows that `Lineng Tech.exe` selects this port with Qt SerialPort and requests 1,000,000 baud, 8N1 and no flow control.

## Capture sequence

Capture the target root hub, then restrict analysis to `1a86:484a`. USBPcap may include sibling devices on that hub, so treat the raw capture as potentially sensitive and do not publish it before checking for keyboard or security-token traffic.

Create separate capture files for controlled experiments:

1. Baseline: plug in the cooler with the official application closed.
2. Startup: launch the official application and make no UI changes for 30 seconds.
   Monitor the installed process `Lineng Tech.exe`; do not infer that the 32-bit `PCH-AQAX.exe` installer is the communicating process.
3. Static value: select one simple built-in display mode or value, if supported.
4. One-variable trials: change exactly one parameter at a time, such as 20 to 21, black to white, or one frame to another.
5. Repeat each trial at least three times and return to a known baseline between trials.
6. Shutdown: close the application normally and capture any teardown traffic.

Keep a timestamped action log beside every `.pcapng`. Do not mix animations, sensor changes and UI changes in one discovery capture.

## Analysis order

1. Verify every analyzed packet belongs to the exact target device.
2. Separate traffic by interface and endpoint:
   - interface 2, interrupt OUT `0x04` and IN `0x84`;
   - endpoint-zero HID class control transfers such as `SET_REPORT`/`GET_REPORT`;
   - CDC data interface 1, bulk OUT `0x02` and IN `0x83`;
   - ignore keyboard interface 3 except to confirm it is unrelated.
   Static evidence prioritizes CDC data interface 1 (`0x02` OUT, `0x83` IN). Still retain interface 2 traffic so the absence or presence of HID access is established empirically.
3. Reassemble URBs into application-level messages without assuming that one URB equals one command.
4. Compare repeated captures byte-by-byte. Mark constants, counters, lengths, changed fields, possible checksums and responses.
5. Test checksum hypotheses offline against captured bytes only. Do not test them on hardware.
6. Document findings in `docs/protocol.md`, including packet references and confidence levels.

Useful Wireshark display-filter fields commonly include USB vendor/product, device address, interface number and endpoint address. Confirm the exact field names offered by the installed Wireshark version rather than copying an unverified filter.

Candidate filters to validate against the installed Wireshark version are:

```text
usb.idVendor == 0x1a86 && usb.idProduct == 0x484a
usb.endpoint_address == 0x02 || usb.endpoint_address == 0x83
usb.endpoint_address == 0x04 || usb.endpoint_address == 0x84
```

For the first idle capture, test whether CDC OUT messages are 23 bytes and whether bytes 0-1 remain clear while offsets 2 onward match XOR `0x02` against the expected CPU/GPU/RAM values. This is a falsifiable static-analysis hypothesis, not a filter or a confirmed packet format. Also capture endpoint-zero class requests around port open, because the Windows serial driver should issue line coding/control operations before bulk data.

## Gate before the first Linux write

A write implementation should be proposed only when all of these are true:

- captures prove which interface and transfer mechanism the official software uses;
- initialization and teardown sequences are understood;
- message length and any checksum are deterministic;
- at least one harmless, static command is reproducible across repeated captures;
- the implementation validates VID, PID, interface number, usage page and report size before opening the device;
- the first test packet is an exact replay of a captured benign transaction, not a fabricated packet;
- recovery steps (close handle, reconnect device, power cycle cooler) are documented.

Firmware update commands, bootloader interfaces and unknown control requests are explicitly out of scope.
