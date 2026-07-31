# Fourth real-device test: byte 1 = 1 and CPU = 33

## Confirmed result

The Aqua 120X displayed exactly `33 C` after receiving a frame with logical
offset 1 equal to one and logical CPU temperature equal to 33. It blanked again
after a few seconds, probably before the ten-second open hold ended.

This confirms two observations on the physical 120X:

1. a frame with offset 1 equal to one is accepted;
2. offset 2 directly carries integer CPU temperature in Celsius before XOR.

It does not determine the meaning of offset 1 because this test did not compare
otherwise-identical frames with values zero and one.

## Transport evidence

Source: `first-frame_4.usbmon`, SHA-256
`2f729b15d1988d93773f7cffd5a7d9e3ef1960036c94c83760fc911418cff803`.

```text
1831678779 S Co:1:004:0 s 21 22 0003 0000 0000 0
1837680082 S Bo:1:004:2 -115 23 = 74012302 02020202 02020202 02020202 02020202 020202
1837680175 C Bo:1:004:2 0 23 >
1847680395 S Co:1:004:0 s 21 22 0000 0000 0000 0
```

- DTR/RTS assertion to bulk submission: 6,001,303 us;
- exactly one bulk OUT;
- successful completion: 23 bytes in 93 us;
- completion to DTR/RTS clear: 10,000,220 us;
- no retry or second frame.

Logical and transmitted frames:

```text
logical:     74 01 21 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
transmitted: 74 01 23 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02
```

## Reassessment of offset 1

The original conclusion called offset 1 `connected`. A later review of the
official application disproved that naming: `isConnected` is a distinct field
that only gates sending, while `isShowFah` is appended at offset 1. Controlled
fake-serial captures also change only this byte between Celsius and Fahrenheit.
The production codecs therefore identify it as the Fahrenheit selector
(`0 = C`, `1 = F`). A sustained A/B observation of the physical 120X suffix is
still needed to establish whether this firmware honors that selector.

Because a single valid frame still expires after a few seconds while
the port remains open, the next bounded test should send a small fixed number of
identical frames at one-second intervals. This will confirm the refresh
watchdog without introducing an unbounded daemon.
