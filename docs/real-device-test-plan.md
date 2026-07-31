# First real-device frame test plan

Status: the first single-write test completed technically on 2026-07-17. One
23-byte frame was accepted by the tty and appeared exactly once in usbmon, but
the display remained at its previous static `88 C`. The functional result is
therefore negative. No second frame was sent.

The reviewed implementation command is now `aquactl transmit-once`. It requires
both `--device` and the literal `--confirm-real-device`, revalidates sysfs before
opening, and still asks for `SEND-ONE-FRAME` interactively. The generic
`aquactl transmit` command remains blocked. `scripts/run-first-real-test.sh`
wraps the bounded usbmon capture and refuses to overwrite existing artifacts.

## Preconditions

1. Confirm from sysfs that the selected tty has USB ancestor VID `1a86`, PID `484a`, driver `cdc_acm`, and belongs to the expected CDC function. Do not accept a user-supplied arbitrary tty path.
2. Record the tty, USB bus/device numbers, interface descriptors, permissions, and current display state.
3. Prepare simultaneous usbmon capture restricted to the Aqua bus/device. Start capture before opening the tty.
4. Review the exact frame offline with both the C++ decoder and the independent Python decoder.

## First experiment

1. Use one conservative, recognizable frame, with supported CPU/RAM values in normal ranges and every unsupported GPU/fan/VRAM field set to zero.
2. Open only the validated Aqua CDC ACM tty and configure 1,000,000 baud, 8N1, no flow control.
3. Perform exactly one 23-byte write. Check the complete write result; do not retry a short or failed write automatically.
4. Close the descriptor immediately. There must be no periodic loop, reconnect loop, handshake guess, or second frame.
5. Stop and preserve usbmon immediately after the write.
6. Visually record whether the display accepted the values, showed corruption, reset, or did not change.
7. Correlate the single userspace frame with the captured USB CDC transfer and document all timestamps and return codes.

Only after that single frame is confirmed visually and in usbmon may a separately reviewed test consider a second frame or periodic updates. No random packets, HID writes, baud sweeps, firmware actions, resets, or speculative handshakes are part of this plan.

## First execution evidence

The execution used CPU 30 C, CPU usage 17%, CPU frequency 2095 MHz, and RAM
usage 54%, with unsupported fields zero. Userspace returned 23 from its only
write and closed after 12,511 microseconds. usbmon recorded one endpoint-2 bulk
OUT with the exact payload and a successful 23-byte completion. Full evidence
is in `captures/real-device/first-frame-metadata.md`.

The most specific next test is a single frame after the approximately six-second
post-open delay observed in the official application. This changes only timing;
it must not add a loop or retry. It remains pending separate review.

That delayed test was subsequently performed. usbmon confirmed 6.001 seconds
from DTR/RTS assertion to the only bulk frame. The display then turned off. The
tty close cleared DTR/RTS only 188 microseconds after frame completion, making
session lifetime the leading next hypothesis. Evidence is in
`captures/real-device/second-frame-delay6-metadata.md`. No further frame was
sent.

The reviewed ten-second post-write hold was then tested. The display lit and
showed `35 C`, while the frame encoded `31 C`; it later blanked. This confirms a
visible device response but leaves both refresh/session lifetime and numerical
mapping unresolved. See `captures/real-device/third-frame-hold10-metadata.md`.

The user clarified that blanking occurred 1-3 seconds after the frame, before
the ten-second hold ended. Session close is therefore not the immediate cause.

Before that periodic test, an external Aqua 240X reference introduced what was
then considered a more discriminating single-frame experiment: its driver
names offset 1 `connected` and always sends one, while all our earlier real
tests sent zero. This motivated a fixed CPU value of 33 with offset 1 set to
one, the validated six-second delay and a ten-second hold. See
`external-reference-240x.md`. The external name was not backed by a published
capture or a zero-versus-one comparison.

That frame was accepted and the 120X displayed exactly `33 C`. At the time this
was recorded as confirmation of `connected/display-active`; static
reassessment now shows that conclusion was too strong. In the official
application `isConnected` is a distinct local field that only controls whether
the handler sends, while `isShowFah` is the value appended at offset 1 (`0` for
Celsius, `1` for Fahrenheit). Because the real runs changed more than offset 1,
they were not an A/B unit test. The `33 C` result confirms frame acceptance and
offset 2 as the direct displayed integer, but not the meaning or physical
polarity of offset 1.

The display still expired after a few seconds. A subsequent bounded test sent
31, 32, 33, 34 and 35 C at 1 Hz. All five values appeared in order without
flicker, usbmon recorded exactly five successful writes, and the display
blanked a few seconds after updates stopped. This confirms the refresh
watchdog. See `captures/real-device/fifth-sequence-31-35-metadata.md`.

No further exploratory write is required for transport, temperature mapping or
refresh timing. One narrowly scoped unit-selector test remains pending: send
equal bounded 1 Hz blocks with the raw numeric temperature fixed at a safe 33,
varying only offset 1 between zero and one, and repeat with the order reversed.
Do not convert 33 C to 91 F until the suffix behavior is known, because an
unrecognized selector could present 91 as Celsius and trigger the display's
high-temperature indication. This isolates the selector only; it does not
assert that the official application always sends Celsius. Its Fahrenheit
click prepares a converted value once, while each later
`onData_cpu_tempChanged` update writes raw Celsius with the selector still
enabled. What the physical firmware expects remains unknown. Any next real-device stage must retain exact
device validation, a bounded failure policy, usbmon evidence and clean shutdown
behavior.
