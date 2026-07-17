# Fake serial captures

These captures were made with the real Aqua inaccessible inside Firejail. A
pair of disposable `socat` PTYs was created inside the sandbox; Wine `COM9`
pointed to one endpoint and `capture-pty.py` read the peer. `/dev/bus/usb`, the
Aqua sysfs ancestor, both Aqua HID interfaces, `/dev/ttyACM0`, and
`/dev/aqua-120x` remained absent or inaccessible. Network access was disabled.

Relevant runs:

| Run | Result |
|---|---|
| `controlled2` | four unmodified sensor-zero frames, proving the application's original builder reaches the PTY |
| `case-a` | CPU=10, GPU=20, RAM=30, Celsius |
| `case-b` | CPU=11, GPU=22, RAM=33, Celsius |
| `case-c` | same values as B, Fahrenheit |
| `case-a-write` | case A plus timestamped Wine `WriteFile`/`NtWriteFile` logging |

The failed `first-run` and `controlled1` logs are retained because they document
the PTY-specific `IOCTL_SERIAL_GET_HANDFLOW` and modem-status limitations that
motivated the narrowly scoped compatibility patches.

`case-a-write` correlates three layers:

- application call site `QIODevice::write` at `0x14000518f` (static);
- Wine handle `0x170`: three `NtWriteFile` calls of `0x17` bytes, each returning
  `SUCCESS (23)` at timestamps 11218.586, 11219.586, and 11220.586;
- PTY peer: the matching three complete payloads, one second apart.

Wine's channel logger does not emit a native stack trace. The caller chain was
therefore established independently from the static call sites recorded in
`wine/analysis/serial-write-sites.csv` and `docs/static-call-graph.md`.

No bytes in this directory were replayed to hardware.
