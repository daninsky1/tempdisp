# Recovered Lineng Tech serial telemetry protocol

## Status and evidence

The periodic telemetry command is recovered from two independent sources:

1. static reconstruction of the builder at `0x140002ce0` in the preserved
   official executable;
2. dynamic captures from the application through `QIODevice::write`,
   `NtWriteFile`, and a disposable PTY peer.

The real Aqua 120X was inaccessible for every Windows/fake-device dynamic run.
Later controlled Linux tests delivered bounded frames to the validated CDC
interface. The decisive test sent logical CPU temperatures 31 through 35 at
one-second intervals. usbmon recorded exactly five successful 23-byte bulk OUT
transfers and the display showed `31`, `32`, `33`, `34`, and `35 C` in order,
without flicker. It blanked a few seconds after updates stopped. Frame format,
temperature mapping, and the one-second refresh schedule are therefore
confirmed on the physical Aqua 120X. Every frame in that sequence used byte 1
equal to one, so it did not isolate that byte's physical effect.

A second controlled test waited 6.001 seconds after CDC control-line assertion.
The display then turned off after the frame and immediate close. usbmon shows
the close-related DTR/RTS clear 188 microseconds after bulk completion. This
makes the open-session lifetime a stronger hypothesis than incorrect baud rate
or a failure to deliver the frame.

In a third test, the port remained open for ten seconds after the single frame.
The display lit and showed `35 C`, proving a visible response to the delayed,
open CDC session. It later blanked. The transmitted logical CPU value was
`31 C`, so the numerical device-side interpretation is not yet confirmed. The
capture contains exactly one frame and DTR/RTS clear occurs 10.000 seconds after
its completion.

The user subsequently clarified that the fixed `35 C` display blanked only 1-3
seconds after the frame, while the port remained open. This rules out immediate
close/DTR clearing as the cause and strongly supports a refresh watchdog serviced
by the official application's approximately one-frame-per-second schedule.

A final bounded sequence confirmed that hypothesis directly. Five frames with
logical temperatures 31-35 were submitted at intervals of 1,000,088 us,
999,990 us, 1,000,000 us, and 1,000,008 us. All completed successfully, all five
values appeared in order, and there was no flicker while updates continued.
The display blanked only after the sequence ended. See
`captures/real-device/fifth-sequence-31-35-metadata.md`.

## Opening and schedule

The application enumerates `QSerialPortInfo::availablePorts()`. It first tries
VID:PID `1f3a:0008`, then `1a86:484a`, selects the matching `portName`, opens it
`ReadWrite`, and requests 1,000,000 baud, 8 data bits, no parity, one stop bit,
and no flow control. It does not explicitly call application-level DTR/RTS
setters in this sequence.

After a successful open it stores a six-tick delay. The timer period measured
from both PTY and `NtWriteFile` events is 1,000 ms. In `case-a-write`, setup
ended at 11212.598 and the first write occurred at 11218.586: 5.988 seconds
later. Thereafter exactly one 23-byte write occurred per tick.

No serial payload precedes the first telemetry frame. `slotRead` is an immediate
return, so there is no implemented handshake, acknowledgement parser, heartbeat
response, or response-dependent update state. Failure to receive bytes does not
stop periodic writes. A nonzero serial error prevents building; retry code
closes an already-open port before reopening it.

## Frame

The frame is fixed at 23 bytes. Multibyte integers are unsigned big-endian.
Before transmission, every byte from offset 2 through 22 is XORed independently
with `0x02`. Offsets 0 and 1 are not transformed. There is no checksum, CRC,
counter, length byte, escaping, terminator, or separate framing byte.

| Offset | Size | Field | Endianness | Transformation | Evidence |
|---:|---:|---|---|---|---|
| 0 | 1 | command `0x74` | n/a | none | static append; all dynamic frames |
| 1 | 1 | official Fahrenheit selector (`0` Celsius, `1` Fahrenheit) | n/a | none | Qt `isShowFah`; controlled C/F cases B/C |
| 2 | 1 | CPU temperature numeric field; Celsius mapping confirmed for tested vectors | n/a | XOR `0x02` | meta-method 15; cases A/B; real 31-35 sequence |
| 3 | 2 | CPU fan speed | big-endian | XOR each byte | `set_send_cpu_fan_speed`; builder |
| 5 | 1 | CPU utilization percentage | n/a | XOR `0x02` | meta-method 17; builder |
| 6 | 2 | CPU frequency in MHz | big-endian | XOR each byte | QML `MHz`; meta-method 16 |
| 8 | 1 | GPU utilization percentage | n/a | XOR `0x02` | meta-method 20; builder |
| 9 | 2 | GPU frequency in MHz | big-endian | XOR each byte | QML `MHz`; meta-method 19 |
| 11 | 4 | GPU memory occupied, MB | big-endian | XOR each byte | QML `MB`; meta-method 22 |
| 15 | 4 | GPU memory total, MB | big-endian | XOR each byte | QML `MB`; meta-method 23 |
| 19 | 2 | GPU fan speed | big-endian | XOR each byte | `set_send_gpu_fan_speed`; builder |
| 21 | 1 | GPU temperature, integer degrees | n/a | XOR `0x02` | meta-method 24; cases A/B |
| 22 | 1 | system RAM utilization percentage | n/a | XOR `0x02` | meta-method 25; cases A/B |

