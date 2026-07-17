# Third real-device test: ten-second post-write hold

## Result

This test changed only session lifetime. After the established six-second
initial delay, exactly one frame was sent and the CDC port remained open for ten
seconds without further writes. The display lit and showed a fixed `35 C`, then
turned off 1-3 seconds after the frame. The encoded CPU temperature was `31 C`,
so the displayed value does not yet validate the numerical mapping.

| Item | Result |
|---|---|
| Open to frame submission | 6,001,092 us |
| Bulk OUT | one submission, 23 bytes |
| Bulk completion | status 0, 23 bytes, 121 us |
| Frame completion to DTR/RTS clear | 10,000,203 us |
| Userspace open duration | 16,009,536 us |
| Visual result | fixed `35 C`; blanked 1-3 s after the frame |
| Encoded CPU temperature | `31 C` (`0x1f`, transmitted as `0x1d`) |

## Frame

```text
logical:     74 00 1f 00 00 05 07 67 00 00 00 00 00 00 00 00 00 00 00 00 00 00 36
transmitted: 74 00 1d 02 02 07 05 65 02 02 02 02 02 02 02 02 02 02 02 02 02 02 34
```

## usbmon sequence

Source: `first-frame_3.usbmon`, SHA-256
`2c26efa4c8a723de72455048ac759166c7a1702885fc1843b69707f0865cf591`.

```text
578629334 S Co:1:004:0 s 21 22 0003 0000 0000 0
578630300 C Co:1:004:0 0 0
584630426 S Bo:1:004:2 -115 23 = 74001d02 02070565 02020202 02020202 02020202 020234
584630547 C Bo:1:004:2 0 23 >
594630750 S Co:1:004:0 s 21 22 0000 0000 0000 0
594631910 C Co:1:004:0 0 0
```

Exactly one payload occurred. The user confirmed that blanking happened only
1-3 seconds after the frame, well before the port closed ten seconds after the
frame. DTR/RTS clear is therefore not the immediate cause of blanking.

## Conclusions and remaining uncertainty

The six-second initial delay and a live CDC session are sufficient to produce a
visible change. Because the display blanked while the port and DTR/RTS remained
active, the official application's one-frame-per-second behavior is now strong
evidence of a display refresh watchdog rather than merely session lifetime.

The displayed `35 C` differs from encoded `31 C`. No field in the frame carries
35. A controlled fixed-temperature vector is required before claiming an
offset or different encoding; no such additional frame has been sent.
