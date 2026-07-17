# aqua-driver

Open-source Linux support for the USB display in the Pichau Aqua 120X water cooler.

The recovered 23-byte telemetry protocol now has a C++20 codec and a user-space
Linux daemon. The current MVP sends only the AMD `k10temp` CPU temperature once
per second. Device discovery is intentionally limited to USB VID `1a86`, PID
`484a`, `cdc_acm`, and the expected CDC interface; generic `aquactl`
transmission remains blocked.

## Current capabilities

- repeatable, read-only USB/sysfs inspection;
- HIDAPI enumeration without opening the device;
- cached HID report-descriptor display;
- dynamic AMD `k10temp` discovery through `/sys/class/hwmon`;
- preference for `Tdie`, then `Tctl`, with millidegree-to-Celsius conversion;
- unit tests for sensor discovery;
- read-only HID and CDC ACM diagnostic monitors with timestamped hexadecimal logs;
- documented udev identification and safe Windows capture plan.
- static extraction/inventory of the official Inno Setup package;
- evidence that the official Qt 6 application uses CDC/COM at 1,000,000 baud, 8N1, without flow control;
- exact C++ encoding/decoding of the confirmed 23-byte telemetry frame;
- real Aqua 120X confirmation that offset 1 is `connected=1`, offset 2 is integer Celsius, and updates must be refreshed periodically;
- bounded real-device confirmation that 31-35 C display correctly at 1 Hz without flicker, followed by watchdog blanking after updates stop;
- read-only Linux collection of k10temp, CPU usage/frequency, and RAM usage;
- `aquactl` encode, decode, dry-run and read-only sysfs inspection commands;
- validated termios configuration for 1,000,000 baud, 8N1, without flow control; generic transmission remains blocked.
- non-root `aqua-daemon` managed by `systemd --user`, enabled by the user installer and updating CPU temperature at 1 Hz.

## Dependencies (Ubuntu)

```sh
sudo apt-get install cmake libhidapi-dev catch2
```

`build-essential`, `pkg-config`, `usbutils` and `udev` are also required and were already present on the inspected host. `libusb-1.0-0-dev` is not required at this stage.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Install the user daemon

After reviewing/installing the narrowly scoped udev rule, install, enable and
start the daemon without sudo:

```sh
./scripts/install-user.sh
```

The same command rebuilds and restarts the daemon after source changes. Inspect
it with:

```sh
systemctl --user status aqua-daemon.service
journalctl --user -u aqua-daemon.service -f
```

Uninstall with `./scripts/uninstall-user.sh`. See `docs/daemon.md` for the
device validation, reconnect, shutdown and logging behavior.

Run the non-writing enumerator:

```sh
./build/aqua-info
```

Encode or inspect a frame entirely in memory:

```sh
./build/aquactl dry-run --cpu-temp 10 --gpu-temp 20 --ram-usage 30
./build/aquactl decode '74 00 08 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 16 1c'
```

Collect only the supported Linux sensor fields and produce a dry-run frame:

```sh
./build/aquactl dry-run --sensors
```

`aquactl inspect-device` reads sysfs only. `aquactl transmit` remains a deliberate hard failure. The separately reviewed `transmit-once` path requires exact sysfs validation, a literal command-line acknowledgement, and a second interactive acknowledgement; it performs at most one 23-byte `write` and never retries a partial write. See `docs/linux-implementation.md` and `docs/real-device-test-plan.md`.

Monitor incoming HID reports without sending reports:

```sh
./build/aqua-monitor --duration 60
```

Observe bytes delivered by the existing CDC ACM termios configuration:

```sh
./build/aqua-serial-monitor --duration 60
```

The serial monitor never changes baud or termios. Opening a CDC tty may still cause standard kernel-generated control-line requests; details and the no-baud-sweep rationale are in `docs/diagnostics.md`.

Run the reproducible passive HID observation procedure:

```sh
./scripts/run-passive-capture.sh
```

The completed 2026-07-17 observations received zero spontaneous reports in valid 60-second and 300-second windows. See `docs/passive-observation.md` before planning further protocol work.

Run the full passive inspection and save it if desired:

```sh
./scripts/inspect-device.sh | tee inspection.txt
```

Some descriptor reads may require device-node access. The script continues with sysfs data when `lsusb -v` cannot open the node.

## udev rule

`udev/70-aqua-driver.rules` grants session access separately to HID interface
02 and the CDC interface 00 while excluding the keyboard interface. It is not
installed by the user-daemon script because changing `/etc` is an explicit
administrative action.

See `docs/daemon.md`, `docs/usb-enumeration.md`, `docs/hwmon.md`,
`docs/diagnostics.md`, `docs/protocol-recovered.md`,
`docs/linux-implementation.md` and `docs/real-device-test-plan.md` for the
current evidence, implementation, and safety boundary.

The official Windows package analysis, hashes and the isolated Wine procedure are documented in `docs/windows-software-analysis.md`, `docs/wine-isolation.md` and `wine/README.md`. No Windows executable may run until the same sandbox proves that the exact Aqua HID/CDC/USB paths and VID/PID identity are inaccessible and external networking is absent. Unrelated hidraw devices are not treated as failures.

## License

This project is released into the public domain under
[The Unlicense](LICENSE.md). Third-party software, firmware, installers and
vendor binaries are not part of this repository and are not covered by that
dedication.
