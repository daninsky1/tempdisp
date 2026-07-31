# aqua-driver

Open-source Linux support for the USB display in the Pichau Aqua 120X water
cooler.

The display telemetry path has been reverse engineered and confirmed on real
hardware. The repository now contains a C++20 protocol library, inspection and
diagnostic tools, a guarded command-line client, and a non-root user daemon.
The current daemon sends the AMD `k10temp` CPU temperature once per second.
the GTK 4 `tempdisp` application configures a persistent temperature correction
and Celsius/Fahrenheit presentation preference. The remaining telemetry fields
and image/animation commands are not yet
implemented.

## Project status

Completed and confirmed as of 2026-07-17:

- passive enumeration of the complete USB composite device, its interfaces,
  endpoints, drivers, sysfs ancestry, udev properties, and HID report
  descriptors;
- static extraction and analysis of the official Inno Setup/Qt 6 application,
  without needing the installer to access the Aqua hardware;
- dynamic confirmation of the official application's serial behavior through
  an isolated fake COM port, `QIODevice::write`, `NtWriteFile`, and a PTY;
- full recovery of the 23-byte periodic telemetry frame and an independently
  tested C++20 encoder/decoder;
- bounded Linux tests against a real Aqua 120X, correlated with `usbmon`, which
  confirmed the CDC transport, direct mapping of the tested CPU-temperature
  values, and one-second refresh requirement;
- a production-shaped, non-root `systemd --user` daemon that was installed,
  enabled, and observed sending real CPU temperature successfully;
- read-only HID/CDC diagnostic tools, strict device validation, narrowly scoped
  udev rules, and a fail-closed Wine isolation environment.

Still out of scope or unknown:

- the daemon does not yet populate CPU load/frequency, GPU, VRAM, fan, or RAM
  fields, even though some Linux collectors already exist;
- commands and formats for images, animations, brightness, or other display
  features have not been recovered;
- the official application's byte-1 Fahrenheit selector is recovered, but a
  controlled physical `0`/`1` comparison on the Aqua 120X is still pending;
- the exact watchdog timeout is only known to be a few seconds;
- generic arbitrary transmission remains deliberately blocked.

## Reverse-engineering results

### USB device

The inspected unit identifies as:

| Property | Value |
|---|---|
| VID:PID | `1a86:484a` |
| Manufacturer | `gz-hjzn` |
| Product | `Temp-DISP` |
| USB speed | Full Speed, 12 Mbit/s |
| Configuration | composite, four interfaces |

The stable identity is VID/PID and USB ancestry. Names such as `ttyACM0`,
`hidraw5`, and USB bus/device numbers are dynamic and are never hard-coded.

| Interface | Driver | Endpoints | Role established so far |
|---:|---|---|---|
| 0 | `cdc_acm` | interrupt IN `0x81` | CDC ACM control |
| 1 | `cdc_acm` | bulk OUT `0x02`, bulk IN `0x83` | confirmed telemetry transport |
| 2 | `usbhid` | interrupt OUT `0x04`, interrupt IN `0x84` | vendor HID, no observed spontaneous input |
| 3 | `usbhid` | interrupt IN `0x85` | boot keyboard, explicitly excluded |

Interface 2 advertises one 64-byte vendor-defined input report and one 64-byte
output report, with no Report ID. Valid read-only observations lasting 60 and
300 seconds received zero reports, including during a CPU-load interval. This
does not prove that the HID interface is unused; it proves only that it emitted
no spontaneous traffic in those windows.

### Official Windows application

`PCH-AQAX.exe` is an Inno Setup 6.1.0 installer for a native x86-64 Qt 6/QML
application named `Lineng Tech`. Static analysis found that the application:

- enumerates serial ports by VID/PID, trying `1f3a:0008` and then `1a86:484a`;
- opens the matching COM port read/write at 1,000,000 baud, 8 data bits, no
  parity, one stop bit, and no flow control;
- waits approximately six seconds after opening and then writes one telemetry
  frame every second;
- does not implement an application-level handshake, ACK parser, or
  response-dependent update state;
- obtains sensor data from `config.dat`, which is a renamed, signed HWiNFO64
  DLL rather than firmware;
- contains no proven firmware updater and no evidence that its main executable
  uses HID, WinUSB, or libusb for telemetry.

The installer SHA-256 is
`abde89555188bd8768fc68e013370772393155e19489cd3cd0c2dffd156c6bde`.
The extracted main executable SHA-256 is
`e3987d7d353474c71aa2a4a0177a94a42f256cb0893bb401c32faddac8e045cd`.
Third-party binaries are analysis inputs and are not covered by this project's
license.

