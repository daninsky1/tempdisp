# Fifth real-device test: bounded 31-35 C sequence

## Result

The Aqua 120X displayed `31`, `32`, `33`, `34`, and `35 C` in order. The
changes occurred at approximately one-second intervals and the display did not
flicker while frames continued. A few seconds after the fifth and final frame,
the display blanked.

This controlled test confirms on the physical Aqua 120X that:

1. logical offset 2 is the displayed integer Celsius value;
2. a new frame is accepted while the same CDC session remains open;
3. one frame per second keeps the display active and stable;
4. the display has a refresh watchdog and blanks after updates stop;
5. no per-frame handshake or response is needed for the observed behavior.

## Procedure

The explicit, bounded test command was:

```text
./build-make/aquactl transmit-sequence-test --device /dev/ttyACM0 --confirm-real-device
```

It validated the exact `1a86:484a` `cdc_acm` tty, opened it as the normal user,
requested 1,000,000 baud/8N1/no flow control, waited six seconds, issued exactly
five 23-byte writes at 1 Hz, held the already-open descriptor for four seconds,
and closed it. It had no retry or unbounded loop. No HID interface was opened.

All fields other than offset 1 (`1`) and CPU temperature were zero. The logical
temperatures were 31, 32, 33, 34, and 35. The test was originally documented
with offset 1 named `connected`; later static analysis established that the
official application places `isShowFah` there. Since this sequence did not vary
the byte, it proves temperature transport and refresh timing but not its
semantics or the physical C/F behavior.

## usbmon evidence

Source: `first-frame_5.usbmon`, SHA-256
`eef907cb5f1b217ce3ec62f13748a1427345922541f163443e672dfab3a8698f`.

```text
3217413547 S Bo:1:004:2 -115 23 = 74011d02 02020202 02020202 02020202 02020202 020202
3217413682 C Bo:1:004:2 0 23 >
3218413635 S Bo:1:004:2 -115 23 = 74012202 02020202 02020202 02020202 02020202 020202
3218413716 C Bo:1:004:2 0 23 >
3219413625 S Bo:1:004:2 -115 23 = 74012302 02020202 02020202 02020202 02020202 020202
3219413755 C Bo:1:004:2 0 23 >
3220413625 S Bo:1:004:2 -115 23 = 74012002 02020202 02020202 02020202 02020202 020202
3220413792 C Bo:1:004:2 0 23 >
3221413633 S Bo:1:004:2 -115 23 = 74012102 02020202 02020202 02020202 02020202 020202
3221413835 C Bo:1:004:2 0 23 >
```

There are exactly five bulk OUT submissions and five successful 23-byte
completions. The submission intervals are 1,000,088 us, 999,990 us, 1,000,000
us, and 1,000,008 us. No sixth telemetry write appears in the capture.

The wire temperature bytes are respectively `1d`, `22`, `23`, `20`, and `21`,
which decode through XOR `0x02` to `1f`, `20`, `21`, `22`, and `23` (decimal
31-35). The capture therefore matches both the planned frames and the visual
observation exactly.

## Conclusion and limitation

The periodic refresh requirement is now confirmed rather than inferred. The
exact watchdog timeout has not been measured; the evidence only supports “a
few seconds”. No more hardware writes are required to implement a conservative
1 Hz updater. A daemon should still be reviewed separately and should stop
cleanly on serial errors rather than retrying indefinitely.
