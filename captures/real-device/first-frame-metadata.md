# First real Aqua 120X frame

## Result

The first controlled real-device transmission completed technically successfully
on 2026-07-17, but failed functionally. The user reported that the display did
not change: it remained at the pre-test static `88 C`. No blink, reset, or other
abnormal behavior was reported. No second frame was sent.

| Item | Evidence |
|---|---|
| Process identity | `daniel`, UID 1000; no sudo |
| TTY | `/dev/ttyACM0`, direct character node `166:0` |
| USB identity | VID `1a86`, PID `484a`, bus 1/device 4 |
| Interface | USB interface 00, driver `cdc_acm` |
| Termios requested | 1,000,000 baud, 8N1, no flow control |
| Open | `2026-07-17T21:39:46.308791Z` |
| Close | `2026-07-17T21:39:46.321302Z` |
| Userspace open duration | 12,511 microseconds |
| `write` result | 23 of 23 bytes, errno 0, not partial |
| Userspace writes | exactly 1; no automatic retry |
| Drain/close | both successful |
| usbmon payload matches | exactly 1 |
| Kernel errors | none in the capture window |
| Visual result | no change; display remained at static `88 C` |

## Sensor values and frames

Available Linux values were CPU 30 C, CPU usage 17%, CPU frequency 2095 MHz,
and RAM usage 54%. CPU fan and every GPU/VRAM field were zero.

```text
logical:
74 00 1e 00 00 11 08 2f 00 00 00 00 00 00 00 00 00 00 00 00 00 00 36

transmitted:
74 00 1c 02 02 13 0a 2d 02 02 02 02 02 02 02 02 02 02 02 02 02 02 34
```

## usbmon evidence

The source is the completed textual capture `first-frame.usbmon`, SHA-256:

```text
a34979a19aae107e944cd381e485de57a6830009c9443bbb79074b094dadc6d4
```

Relevant records are lines 17480-17487:

```text
3055425037 S Co:1:004:0 s 21 22 0003 0000 0000 0
3055425675 C Co:1:004:0 0 0
3055425697 S Co:1:004:0 s 21 20 0000 0000 0007 7 = 40420f00 000008
3055428668 C Co:1:004:0 0 7 >
3055428685 S Bo:1:004:2 -115 23 = 74001c02 02130a2d 02020202 02020202 02020202 020234
3055428734 C Bo:1:004:2 0 23 >
3055428767 S Co:1:004:0 s 21 22 0000 0000 0000 0
3055430671 C Co:1:004:0 0 0
```

The first class request is CDC `SET_CONTROL_LINE_STATE` with value `0x0003`
(DTR and RTS asserted by normal CDC open behavior). `SET_LINE_CODING` carries
`40 42 0f 00 00 00 08`: little-endian 1,000,000 baud, one stop bit, no parity,
and 8 data bits. The only bulk OUT uses endpoint 2, contains exactly 23 bytes,
and completes with status 0 and length 23 after 49 microseconds. Closing causes
`SET_CONTROL_LINE_STATE(0x0000)`; queued input URBs are then cancelled with
status `-2`, which is consistent with immediate close rather than a transfer
failure.

The control sequence from first open-related request through close-request
completion spans 5,634 microseconds. The textual capture was supplied instead
of pcap/pcapng, so no binary pcap artifact is claimed.

## Interpretation and next hypothesis

USB completion proves delivery to the CDC transport, not acceptance by the
display firmware. A concrete timing difference exists: the bulk frame was
submitted only 17 microseconds after `SET_LINE_CODING` completed, and the port
was closed almost immediately. The recovered official application waits about
5.988 seconds after a successful open before its first telemetry frame.

The next separately reviewed experiment should change only the pre-write timing:
open/configure the same validated tty, wait six seconds, send the same single
frame once, drain, and close without retry or periodic loop. If that still has
no effect, a later experiment can independently test a short post-write hold
before close. Neither experiment has been executed.
