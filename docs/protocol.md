# Aqua 120X USB protocol notes

Status: telemetria serial recuperada por analise estatica e capturas em COM falsa; nenhum write no dispositivo real foi tentado.

## Proven facts

- Target identity is USB `1a86:484a`, product `Temp-DISP`.
- HID interface 2 has one 64-byte interrupt OUT report and one 64-byte interrupt IN report.
- Reports have no HID Report ID in the report descriptor.
- A CDC ACM function with 64-byte bulk IN/OUT endpoints also exists.
- Interface 3 is a keyboard HID and is out of scope for display output.

## Evidencia estatica do aplicativo oficial

- O executavel principal Qt 6 enumera portas seriais por VID `0x1a86` e PID `0x484a` usando `QSerialPortInfo`.
- A porta selecionada e aberta a 1.000.000 baud, 8N1, sem flow control.
- O caminho `emitSendData` -> `slotSendData` -> `QIODevice::write` comprova escrita serial no software oficial.
- Nao ha imports/indicadores coerentes de APIs HID, SetupAPI, WinUSB ou libusb no executavel principal.

Portanto CDC/COM e o transporte usado por esse executavel. Uma captura USBPcap no hardware ainda e necessaria para confirmar a correspondencia entre COM e transfers USB do dispositivo real.

## Mensagem recuperada de telemetria

A rotina estatica em VA aproximado `0x140002ce0` monta 23 bytes. Antes da ofuscacao: byte 0 `0x74`, byte 1 booleano inicialmente associado ao nome Qt `isShowFah` e 21 bytes de CPU/GPU/RAM. Teste posterior no Aqua 120X confirmou que o comportamento no fio desse byte e `connected` (`1` ativa a exibicao). Inteiros multibyte sao anexados em ordem big-endian. Depois, todos os bytes do offset 2 ao 22 recebem XOR `0x02`; bytes 0 e 1 nao mudam. Nao foi observado checksum/CRC nesse caminho.

O mapeamento confirmado por vetores controlados, periodicidade e sequencia de abertura estao em `protocol-recovered.md`. Os scripts de codec operam apenas em buffers; transmissao ao hardware continua proibida nesta etapa.

## Pontos ainda dependentes de hardware

- O comando periodico `0x74` nao usa checksum, contador, tamanho, escape ou terminador; a aplicacao nao implementa ACK.
- Aceitacao real pelo firmware, efeitos de DTR/RTS do driver CDC e quaisquer comandos nao exercitados ainda dependem de USBPcap.
- Formato de imagens/animacoes e comandos diferentes de `0x74` permanecem desconhecidos.

No hardware-write API is present in the library yet.

## Passive-monitor observations

As capturas HID validas de 60 e 300 segundos em 2026-07-17 receberam zero reports/bytes, inclusive durante carga curta de CPU. Isto demonstra apenas ausencia de trafego HID espontaneo nessas janelas. O CDC nao foi monitorado nessa etapa e o software oficial nao foi conectado ao dispositivo.

## Evidence template for future captures

For each observed transfer, record:

| Field | Value |
|---|---|
| Capture file and packet number | |
| Official software version | |
| Action performed | |
| Interface and endpoint | |
| Transfer type/direction | |
| Setup packet (control only) | |
| Exact payload | |
| Response/acknowledgement | |
| Timing from prior packet | |
| Repeated trials identical? | |
| Interpretation confidence | |

Protocol claims should cite at least two controlled captures whenever possible.
