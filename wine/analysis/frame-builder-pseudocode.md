# Frame builder pseudocode

Source: `Lineng Tech.exe`, SHA-256
`e3987d7d353474c71aa2a4a0177a94a42f256cb0893bb401c32faddac8e045cd`.
Addresses are preferred-image VAs. Names in comments come from the Qt metaobject.

```text
handlerCheckConnected(this):                         // 0x140002ce0
    if !this.isConnected:                            // +0x3c
        ok = this.transport.openMatchingPort()        // 0x140004e20
        this.isConnected = ok
        if ok:
            this.postOpenDelayTicks = 6              // +0xc0
        emit isConnectedChanged()

    if !this.isConnected:
        return
    if this.postOpenDelayTicks != 0:
        --this.postOpenDelayTicks
        return
    if this.transport.lastError != 0:
        return

    plain = bytearray()
    plain.append(0x74)
    plain.append(this.isShowFah == 1)
    plain.append(u8(this.data_cpu_temp))
    plain.append_be16(u16(this.data_cpu_fan))
    plain.append(u8(this.data_cpu_usage))
    plain.append_be16(u16(this.data_cpu_clock))
    plain.append(u8(this.data_gpu_usage))
    plain.append_be16(u16(this.data_gpu_clock))
    plain.append_be32(u32(this.data_gpu_ramUsed))
    plain.append_be32(u32(this.data_gpu_ramTotal))
    plain.append_be16(u16(this.data_gpu_fan))
    plain.append(u8(this.data_gpu_temp))
    plain.append(u8(this.data_ram_usage))

    for i in range(2, plain.size):
        plain[i] ^= 0x02

    emit emitSendData(plain)                         // 0x14004d390
```

The scalar XOR loop ends at `0x14000304d`; a vectorized branch exists only for
larger arrays and is irrelevant to the fixed 23-byte frame. No accumulator,
CRC table, sum, length field, escaping, or checksum is present.

The metaobject's method order proves the object-field names:

```text
method 15 set_send_cpu_temperature  -> +0x1c
method 16 set_send_cpu_frequency    -> +0x10
method 17 set_send_cpu_utilization  -> +0x14
method 18 set_send_cpu_fan_speed    -> +0x18
method 19 set_send_gpu_frequency    -> +0x20
method 20 set_send_gpu_utilization  -> +0x24
method 21 set_send_gpu_fan_speed    -> +0x28
method 22 set_send_gpu_memOcupancy  -> +0x2c
method 23 set_send_gpu_memTotal     -> +0x30
method 24 set_send_gpu_temperature  -> +0x34
method 25 set_send_ram_usage        -> +0x38
method 26 handlerCheckConnected     -> 0x140002ce0
```
