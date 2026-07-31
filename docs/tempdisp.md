# TempDisp GTK settings application

`tempdisp` is the GTK 4 settings window for the Aqua 120X temperature daemon.
It is deliberately separate from `aqua-daemon`: closing the window does not
stop updates to the physical display.

The window samples the same dynamically discovered AMD `k10temp` sensor once
per second and shows both the sensor value and the value that the daemon sends.
The configurable correction is an integer from -20 to +20 degrees Celsius.
Changes are saved immediately to:

```text
${XDG_CONFIG_HOME:-$HOME/.config}/tempdisp/settings.ini
```

The file stores a canonical Celsius offset and the selected output unit. Writes
use a private temporary file, `fsync`, and an atomic rename so that the daemon
never observes a partially written configuration. The daemon checks the file
before every one-second update. A malformed update is logged and ignored while
the last valid settings remain active.

The official Windows application identifies byte 1 of the telemetry frame as
its Fahrenheit selector and emits `0` for Celsius or `1` for Fahrenheit. Its QML
Fahrenheit click path also calls the CPU-temperature setter with
`data_cpu_temp_F = C * 9 / 5 + 32`. Each later
`onData_cpu_tempChanged` handler calls the setter with raw `data_cpu_temp` in
Celsius while leaving the Fahrenheit selector enabled. The controlled Cases
B/C patched builder loads directly and prove only the byte-1 difference; they
do not exercise either QML path.

An operational test on this Aqua 120X changed the persisted setting from C to F,
and the daemon logged byte 1 changing from zero to one while continuing its 1 Hz
writes. The physical suffix nevertheless remained `C`. TempDisp therefore uses
a compatibility fallback: in F mode it sends the rounded numeric conversion
`C * 9 / 5 + 32` as well as selector one. The displayed number changes, but the
firmware may retain the `C` suffix and interpret values such as 88 as high
Celsius temperatures, briefly changing the logo color.

Install the daemon, GUI command, and desktop launcher as the desktop user:

```sh
./scripts/install-user.sh
tempdisp
```

The enabled `systemd --user` unit is named `tempdisp.service` and starts at
login; the settings window does not open automatically.
`scripts/uninstall-user.sh` removes the service,
binaries, and launcher while preserving the settings file.

## Reversible Ubuntu development dependencies

Ubuntu 26.04 dependencies are managed by:

```sh
./scripts/dev-dependencies.sh install
./scripts/dev-dependencies.sh status
./scripts/dev-dependencies.sh remove
```

The installer records only packages that were absent before its APT operation
under `${XDG_STATE_HOME:-$HOME/.local/state}/tempdisp/dev-dependencies/`.
Removal is simulated first and is refused if APT proposes removing anything
outside that record. Runtime dependencies needed by the installed GTK and
HIDAPI binaries are retained, and the script never runs a generic
`apt autoremove`.

If an installation was interrupted after APT completed but before the record
was written, `./scripts/dev-dependencies.sh recover` reconstructs it from the
matching transaction in `/var/log/apt/history.log`.
