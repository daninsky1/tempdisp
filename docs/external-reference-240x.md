# External Aqua 240X reference comparison

Source reviewed statically: `alexpedrozawd/pichau-aqua-240x-linux-driver`,
commit `960eddbc8b44a453941674b259cc1be0fc6c198b` dated 2026-07-14. No code,
installer, udev rule, or service from the external repository was executed or
installed.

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

## Resolved disagreement: offset 1

Our static reconstruction names offset 1 from the Windows application's Qt
state as `isShowFah`, producing `0` for Celsius and `1` for Fahrenheit. The
external 240X driver names the same byte `connected`, defaults it to `1`, and
states that hardware tests used this form successfully.

The first three real Aqua 120X frames used offset 1 equal to zero. A fourth test
used offset 1 equal to one and fixed CPU temperature 33; the physical display
showed exactly `33 C`. The 120X therefore confirms the external repository's
`connected` interpretation for wire behavior.

The discrepancy is best explained by a misleading or repurposed Qt property
name in the generic Windows application. Production codecs now name the field
`connected` and default it to true.

## External hardware claims

The reference repository states that fixed CPU temperatures 33 and 77 caused
its physical 240X display to show those exact values. It also documents that
the display blanks when periodic one-second updates stop. These are valuable
independent observations, but the repository does not include the author's raw
USB capture and the tested cooler is a 240X rather than this 120X. We therefore
treat them as strong leads rather than proof for our hardware.

## Safest discriminating test

The next 120X experiment should use a fixed CPU temperature of 33, offset 1 set
to one, unsupported fields zero, the established six-second delay, exactly one
frame, and a bounded ten-second open hold. Expected outcomes:

- display shows 33: CPU mapping and connected/mode flag gain strong support;
- display shows another value: byte mapping remains model-specific;
- display blanks after 1-3 seconds: the refresh watchdog is independent of the
  flag;
- display remains lit for the full hold: the flag participates in connection
  state.

Only after that discrimination should a small fixed-count 1 Hz test be run.
