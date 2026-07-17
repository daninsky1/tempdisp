# Passive HID captures

This directory stores read-only observations from the vendor-defined HID interface of the Pichau Aqua 120X.

Safety invariants:

- device identity must be VID `1a86`, PID `484a`;
- only USB interface `02`, HID Usage Page `0xff00`, is opened;
- interface `03` (boot keyboard) is rejected;
- the file descriptor is `O_RDONLY | O_NONBLOCK | O_CLOEXEC`;
- no output report, feature report, USB control/bulk transfer or write API is used;
- `ttyACM0` is not monitored;
- existing capture files are never overwritten by the runner.

Reproduce both observation windows after building and installing the reviewed udev rule:

```sh
./scripts/run-passive-capture.sh
```

The runner creates:

- `hid-passive-60s.log`: 60 seconds of passive observation;
- `hid-passive-300s.log`: 300 seconds, with 90 seconds idle followed by a 30-second single-process arithmetic CPU load, then idle for the remainder.

The long log includes `# event=cpu-load-start` and `# event=cpu-load-end` UTC markers. These are local file annotations written by the runner; they are not device traffic.

Each valid capture ends with a summary like:

```text
# summary status=valid termination=timeout duration_ms=60000 reports=0 bytes=0 first=none last=none message="0 reports received"
```

`status=valid` means the validated interface was successfully opened and observed for the reported duration. It is distinct from `capture_status=access-failure`, which is printed to stderr and returns exit code 3 before a log is created.

Do not edit raw packet lines after capture. Record interpretations and limitations in `docs/passive-observation.md`.

## Captures from 2026-07-17

| File | Requested/actual duration | Reports | Bytes | SHA-256 |
|---|---:|---:|---:|---|
| `hid-passive-60s.log` | 60 s / 60000 ms | 0 | 0 | `ee03cf240bff1b80f35f5bd0ba32314a19cb57e265490827c4e076bf0cc49448` |
| `hid-passive-300s.log` | 300 s / 300000 ms | 0 | 0 | `2ddd535d8a06d8adf4d1a521e995c04c86bb93a03afe1bb0a82567384e74dbab` |

Both logs ended with `status=valid termination=timeout`. The long capture contains no `ts=` data line before, during or after the CPU-load markers. These results establish that no spontaneous HID Input Report was delivered on interface 02 during the observed windows; they do not reveal the request/response protocol used by the official application.
