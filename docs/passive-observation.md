# Passive HID observation

Observation date: 2026-07-17.

## Scope and safety

Only the Aqua 120X HID interface 02 is in scope. Before opening the node, `aqua-monitor` validates VID `0x1a86`, PID `0x484a`, USB interface 2 and HID Usage Page `0xff00`. The keyboard interface 03 and `ttyACM0` are excluded.

The monitor uses only `open(O_RDONLY | O_NONBLOCK | O_CLOEXEC)`, `poll(POLLIN)` and `read()`. The source audit excludes `write`, `hid_write`, feature reports, libusb transfers, `tcsetattr`, modem-control ioctls and read/write opens.

## Udev access

The project rule assigns `TAG+="uaccess"` only when all of the following match: `SUBSYSTEM=="hidraw"`, VID `1a86`, PID `484a`, and `ID_USB_INTERFACE_NUM=="02"`. Usage Page is checked by the application because it is not exported as a stable udev match property by `usb_id`.

Final rule:

```udev
ACTION!="remove", SUBSYSTEM=="hidraw", KERNEL=="hidraw*", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="484a", ENV{ID_USB_INTERFACE_NUM}=="02", TAG+="uaccess", SYMLINK+="aqua-120x"
```

After installation, reload and a targeted `add` event for `hidraw5`, the resulting access was:

```text
/dev/aqua-120x -> hidraw5
/dev/hidraw5 crw-rw----+ root:root
  ACL user:<desktop-user>:rw-
  ID_USB_INTERFACE_NUM=02
  TAGS=:uaccess:seat:

/dev/hidraw6 crw------- root:root
  no ACL for daniel
  ID_USB_INTERFACE_NUM=03
  TAGS=:seat:
```

The 62-byte keyboard report interface therefore remained inaccessible. A one-second smoke test opened `hidraw5` without sudo, validated Usage Page `0xff00`, timed out normally and received zero reports.

## Observation windows

Results were read from the immutable summaries in `captures/hid-passive-60s.log` and `captures/hid-passive-300s.log`.

The 300-second session includes UTC markers for a short arithmetic CPU-load interval. Marker lines begin with `#` and are not HID reports.

| Window | UTC start | Actual duration | Reports | Bytes | First/last report |
|---|---|---:|---:|---:|---|
| 60 seconds | `2026-07-17T03:26:21.922690Z` | 60000 ms | 0 | 0 | none/none |
| 300 seconds | `2026-07-17T03:27:21.992873Z` | 300000 ms | 0 | 0 | none/none |

Both sessions ended with `status=valid termination=timeout` and the explicit message `0 reports received`. There were no `ts=` packet records.

The CPU-load markers in the long session were:

```text
start 2026-07-17T03:28:51.956573112Z
end   2026-07-17T03:29:21.41673778Z
```

No HID report appeared before, during or after that interval. Consequently there is no observed correlation between normal CPU load and spontaneous traffic from HID interface 02.

## Interpretation and limitations

The reliable conclusion is narrow: the device delivered no spontaneous HID Input Reports on its vendor interface during one valid 60-second window and one valid 300-second window, including idle and a short CPU-load interval.

This does not prove that endpoint `0x84` is unused. The display may respond only after a host command or initialization sequence. The observation also does not cover CDC ACM, endpoint-zero control traffic, suspend/resume cycles, device reconnection, or the official Windows application.

Because both valid captures contained zero reports, the next step is to capture the official Pichau software on Windows with USBPcap/Wireshark. Linux must not send fabricated, random or guessed packets. Analysis should first determine whether the official application uses HID interrupt OUT `0x04`, HID `SET_REPORT`, CDC bulk OUT `0x02`, or a combination, and identify the exact corresponding responses.
