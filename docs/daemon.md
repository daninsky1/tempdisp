# TempDisp user service

## Scope

`aqua-daemon` is the production-shaped service for the Pichau Aqua 120X. It
runs entirely as the logged-in user and sends the CPU temperature reported by
AMD `k10temp`, after applying the persistent correction configured by
`tempdisp`. Byte 1 is the official Fahrenheit selector (`0` for Celsius, `1`
for Fahrenheit), and every other telemetry field is zero. GPU, fan, VRAM, CPU
usage/frequency and RAM are intentionally deferred.

The daemon runs in the foreground; `systemd --user` owns its lifecycle. It does
not fork, write PID files, access HID, use `/dev/bus/usb`, require capabilities,
or run as root.

## Device and transport safety

Before opening anything, the process requires exactly one tty discovered by
the existing sysfs validator:

- USB ancestor VID `1a86`, PID `484a`;
- direct `/dev/ttyACM*` character node, not a symlink;
- USB interface 00;
- kernel driver `cdc_acm`.

It opens that node with `O_WRONLY|O_NOCTTY|O_CLOEXEC|O_NOFOLLOW`, requests
exclusive tty ownership with `TIOCEXCL`, and configures 1,000,000 baud, 8N1 and
no hardware/software flow control. It waits six seconds, then sends one
confirmed 23-byte `0x74` frame per second. A partial write, drain failure or
device disconnect is fatal; systemd closes the process and retries after five
seconds. The full identity check is repeated on every new process start.

SIGINT and SIGTERM cause a clean close. As requested for this MVP, shutdown
sends no special frame and does not try to blank the display; it simply closes
the descriptor. If shutdown happens during the initial delay, zero frames are
sent.

Before each update the daemon reloads
`${XDG_CONFIG_HOME:-$HOME/.config}/tempdisp/settings.ini`. A missing file means
zero correction. Invalid content is logged once and the last valid settings
remain active. Celsius mode sends the corrected Celsius value directly.
Fahrenheit mode rounds `C * 9 / 5 + 32`, saturates it to `0..255`, and sends the
converted numeric value while also setting byte 1 to one.

This policy is not attributed to the official application. Its QML Fahrenheit
click path sets both `isShowFah=true` and a converted `C * 9 / 5 + 32` CPU value,
then each later `onData_cpu_tempChanged` update writes raw Celsius again while
leaving the selector enabled. On the tested Aqua 120X, an operational C-to-F
transition changed byte 1 but the user still observed a `C` suffix. The daemon
therefore applies the numeric fallback requested for this model. Values such as
88 may be treated as high Celsius temperatures by the firmware and can change
the logo color.

## Install and update

The reviewed udev rule must already provide the active user an ACL for the Aqua
CDC tty. The daemon itself never needs `sudo`.

```sh
./scripts/install-user.sh
```

The script performs a Release build, installs `aqua-daemon` and `tempdisp` to
`~/.local/bin`, adds the desktop launcher under `~/.local/share/applications`,
installs the unit under `~/.config/systemd/user/`, enables it for
`default.target`, and restarts it.
Running the same command after modifying the source is the supported
edit/build/restart workflow.

Useful commands:

```sh
systemctl --user status tempdisp.service
systemctl --user restart tempdisp.service
journalctl --user -u tempdisp.service -f
./scripts/uninstall-user.sh
```

The unit is enabled by default after installation and starts with the user's
systemd session. It does not enable system-wide boot lingering. If the device
is absent, the service remains enabled and retries without opening unrelated
tty devices.

## Logging

Normal mode records device identity, serial settings, the first successful
frame, shutdown and errors. It deliberately avoids one journal entry per
second. Running `aqua-daemon --verbose` manually logs every frame and its hex
payload, but a manual instance will be rejected by exclusive tty ownership
while the service is active.

## Current installation validation

On 2026-07-17 the unit was installed for user `daniel`, enabled and started
without root. It selected `/dev/ttyACM0` through the `1a86:484a` sysfs ancestor,
waited 6.001 seconds, and logged its first successful 23-byte frame with a
`k10temp` value of 32 C. The resident process used approximately 1 MiB. Visual
confirmation remains with the user.
