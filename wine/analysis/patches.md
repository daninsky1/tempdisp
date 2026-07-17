# Fake serial selection patch

The original installed executable is preserved with SHA-256
`e3987d7d353474c71aa2a4a0177a94a42f256cb0893bb401c32faddac8e045cd`.
The patching script refuses any other source hash and writes only below
`wine/analysis/patched/`.

The three-patch fake-PTY build has SHA-256
`94aacffa1f50a9daab4e08265de5f4de6d3bf22cce0b42915c7dfd74e137ad2e`.

| PE VA | File offset | Original | Replacement | Effect |
|---|---:|---|---|---|
| `0x140004f8d` | `0x438d` | `75 0e` (`jne 0x140004f9d`) | `eb 1e` (`jmp 0x140004fad`) | Select the current `QSerialPortInfo` entry without comparing VID/PID |
| `0x1400050d9` | `0x44d9` | `74 3b` (`je 0x140005116`) | `90 90` | Ignore only the false return from `QSerialPort::setFlowControl` caused by Wine's PTY `IOCTL_SERIAL_GET_HANDFLOW` limitation |
| `0x1400051b0` | `0x45b0` | `85 d2` (`test edx,edx`) | `c3 90` (`ret`) | Suppress the fake PTY's asynchronous modem-status error before it is emitted to the application's connection state |

The target block at `0x140004fad` is the application's existing “port found”
path: it obtains `portName`, opens the existing `QSerialPort`, and applies the
original 1,000,000-baud 8N1/no-flow-control setup. The patch does not alter
framing, sensor values, write calls, licensing, or any protection mechanism.

The second patch was added after the first fake-port run proved that Wine opened
`COM9` and set 1,000,000 baud/8N1, but a Linux PTY returned `ENOTTY` for modem
hand-flow status. All preceding configuration calls and the actual flow-control
request are retained; only that return value is prevented from marking the
otherwise-open disposable port as disconnected.

Wine subsequently reports another PTY-specific limitation from
`TIOCGICOUNT`/`TIOCMGET` while servicing `IOCTL_SERIAL_WAIT_ON_MASK`. The third
patch changes only `Transport::slotSerialError` into an immediate return so this
synthetic modem-status failure cannot tear down the fake test connection. It
does not change `slotSendData`, `QIODevice::write`, or error behavior in the
preserved executable.

Dependencies beside the patched PE are symbolic links to the installed copy so
Qt can use its normal `applicationDirPath` lookup. Only the PE itself differs.

## Controlled field-load variants

`patch-controlled-cases.py` starts from the hash-checked fake-port build and
creates `case-a`, `case-b`, and `case-c`. These patches replace only four loads
inside the frame builder; they do not replace the builder, XOR loop, signal, or
write path.

| VA | File offset | Original | Replacement form | Controlled field |
|---|---:|---|---|---|
| `0x140002d71` | `0x2171` | `41 0f b6 5d 3f` | `bb UU 00 00 00` | unit selector |
| `0x140002da0` | `0x21a0` | `0f b6 41 34` | `b0 GG 90 90` | GPU temperature |
| `0x140002da9` | `0x21a9` | `41 0f b6 7d 1c` | `bf CC 00 00 00` | CPU temperature |
| `0x140002db5` | `0x21b5` | `0f b6 41 38` | `b0 RR 90 90` | RAM usage |

Here `CC`, `GG`, `RR`, and `UU` are respectively the controlled CPU, GPU, RAM,
and Celsius/Fahrenheit values. This is a disk equivalent of an in-memory mock;
the preserved executable and fake-port base remain hash-verifiable.

The resulting hashes are:

- case A: `56b8f2b82db0f255a3fa8412ed6e489bba9da2d8aa265efd311ae4282358e9ab`;
- case B: `cebfac7146a3582498fee80d1a1dd154afee287eed74f5ef9b4198154a914f61`;
- case C: `0f3c5ba1bb14fe968cf50d7e1fb4cf1e1da03954dd86c6584ef03b6cd9ef9317`.
