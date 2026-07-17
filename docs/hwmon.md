# CPU temperature through hwmon

Date of observation: 2026-07-16.

The host exposes the AMD Ryzen CPU sensor as:

```text
/sys/class/hwmon/hwmon2/name        k10temp
/sys/class/hwmon/hwmon2/temp1_label Tctl
/sys/class/hwmon/hwmon2/temp1_input 29000
```

`hwmon2` is an observation, not a stable path. The numeric index can change at boot or when drivers are loaded. The library therefore iterates every directory below `/sys/class/hwmon`, reads each `name`, and accepts only `k10temp`.

Selection policy:

1. a valid `temp*_input` labeled `Tdie` (die temperature without a control offset);
2. otherwise a valid input labeled `Tctl`;
3. otherwise the first valid unlabeled `k10temp` input, for kernel/hardware variants without labels;
4. ignore other hwmon drivers and malformed/unreadable values.

Values are parsed as signed integers in millidegrees Celsius and converted using `value / 1000.0`. The observed `29000` therefore represented 29.000 °C at the instant it was read.

The unit tests use isolated temporary fixture trees and cover Tdie preference, Tctl selection, unlabeled fallback, negative values, other drivers, malformed values and a missing hwmon root. They never write to real sysfs.

Commands used for discovery and validation:

```sh
find /sys/class/hwmon -maxdepth 1 -printf '%y %p -> %l\n'
find -L /sys/class/hwmon -maxdepth 2 -type f \( -name name -o -name 'temp*_label' -o -name 'temp*_input' \) -print -exec sed -n '1p' {} \;
ctest --test-dir build-make --output-on-failure
```
