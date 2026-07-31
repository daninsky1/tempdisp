# External Aqua 240X reference comparison

Source reviewed statically:
[`alexpedrozawd/pichau-aqua-240x-linux-driver`](https://github.com/alexpedrozawd/pichau-aqua-240x-linux-driver),
commit [`960eddbc8b44a453941674b259cc1be0fc6c198b`](https://github.com/alexpedrozawd/pichau-aqua-240x-linux-driver/commit/960eddbc8b44a453941674b259cc1be0fc6c198b)
dated 2026-07-14. No code, installer, udev rule, or service from the external
repository was executed or installed.

## Agreements

The Aqua 240X reference independently reports the same:

- WCH Temp-DISP VID/PID `1a86:484a`;
- CDC ACM serial transport at 1,000,000 baud, 8N1, no flow control;
- 23-byte command beginning with `0x74`;
- identical field offsets and big-endian widths;
- XOR `0x02` only at offsets 2-22;
- no checksum, terminator, handshake, or serial response;
- one frame per second;
- display blanking shortly after updates stop.

These points agree with our independent static reconstruction, fake-serial
captures, and three real-device usbmon captures.

## Reassessment of offset 1

The official Windows application has two distinct fields. `isConnected`
controls port opening and prevents the telemetry handler from sending while
the transport is unavailable; it is not appended to the message. The separate
Qt field `isShowFah` is appended as offset 1. Its setter, persisted `Show Fah`
setting, default value and UI label establish the application's convention:
`0` for Celsius and `1` for Fahrenheit.

The external 240X driver names the same byte `connected`, defaults it to `1`,
and states that hardware tests used this form successfully. It does not expose
a Celsius/Fahrenheit option, publish a raw capture that associates the byte
with connection state, or report a controlled comparison of zero and one.
Its field name is therefore an implementation assumption, not independent
proof of the byte's meaning.

The first three real Aqua 120X frames used offset 1 equal to zero. A fourth test
used offset 1 equal to one and fixed CPU temperature 33; the physical display
showed exactly `33 C`. Those runs differed in timing, session lifetime and
temperature and were not a controlled A/B test. The fourth run proves that the
frame was accepted and that offset 2 carried the displayed numeric value; it
does not prove a `connected` meaning or disprove `isShowFah`. Production codecs
therefore model offset 1 as the official application's Fahrenheit selector,
while its polarity and support on the physical 120X remain to be validated.

This field identification does not settle what the physical firmware expects
in the numeric field. The compiled official QML sets the Fahrenheit flag and a
converted `C * 9 / 5 + 32` value together on the click, but each later
`onData_cpu_tempChanged` update writes raw Celsius again while leaving the flag
enabled. The controlled fake-serial cases patched the flag load directly and
do not exercise either QML path.

## External hardware claims

The reference repository states that fixed CPU temperatures 33 and 77 caused
its physical 240X display to show those exact values. It also documents that
the display blanks when periodic one-second updates stop. These are valuable
independent observations, but the repository does not include the author's raw
USB capture and the tested cooler is a 240X rather than this 120X. We therefore
treat them as strong leads rather than proof for our hardware.

## Safest discriminating test

Transport and the one-second watchdog are already confirmed. The remaining
120X experiment should send two equal, bounded 1 Hz blocks with a safe fixed
numeric temperature such as 33 and every other byte identical. One block uses
offset 1 equal to zero and the other uses one; a second run should reverse the
order to exclude startup or timeout effects. usbmon and a visual recording
should cover the complete comparison.

The numeric field must remain 33 in both blocks until the suffix behavior is
known. Converting it to 91 before confirming Fahrenheit could instead display
`91 C` and trigger the cooler's high-temperature indication. A suffix change
would validate the selector; no change would show only that this 120X firmware
ignored it under the tested conditions. Until this A/B test is complete, no
claim about physical polarity, conversion, or firmware support is proven. This
test deliberately isolates the selector; it does not decide which numeric form
the Aqua 120X firmware expects when that selector is enabled.
