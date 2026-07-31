# Aqua 120X USB protocol notes

Status: telemetria serial recuperada e transporte/temperatura validados no
Aqua 120X; o efeito fisico do seletor C/F ainda esta em validacao.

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

A rotina estatica em VA aproximado `0x140002ce0` monta 23 bytes. Antes da ofuscacao: byte 0 `0x74`, byte 1 recebe o booleano Qt `isShowFah` (`0` para Celsius, `1` para Fahrenheit) e os 21 bytes restantes carregam CPU/GPU/RAM. O estado interno `isConnected` e separado e apenas controla se o frame pode ser construido e enviado. As capturas controladas dos casos B/C confirmam o byte 1 porque patcharam diretamente os loads do builder e mantiveram os mesmos numeros; elas isolam o seletor, mas nao demonstram a politica numerica normal do aplicativo. No clique Fahrenheit, o QML chama `setIsShowFah(true)` e tambem `set_send_cpu_temperature(data_cpu_temp_F)`, com `data_cpu_temp_F = C * 9 / 5 + 32`. Em cada update normal posterior, `onData_cpu_tempChanged` volta a chamar o setter com `data_cpu_temp` bruto em Celsius, mantendo `isShowFah=true`. Inteiros multibyte sao anexados em ordem big-endian. Depois, todos os bytes do offset 2 ao 22 recebem XOR `0x02`; bytes 0 e 1 nao mudam. Nao foi observado checksum/CRC nesse caminho.

Em 2026-07-31, o daemon instalado registrou a transicao operacional de byte 1
de `0` para `1`, continuou escrevendo frames de 23 bytes a 1 Hz e o usuario
observou que o sufixo fisico permaneceu `C`. O teste nao manteve uma temperatura
fixa nem usou usbmon, portanto ainda nao exclui alguma inicializacao desconhecida,
mas demonstra que o firmware nao respondeu ao seletor no caminho testado.

O mapeamento confirmado por vetores controlados, periodicidade e sequencia de
abertura estao em `protocol-recovered.md`. Os scripts de codec operam apenas em
buffers; o daemon usa o caminho serial validado e restrito ao VID/PID do Aqua.

## Pontos ainda dependentes de hardware

- O comando periodico `0x74` nao usa checksum, contador, tamanho, escape ou terminador; a aplicacao nao implementa ACK.
- Um teste A/B fixo com usbmon ainda seria necessario para excluir requisitos
  de inicializacao, embora a transicao operacional nao tenha alterado o sufixo.
- A politica numerica que o firmware espera em Fahrenheit ainda nao foi isolada
  no hardware; o proprio QML oficial converte no clique e volta a Celsius nos
  updates seguintes.
- Comandos diferentes do frame periodico e eventuais respostas do firmware
  ainda dependem de novas capturas controladas.
- Formato de imagens/animacoes e comandos diferentes de `0x74` permanecem desconhecidos.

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