### Recovered telemetry frame

Every update is exactly 23 bytes. Multibyte integers are unsigned big-endian.
Offsets 2 through 22 are each XORed with `0x02` before transmission; offsets 0
and 1 are unchanged. There is no checksum, CRC, counter, length byte, escaping,
or terminator.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | command `0x74` |
| 1 | 1 | official Fahrenheit selector (`0` Celsius, `1` Fahrenheit) |
| 2 | 1 | CPU temperature numeric field (Celsius confirmed for the tested vectors) |
| 3 | 2 | CPU fan speed |
| 5 | 1 | CPU utilization percentage |
| 6 | 2 | CPU frequency in MHz |
| 8 | 1 | GPU utilization percentage |
| 9 | 2 | GPU frequency in MHz |
| 11 | 4 | GPU memory used in MB |
| 15 | 4 | GPU memory total in MB |
| 19 | 2 | GPU fan speed |
| 21 | 1 | GPU temperature, integer degrees |
| 22 | 1 | system RAM utilization percentage |

For CPU temperature 10, GPU temperature 20, RAM usage 30, and the Celsius
selector, the logical and transmitted frames are:

```text
plain: 74 00 0a 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 14 1e
wire:  74 00 08 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 16 1c
```

Applying XOR `0x02` to offsets 2-22 a second time decodes the wire frame.

### Real-device confirmation

Controlled tests used only the sysfs-validated Aqua CDC tty and were recorded
with `usbmon`. The decisive test opened the port at 1,000,000 baud/8N1, waited
six seconds, and sent five frames with byte 1 equal to `1` and CPU temperatures
31-35 at 1 Hz. The physical display showed `31`, `32`, `33`, `34`, and `35 C`
in order without flicker. `usbmon` recorded exactly five matching 23-byte bulk
OUT transfers. The display blanked a few seconds after updates stopped.

This confirms that offset 2 is integer Celsius, updates can share one CDC
session, no per-frame response is required for the observed behavior, and a
periodic refresh services the display watchdog. Because that historical test
did not compare otherwise identical frames with byte 1 set to `0` and `1`, it
does not establish the selector's physical effect on the 120X or override the
official application's C/F meaning.

The controlled official-application Cases B and C kept the numeric temperature
fields fixed by patching their builder loads and therefore isolate only byte 1.
They do not by themselves establish the official numeric policy in Fahrenheit
mode. The compiled QML does: the Fahrenheit click sets `isShowFah=true` and
immediately supplies a converted `C * 9 / 5 + 32` CPU value, but each later
`onData_cpu_tempChanged` update writes the raw Celsius value again while the
selector remains one. This appears to be a click-only conversion or an
assumption that the firmware handles steady-state conversion.

## Implemented software

- `libaqua`: reusable device discovery, diagnostics, hwmon/sensor collection,
  protocol codec, and serial helpers;
- `aqua-info`: HIDAPI enumeration filtered to the Aqua VID/PID without opening
  the device;
- `aqua-monitor`: bounded, read-only monitor for vendor HID interface 02;
- `aqua-serial-monitor`: bounded, read-only monitor that preserves the existing
  tty configuration;
- `aquactl`: frame encode/decode/dry-run, Linux sensor sampling, read-only device
  inspection, and explicitly guarded real-device test paths;
- `aqua-daemon`: foreground CPU-temperature updater intended for
  `systemd --user`.

The Linux sensor layer currently knows how to collect:

| Value | Source |
|---|---|
| CPU temperature | dynamic `k10temp` discovery under `/sys/class/hwmon`; prefer `Tdie`, then `Tctl` |
| CPU utilization | aggregate deltas from `/proc/stat` |
| CPU frequency | average of available `scaling_cur_freq` policies |
| RAM utilization | `MemTotal` and `MemAvailable` from `/proc/meminfo` |

The daemon intentionally uses only CPU temperature today. It refuses root,
requires exactly one direct `ttyACM*` node whose USB ancestor is `1a86:484a`,
requires interface 00 with driver `cdc_acm`, opens with `O_NOFOLLOW`, requests
exclusive access, and revalidates the identity on every restart. Partial writes,
drain failures, and disconnects are fatal; the user unit retries after five
seconds. SIGINT/SIGTERM closes the tty without sending a shutdown frame.

