# Isolated Wine analysis

This directory is reserved for a dedicated Wine prefix used only for static and controlled analysis of `PCH-AQAX.exe`.

Safety rules enforced by the scripts:

- prefix is fixed at `wine/prefix/`, never `~/.wine`;
- Wine refuses to run as root;
- `firejail --net=none --private-dev` must pass an isolation probe in the same sandbox that will execute Wine;
- the exact Aqua nodes are discovered from VID `1a86`, PID `484a`, their USB ancestor, HID interface `02` and associated CDC interfaces;
- the Aqua HID, ttyACM, USB node, `/dev/aqua-120x` and all associated symlinks must be absent or inaccessible;
- all `/dev/bus/usb`, the Aqua USB ancestor, `/sys/bus/usb` and `/run/udev` are blacklisted;
- unrelated keyboard, mouse, controller and other hidraw nodes are logged but do not fail validation;
- no winetricks or external DLL installation;
- installer/application logs are never overwritten;
- the original installer is opened read-only and its hash is recorded.

Current installer identity:

```text
SHA-256 abde89555188bd8768fc68e013370772393155e19489cd3cd0c2dffd156c6bde
SHA-1   46fb2c839e424fcc29f32814fe73d783a0662d0b
Size    51005992 bytes
Type    PE32/i386 Windows GUI, Inno Setup 6.1.0 Unicode
Product Lineng Tech
Company www.gz-haiji.com
```

Required analysis helpers, installed from Ubuntu without recommended packages:

```sh
sudo apt-get install -y --no-install-recommends firejail innoextract
```

Do not run installation until `wine/scripts/check-isolation.sh` succeeds.

Nested Firejail behavior is unreliable in an already sandboxed command runner. The scripts must be launched directly from a normal terminal session. The isolation check aborts if an exact Aqua node remains accessible or if `1a86:484a` remains visible through sysfs; unrelated hidraw nodes are allowed.

Safe interactive sequence, as a normal user and never with `sudo`:

```sh
cd /path/to/aqua-driver
./wine/scripts/check-isolation.sh
./wine/scripts/init-prefix-isolated.sh
./wine/scripts/snapshot-prefix.sh "$PWD/wine/snapshots/before-install.txt"
./wine/scripts/install-isolated.sh
```

Stop immediately unless the log contains only passing `CHECK` records and ends with `ISOLATION result=PASS command_not_executed=yes`. See `docs/wine-isolation.md` for the checks. Keep the optional desktop shortcut unchecked and do not launch the application after installation. The extracted Inno recipe has no active post-install `[Run]` entry.

After the installer exits, create the after snapshot, diff and narrowly scoped registry exports with:

```sh
./wine/scripts/post-install-audit.sh
```

The initial installation attempt is preserved in the base log names. A retry must use a safe explicit name and a matching new snapshot:

```sh
./wine/scripts/snapshot-prefix.sh "$PWD/wine/snapshots/before-install-retry1.txt"
./wine/scripts/install-isolated.sh --attempt retry1
./wine/scripts/post-install-audit.sh --attempt retry1
```
