# Static call graph for serial telemetry

```text
QML Timer.onTriggered (1,000 ms observed)
  -> Sysctl::handlerCheckConnected [qt_static_metacall method 26]
     -> frame builder 0x140002ce0
        |-- when disconnected
        |    -> openMatchingPort 0x140004e20
        |       -> try VID:PID 1f3a:0008
        |       -> otherwise try VID:PID 1a86:484a
        |          -> enumerate/configure 0x140004ef0
        |             -> QSerialPortInfo::availablePorts
        |             -> vendorIdentifier/productIdentifier/portName
        |             -> QSerialPort::setPortName
        |             -> QIODevice::open(ReadWrite)
        |             -> 1,000,000 baud, 8N1, no flow control
        |-- append fixed 23-byte QByteArray
        |-- XOR bytes [2, 23) with 0x02
        -> emitSendData 0x14004d390
           -> QMetaObject::activate
              -> Transport::slotSendData 0x140005160
                 -> QIODevice::isOpen
                 -> QIODevice::write 0x14000518f
                    -> Qt6SerialPort::QSerialPort::writeData
                       -> Windows WriteFile/NtWriteFile
```

`Transport::slotRead` at `0x140005150` is an immediate return. Consequently the
application has no implemented acknowledgement parser or device-response state
machine on this transport. `slotSerialError` only forwards nonzero Qt serial
errors. No second application-level serial write builder was found.