The first installed service run selected `/dev/ttyACM0`, waited 6.001 seconds,
and logged a successful 23-byte update containing a real `k10temp` value of
32 C.

## Dependencies and build

On Ubuntu:

```sh
./scripts/dev-dependencies.sh install
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

The dependency script is specific to Ubuntu 26.04, records every newly
installed package, and supports `status` and safe build-only `remove` commands.
It preserves GTK/HIDAPI runtime libraries needed by the installed application.

The test suite covers protocol vectors and round trips, field widths and byte
order, malformed frames, XOR boundaries, sensor parsing, device diagnostics,
serial settings on a pseudoterminal, comparison with an independent Python
codec, daemon CLI startup, and Wine isolation discovery. `libusb-1.0-0-dev` is
not required.

Run the passive enumerator:

```sh
./build/aqua-info
```

Encode, decode, or inspect a frame entirely in memory:

```sh
./build/aquactl dry-run --cpu-temp 10 --gpu-temp 20 --ram-usage 30
./build/aquactl decode '74 00 08 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 16 1c'
./build/aquactl dry-run --sensors
./build/aquactl inspect-device
```

`aquactl transmit` is a deliberate hard failure. The historical
`transmit-once` and `transmit-sequence-test` commands remain guarded by exact
device validation and explicit confirmations; they exist to reproduce the
documented bounded experiments, not as general-purpose send commands.

## Install the user daemon

The reviewed udev rule must first provide the active desktop session access to
the Aqua CDC tty. Installing a rule under `/etc` is intentionally not automated
by this repository because it is an administrative action. The rule grants
`uaccess` only to:

- vendor HID interface 02 of `1a86:484a`, while excluding keyboard interface
  03; and
- the `ttyACM*` node for interface 00 of the same device with driver
  `cdc_acm`.

After reviewing and installing that rule, build, install, enable, and start the
daemon as the desktop user:

```sh
./scripts/install-user.sh
tempdisp
```

The same command rebuilds and restarts the daemon after source changes.

```sh
systemctl --user status tempdisp.service
journalctl --user -u tempdisp.service -f
./scripts/uninstall-user.sh
```

The GUI saves automatically to `~/.config/tempdisp/settings.ini`. The daemon
reloads a valid change within one second and continues running when the window
is closed. The selected unit sets the official byte-1 selector (`0` for
Celsius, `1` for Fahrenheit). An operational C-to-F test on this Aqua 120X kept
the physical `C` suffix even though the daemon changed the byte and continued
writing at 1 Hz. TempDisp therefore uses a numeric fallback in F mode: it sends
the corrected `C * 9 / 5 + 32` value as well as selector `1`. This makes the
number useful but cannot change the fixed suffix and may trigger the display's
high-temperature color because the firmware appears to interpret the number as
Celsius. See
[`docs/tempdisp.md`](docs/tempdisp.md).

The service runs without root and does not enable system-wide lingering.

## Diagnostics and evidence

```sh
./build/aqua-monitor --duration 60
./build/aqua-serial-monitor --duration 60
./scripts/run-passive-capture.sh
./scripts/inspect-device.sh | tee inspection.txt
```

The serial monitor never changes baud or termios. Opening a CDC tty can still
cause normal kernel-generated control-line requests, so automatic baud sweeps
remain excluded.

Detailed evidence and rationale are organized as follows:

- [`docs/protocol-recovered.md`](docs/protocol-recovered.md): recovered frame,
  schedule, examples, and evidence;
- [`captures/real-device/`](captures/real-device/): metadata for each bounded
  hardware experiment;
- [`docs/windows-software-analysis.md`](docs/windows-software-analysis.md) and
  [`docs/static-call-graph.md`](docs/static-call-graph.md): official application
  analysis;
- [`docs/usb-enumeration.md`](docs/usb-enumeration.md) and
  [`docs/passive-observation.md`](docs/passive-observation.md): USB/HID evidence;
- [`docs/linux-implementation.md`](docs/linux-implementation.md) and
  [`docs/daemon.md`](docs/daemon.md): implementation and safety boundaries;
- [`docs/wine-isolation.md`](docs/wine-isolation.md) and
  [`wine/README.md`](wine/README.md): fail-closed Windows analysis environment;
- [`docs/development-status.md`](docs/development-status.md): chronological
  development and validation log.

## License

This project is released into the public domain under
[The Unlicense](LICENSE.md). Third-party software, firmware, installers, and
vendor binaries are not part of this project and are not covered by that
dedication.
