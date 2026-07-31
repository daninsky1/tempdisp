# Sixth real-device observation: operational C/F toggle

## Result

On 2026-07-31 the installed `tempdisp.service` reloaded `display_unit=C` and
sent CPU 39 with the Fahrenheit flag cleared. Thirteen seconds later it reloaded
`display_unit=F` and sent CPU 38 with the flag set. The user observed that the
physical display still used the `C` suffix.

Relevant journal records:

```text
13:16:56 settings-loaded display-unit=C
13:16:56 frame=54 cpu-temperature-sent-c=39 fahrenheit-flag=0 bytes=23
13:17:09 settings-loaded display-unit=F
13:17:09 frame=67 cpu-temperature-sent-c=38 fahrenheit-flag=1 bytes=23
```

The service remained active without serial errors. A two-second `/proc` check
after the toggle showed `syscw` increasing by two and `wchar` by 46, exactly two
additional 23-byte writes. File descriptor 3 still pointed directly to
`/dev/ttyACM0`.

## Limitation and consequence

This was an operational observation rather than a fixed-temperature usbmon
capture: the CPU changed from 39 to 38, and no video or raw USB trace was saved.
It therefore does not exclude an unknown initialization condition. It does show
that the settings path, daemon reload, selector change and 1 Hz serial writes
were working while the suffix remained Celsius.

For useful F-mode numbers, TempDisp now sends the rounded Fahrenheit conversion
as a compatibility fallback while retaining the official selector value one.
Because this firmware appears to treat the numeric field as Celsius, the fixed
suffix can remain `C` and high converted values can trigger its red temperature
indication.