Fan values are raw unsigned integers. The UI contains both `RPM` and `%(PWM)`,
so the physical unit follows the selected HWiNFO sensor; the transport itself
does not encode a fan-unit flag. The controlled Cases B/C patched the relevant
builder loads and intentionally kept their temperature numbers identical, so
only offset 1 changed. This proves the selector encoding but not the official
application's QML numeric policy. The Fahrenheit click path sets
`isShowFah=true` and immediately calls the CPU-temperature setter with
`data_cpu_temp_F = C * 9 / 5 + 32`. Each later `onData_cpu_tempChanged` handler
writes raw `data_cpu_temp` in Celsius again while leaving the selector enabled.

The official application also keeps `isConnected` as a distinct internal state
that gates frame construction rather than occupying a wire field. A historical
real-120X test with byte 1 equal to one displayed `33 C`, but it changed no
byte-1 control case under otherwise identical conditions. It therefore proves
that such a frame is accepted, not that byte 1 means connected or that the unit
selector is ignored. Controlled physical selector and numeric-policy tests
remain pending. See `external-reference-240x.md` for the origin of the earlier
interpretation.

Transport bounds are exact: one-byte values `0..255`, two-byte values
`0..65535`, and memory values `0..4294967295`. Nominal percentage inputs are
`0..100`; the executable truncates its 32-bit Qt properties to the widths above
instead of performing a protocol-level clamp.

## Controlled examples

Case A controls only the three requested primary values; other fields are zero:

```text
inputs: CPU temp=10, GPU temp=20, RAM usage=30, Celsius
plain:  74 00 0a 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 14 1e
wire:   74 00 08 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 16 1c
```

Case B:

```text
inputs: CPU temp=11, GPU temp=22, RAM usage=33, Celsius
wire:   74 00 09 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 14 23
```

Case C changes only the official Fahrenheit selector from Case B:

```text
inputs: CPU temp=11, GPU temp=22, RAM usage=33, Fahrenheit selector
wire:   74 01 09 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 02 14 23
```

Cases B and C prove the official application's wire encoding but were captured
against a fake serial peer, not the physical display. Because their builder
loads were patched directly, they do not reproduce the QML click's simultaneous
converted-temperature setter call or the later raw-Celsius updates. The later
byte-1-equals-1 hardware test was not an A/B comparison, so both the selector's
visible effect and the correct Fahrenheit numeric policy on the Aqua 120X
remain unconfirmed.

On 2026-07-31 the installed daemon reloaded C and F settings and logged byte 1
changing from zero to one while successful 23-byte writes continued at 1 Hz.
The user observed that the physical suffix remained `C`. This operational test
was not a fixed-temperature usbmon capture, so it does not rule out an unknown
initialization requirement, but it shows that this 120X did not honor the
official selector in the tested path. The Linux daemon now sends a converted
numeric Fahrenheit fallback together with byte 1 equal to one.

For example, Case A CPU is `0x0a XOR 0x02 = 0x08`; GPU is
`0x14 XOR 0x02 = 0x16`; RAM is `0x1e XOR 0x02 = 0x1c`. Applying the same XOR
again recovers the plain frame. The complete recognizable multibyte vector in
`tests/test_protocol.py` proves byte order and all field widths in the codec.

## Safe codecs and Linux implementation

`include/aqua/protocol.hpp` and `src/protocol.cpp` are the production C++20
codec. `aquactl encode`, `decode`, and `dry-run` operate only on memory buffers;
the dry-run also decodes its own output as confirmation. The independent
`scripts/protocol_codec.py` implementation is used only as a test oracle.

The C++ tests reproduce Cases A, B, and C exactly and cover all field widths,
endianness, malformed sizes, round trips, and XOR boundaries. A future CDC
termios helper is tested against a pseudoterminal, but real-device transmission
is deliberately blocked. See `linux-implementation.md` and
`real-device-test-plan.md`.
