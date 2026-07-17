# Second real-device test: six-second initial delay

## Result

Exactly one frame was sent after the recovered six-second post-open delay. The
transport succeeded, but the user observed that the display turned off. No
second frame was sent.

| Item | Result |
|---|---|
| Delay requested | 6,000 ms |
| DTR/RTS assertion to bulk submission | 6,001,097 us |
| Userspace `write` | 23/23, errno 0, not partial |
| Bulk OUT submissions | exactly 1 |
| Bulk completion | status 0, 23 bytes, 105 us |
| Bulk completion to DTR/RTS-clear submission | 188 us |
| Userspace port-open duration | 6,009,404 us |
| Visual behavior | display turned off |

## Frame

```text
logical:     74 00 1e 00 00 0d 07 7a 00 00 00 00 00 00 00 00 00 00 00 00 00 00 36
transmitted: 74 00 1c 02 02 0f 05 78 02 02 02 02 02 02 02 02 02 02 02 02 02 02 34
```

The frame represents CPU 30 C, CPU usage 13%, CPU frequency 1914 MHz, and RAM
usage 54%. Unsupported fields are zero.

## usbmon sequence

Source: `first-frame_2.usbmon`, SHA-256
`1b51c524b4125b71025d97b65f1811665c48be96a7e66351aa68e6ea2d25f8df`.

```text
102145237 S Co:1:004:0 s 21 22 0003 0000 0000 0
102146186 C Co:1:004:0 0 0
108146334 S Bo:1:004:2 -115 23 = 74001c02 020f0578 02020202 02020202 02020202 020234
108146439 C Bo:1:004:2 0 23 >
108146627 S Co:1:004:0 s 21 22 0000 0000 0000 0
108147425 C Co:1:004:0 0 0
```

There is no `SET_LINE_CODING` URB in this run. The requested termios values were
unchanged from the prior test, so the kernel did not need to issue another CDC
request. The six-second delay is confirmed independently by usbmon.

## Interpretation

The display changing only in the delayed test suggests that the initial delay
matters. The subsequent blanking is correlated with closing the tty: DTR/RTS
clear was submitted only 188 us after bulk completion. This correlation does
not yet prove causation, but it is stronger than a frame-content hypothesis.

No further frame should be sent until a separately reviewed experiment defines
how long to keep the validated port open after the single write. A continuous
loop is still unnecessary and prohibited at this stage.
