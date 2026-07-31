# Development status and command log

Date: 2026-07-17.

## Stage 1: host dependencies

Present initially: GCC/build-essential, pkg-config, usbutils (`lsusb`, `usb-devices`), udev (`udevadm`) and `usbhid-dump`. Installed through APT for this project:

- `cmake` 4.2.3;
- `libhidapi-dev` 0.15.0;
- `catch2`/`libcatch2-dev` 3.7.1.

`libusb-1.0-0-dev` and `hid-tools` were not installed because they are not needed for the current HIDAPI/sysfs implementation. Relevant commands:

```sh
dpkg-query -W build-essential cmake ninja-build pkg-config libhidapi-dev libusb-1.0-0-dev catch2 usbutils udev hid-tools
apt-cache policy cmake libhidapi-dev catch2 libusb-1.0-0-dev
sudo apt-get install -y cmake libhidapi-dev catch2
pkg-config --modversion hidapi-hidraw catch2 catch2-with-main
```

## Stage 2: passive USB enumeration

Complete for the currently attached unit. Identity, composite interfaces, drivers, endpoints, cached report descriptors, CDC node, hidraw mapping and udev properties are recorded in `usb-enumeration.md`. No USB output occurred.

The reusable command is:

```sh
./scripts/inspect-device.sh
```

## Stage 3: C++ library and read-only tool

Complete for enumeration scope. The `aqua` C++20 library exports device and hwmon APIs. `aqua-info` filters VID/PID in HIDAPI, does not open the device and labels only interface 2/page `0xff00` as the display candidate.

Validation commands:

```sh
cmake -S . -B build-make -G 'Unix Makefiles' -DCMAKE_BUILD_TYPE=Debug
cmake --build build-make
ctest --test-dir build-make --output-on-failure
./build-make/aqua-info
cmake --install build-make --prefix /tmp/aqua-driver-stage
bash -n scripts/inspect-device.sh
udevadm verify udev/70-aqua-driver.rules
```

The Ninja executable received `SIGSYS` under the execution sandbox, so Unix Makefiles were used for validation. This did not indicate a source or CMake error.

## Stage 4: static analysis of the official Windows software

Static extraction and native-code analysis are complete without executing a Windows binary. `PCH-AQAX.exe` is an Inno Setup 6.1.0 installer for a native x86-64 Qt 6/QML application named Lineng Tech. Its main executable selects a serial port by VID/PID, configures 1,000,000 baud 8N1/no flow control and writes through `QIODevice`.

A 23-byte telemetry message was reconstructed and independently confirmed through a sandboxed fake COM port: header `0x74`, the official application's `isShowFah` byte (`0` for Celsius, `1` for Fahrenheit), big-endian CPU/GPU/RAM fields and XOR `0x02` over offsets 2 onward. Static reanalysis distinguishes `isConnected`: it is a separate object field that opens/checks the serial port and prevents transmission while false, but is not appended to the frame. The Fahrenheit UI path appears to set both the flag and a `C * 9 / 5 + 32` value, but unpatched periodic updates have not established the application's continuing numeric policy. A fixed real-device vector (byte 1 equal to 1, CPU=33) made the Aqua 120X display exactly `33 C`. That observation confirms frame acceptance and CPU-temperature mapping, but it did not compare byte 1 values under identical conditions and therefore does not resolve the unit selector on this firmware. A subsequent bounded sequence displayed 31 through 35 C at 1 Hz without flicker; usbmon recorded exactly five matching writes, and the display blanked only after updates stopped. `NtWriteFile`, PTY, and usbmon therefore prove the 23-byte transport, temperature mapping, and one-second refresh requirement; physical C/F A/B validation and the official application's numeric-value policy remain pending. `config.dat` is a renamed/signed HWiNFO64 DLL used for sensors, not firmware.

The isolated Wine scripts and static inventory are ready. The isolation layer now identifies only the Aqua HID interface 02, associated CDC tty, current USB bus node and symlinks through the exact `1a86:484a` USB ancestor. Unrelated hidraw nodes no longer fail validation. Every Wine path uses a single wrapper that probes the same Firejail immediately before `exec`; partial nested-sandbox tests failed closed. Automated `wineboot` was not run. Prefix initialization, monitored installation and the first 30-60 second run must be launched from a normal graphical user terminal after the isolation probe succeeds.

The user subsequently initialized the isolated prefix and created `before-install.txt`. The first installer attempt did not install the program: Wine reported `c0000135` and no `Lineng Tech.exe` exists. Debugging proved both `wine64` and generic `wine` can load the prefix's kernel32; the failure was cross-sandbox wineserver lifecycle plus incorrect Firejail status propagation. The wrappers now terminate/wait for the dedicated wineserver, carry the inner status through a sentinel, validate the installed executable and preserve named retry logs. A new interactive retry remains pending.

## Stage 5: protocol recovery on fake serial

Completed without hardware access. The official application opened a disposable Wine `COM9` at 1,000,000 baud/8N1/no flow control. Static and dynamic evidence agrees on framing, XOR, one-second updates, a six-tick post-open delay, and absence of handshake/ACK parsing. See `protocol-recovered.md`. USBPcap remains the next safe hardware-side confirmation; no Linux write implementation has been enabled.

## Stage 3.1: passive diagnostic monitors

Implemented: `aqua-monitor` for HID interface 02 and `aqua-serial-monitor` for the correlated CDC ACM node. Both validate the complete device identity, use read-only file descriptors, support bounded durations and append timestamped hexadecimal records to stdout or a log file. Eight unit tests now pass.

The first observation attempts were permission-blocked. On 2026-07-17 the reviewed udev rule was installed and reapplied only to interface 02; `/dev/hidraw5` gained a per-session ACL while keyboard `/dev/hidraw6` remained inaccessible. Subsequent valid 60-second and 300-second HID captures each received zero reports/zero bytes, including during a short CPU-load interval. Automatic baud sweeps remain excluded because applying a baud rate sends a CDC `SET_LINE_CODING` control payload.

## Intentionally deferred

- runtime udev-rule installation;
- hardware transmission and animations;
- controlled Aqua 120X A/B validation of byte 1 with every other byte held constant;
- GPU/RAM/CPU-usage providers;
- libusb dependency;
- selection of an open-source license.

## Stage 6: user-space CPU temperature daemon

Complete for the initial MVP. `aqua-daemon` refuses root, validates exactly one
`1a86:484a` interface 00 `cdc_acm` tty, requests exclusive access, waits six
seconds and sends only the current `k10temp` CPU temperature at 1 Hz. SIGTERM
and SIGINT close the tty without a shutdown frame. Partial writes and disconnects
fail the process; the enabled user unit retries after five seconds and repeats
the full identity check.

The Release binary is installed in `~/.local/bin` and the enabled unit is in
`~/.config/systemd/user`. Its first successful service frame was logged on
2026-07-17 with CPU temperature 32 C. See `daemon.md`.
