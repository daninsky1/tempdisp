# Analise do software oficial para Windows

Data da analise: 2026-07-17. Estado: extracao e analise estatica concluidas; instalacao e primeira execucao ainda nao realizadas. Reavaliacao do offset 1: 2026-07-31.

Nenhum binario Windows foi executado para produzir este documento. O dispositivo USB e suas interfaces nao foram abertos.

## Instalador

| Campo | Resultado |
|---|---|
| Arquivo original | `PCH-AQAX.exe` |
| Tamanho | 51.005.992 bytes |
| Modificacao | 2026-04-16 14:10:22 -0300 |
| SHA-256 | `abde89555188bd8768fc68e013370772393155e19489cd3cd0c2dffd156c6bde` |
| SHA-1, somente identificacao | `46fb2c839e424fcc29f32814fe73d783a0662d0b` |
| Formato | PE32/i386, Windows GUI |
| Tecnologia | Inno Setup 6.1.0 Unicode |
| Produto/publicador declarados | Lineng Tech / `www.gz-haiji.com` |

O PE possui um diretorio de seguranca. O PKCS#7 extraido contem um certificado para Guangzhou Haiji Intelligent Technology Co., Ltd. e uma cadeia Certum. Isto confirma a presenca do material Authenticode, nao uma validacao criptografica completa da assinatura.

`innoextract --test` aceitou o arquivo e a extracao estatica preservou 1.375 arquivos em `wine/extracted/installer/`. O hash do instalador original permaneceu inalterado.

## Receita do instalador

O script Inno `2025110503A.iss`, incluido no proprio instalador, declara:

- `AppId` `{B23A043B-BE3B-4C2E-AD2D-A2ECE27BA1A6}`;
- destino padrao `{autopf}\Lineng Tech`;
- associacao de arquivo `.myp`;
- atalho no menu de programas e atalho opcional, inicialmente desmarcado, na area de trabalho;
- duas regras `[Files]` que incluem o executavel principal, motivo pelo qual a extracao preservou duas copias identicas;
- nenhuma entrada `[Run]` ativa: a unica linha esta comentada, portanto o instalador nao deve iniciar o aplicativo ao final;
- `PrivilegesRequired=lowest` esta comentado. Logo, vale o padrao administrativo do Inno, embora o Wine continue sendo executado como o usuario normal.

Nao ha regra estatica para servico, driver, inicializacao automatica ou firmware. O aplicativo contem logica opcional para `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, associada ao ajuste de auto-run da interface; seu comportamento padrao ainda depende da execucao controlada.

## Aplicativo real e framework

O instalador nao e o aplicativo portatil. O executavel instalado esperado e:

```text
C:\Program Files (x86)\Lineng Tech\Lineng Tech.exe
```

Esse e o destino estatico mais provavel porque o instalador Inno e de 32 bits e nao declara `ArchitecturesInstallIn64BitMode`; o caminho real sera registrado pelo diff. Na extracao ele aparece como `app/Lineng Tech.exe$0` e `$1`; ambas as copias tem 38.815.680 bytes e SHA-256 `e3987d7d353474c71aa2a4a0177a94a42f256cb0893bb401c32faddac8e045cd`.

O executavel e PE32+ x86-64, nativo C++/MSVC, com Qt 6 e QML. As evidencias incluem imports de `Qt6Core.dll`, `Qt6Gui.dll`, `Qt6Widgets.dll`, `Qt6Qml.dll` e `Qt6SerialPort.dll`, alem do conjunto de modulos Qt Quick/QML extraido. Nao ha CLR header, `mscoree.dll`, `app.asar`, runtime Python ou JVM.

## Transporte encontrado

### Evidencia positiva para CDC serial

O executavel importa e chama `QSerialPortInfo::availablePorts`, `vendorIdentifier`, `productIdentifier`, `portName` e os metodos de `QSerialPort`. A funcao em torno de VA `0x140004e5d` chama a enumeracao com:

```text
VID = 0x1a86
PID = 0x484a
```

Depois de selecionar a porta correspondente, o codigo em torno de `0x140005078` configura:

| Parametro | Valor estatico |
|---|---:|
| Baud rate | 1.000.000 |
| Data bits | 8 |
| Paridade | nenhuma |
| Stop bits | 1 |
| Flow control | nenhum |
| Open mode | valor 3, coerente com `QIODevice::ReadWrite` |

O transporte possui slots `slotRead`, `slotSerialError` e `slotSendData`. `slotSendData` verifica se a porta esta aberta e chama `QIODevice::write(QByteArray const&)`.

Conclusao de alta confianca: o aplicativo principal usa a funcao CDC/COM do dispositivo. Isto substitui a hipotese anterior de que HID interface 02 seria o transporte mais provavel.

### Evidencia sobre HID

Nao foram encontrados imports ou indicadores coerentes de `hid.dll`, `HidD_*`, `HidP_*`, SetupDi, cfgmgr32, WinUSB, libusb ou DeviceIoControl no executavel principal. A simples presenca de interfaces HID no dispositivo nao prova seu uso pelo aplicativo.

Conclusao limitada: nao ha evidencia estatica de que o executavel principal use HID. Uma captura USBPcap ainda deve confirmar que nenhum processo auxiliar ou mecanismo indireto acessa HID.

## Mensagem periodica candidata

A rotina em torno de `0x140002ce0` constroi um `QByteArray` com 23 bytes, emite `emitSendData(QByteArray)` e chega ao `QIODevice::write`. A estrutura abaixo e obtida da ordem dos `QByteArray::append`; os significados vem dos nomes de propriedades Qt e portanto ainda sao candidatos:

| Offset | Tamanho | Valor antes do XOR | Interpretacao candidata | Confianca |
|---:|---:|---|---|---|
| 0 | 1 | `0x74` | comando/cabecalho | alta para o byte; baixa para o nome |
| 1 | 1 | booleano | `isShowFah`: `0` para Celsius, `1` para Fahrenheit | alta para a intencao do aplicativo; pendente no 120X |
| 2 | 1 | campo de 8 bits | temperatura numerica da CPU | alta; confirmada pelos vetores reais 31-35 |
| 3 | 2 | big-endian | fan da CPU | media |
| 5 | 1 | campo de 8 bits | utilizacao da CPU | media |
| 6 | 2 | big-endian | frequencia da CPU em MHz | media |
| 8 | 1 | campo de 8 bits | utilizacao da GPU | media |
| 9 | 2 | big-endian | frequencia da GPU | media |
| 11 | 4 | big-endian | VRAM usada | media |
| 15 | 4 | big-endian | VRAM total | media |
| 19 | 2 | big-endian | fan da GPU | media |
| 21 | 1 | campo de 8 bits | temperatura da GPU | media |
| 22 | 1 | campo de 8 bits | uso de RAM | media |

### Reavaliacao do offset 1

A desassemblagem separa dois estados que antes haviam sido confundidos. O
campo interno `isConnected`, no offset `+0x3c` do objeto, faz a rotina tentar
abrir a porta e impede que ela monte ou envie um frame enquanto a conexao nao
estiver pronta. Ele nao e anexado a mensagem. Depois dessa verificacao, a
rotina carrega outro campo, no offset `+0x3f`, e o anexa imediatamente depois
de `0x74`, formando o byte 1.

O metaobjeto Qt identifica `+0x3f` como `isShowFah`. `setIsShowFah` grava o
booleano diretamente nesse campo, a configuracao persistente usa a chave
`Show Fah`, e a interface contem a opcao `Display Fahrenheit`. O valor inicial
e zero. Em conjunto, essas evidencias estabelecem a semantica pretendida pelo
aplicativo oficial: byte 1 igual a zero para Celsius e igual a um para
Fahrenheit. `isConnected` continua sendo apenas o estado local que controla se
o envio pode acontecer.

O significado do seletor nao determina, sozinho, qual valor numerico o firmware
espera no campo de temperatura. No clique Fahrenheit, o QML compilado chama
`setIsShowFah(true)` e carrega `data_cpu_temp_F`, calculado por
`C * 9 / 5 + 32`. Em cada mudanca normal posterior da temperatura, o handler
`onData_cpu_tempChanged` chama o setter com `data_cpu_temp` bruto em Celsius e
mantem `isShowFah=true`; nao existe um handler equivalente para a propriedade
F. Os casos controlados B/C isolaram o byte 1 alterando diretamente seu
carregamento e nao exercitam nenhum desses dois caminhos. O valor esperado pelo
firmware ainda depende de validacao fisica.

Essa conclusao estatica ainda nao prova que o firmware do Aqua 120X respeite o
seletor. Um teste real com byte 1 igual a um e temperatura logica 33 mostrou
`33 C`, mas nao houve uma comparacao controlada entre zero e um mantendo todo o
resto identico. Esse teste confirma a aceitacao do frame e o valor numerico da
temperatura; nao confirma a unidade, a polaridade ou suporte do firmware. A
validacao fisica A/B permanece pendente.

Depois da montagem, a rotina aplica XOR `0x02` a cada byte do offset 2 ate o ultimo. Os offsets 0 e 1 ficam inalterados. Nao foi localizado checksum/CRC nessa rotina. O tamanho transmitido e o tamanho corrente do `QByteArray`, 23 bytes; nao ha evidencia de reports HID de 64 bytes neste caminho.

O software parece usar um `Timer` QML chamado `timer_check_connected`, com `interval`, `running`, `repeat` e `onTriggered`. Esse nome e o estado `isConnected` se referem a disponibilidade da porta e ao controle da rotina de envio, nao ao byte 1. O intervalo numerico e a periodicidade real de envio ainda nao foram provados estaticamente.

## Coleta dos sensores

`config.dat` nao e uma configuracao: `file` o identifica como DLL PE32+ x86-64. O binario tem secoes UPX, exporta por ordinais, identifica-se internamente como `HWiNFO64.dll`, possui assinatura da REALiX e SHA-256 `2650ed2b65adcf5f2e62d383d2242a7563b968bc3f273cd30e23989e8dbeaa54`.

O aplicativo chama `LoadLibraryA`/`GetProcAddress` e possui mensagens `[RunHwinfo] DLL Exist`, `CANNOT LOAD DLL`, `INIT FAILED` e `INIT OK`, alem das categorias CPU/GPU/RAM. A evidencia indica que temperaturas e demais sensores sao obtidos dinamicamente pelo HWiNFO renomeado. A string `wmic cpu get Name` e usada para descobrir o nome da CPU, nao demonstra leitura de temperatura via WMI.

## Firmware, rede e limitacoes

Nao foram encontrados `.bin`, `.hex`, `.img`, `.fw`, `.sys`, MSI, CAB, banco local ou firmware separado. O `config.dat` suspeito foi identificado como HWiNFO, nao como firmware. Isto nao exclui completamente um blob incorporado nos recursos PE, mas nenhuma rotina estatica de firmware update foi comprovada.

`Qt6Network.dll` esta no pacote, porem a inclusao de uma DLL Qt nao prova uso. As URLs encontradas no executavel principal pertencem aos certificados Authenticode. As strings `update` e `run.bat` sao insuficientes para afirmar atualizacao em rede. Tentativas reais de rede continuam pendentes da primeira execucao com `--net=none` e observacao externa.

## Estado da execucao isolada

O prefixo fixo e `wine/prefix/`, ignorado pelo Git. Os scripts recusam root e `~/.wine`, removem rede, usam `/dev` privado, ocultam os caminhos HID/CDC/USB identificados exclusivamente pelo ancestral `1a86:484a`, ocultam sysfs USB/udev e tornam o PE executado somente leitura. A sonda roda dentro do mesmo Firejail que executaria Wine; hidraw de terceiros nao sao falha.

O executor automatizado desta sessao aplica Firejail aninhado de modo inconsistente. As sondas revisadas distinguiram os nos Aqua dos demais hidraw e impediram o comando sempre que `/dev` ou sysfs permaneceu exposto. Nenhum `wineboot` foi iniciado. Consequentemente, instalacao, diff do prefixo, comportamento sem dispositivo, DLLs carregadas, tentativas de COM/rede e primeira execucao permanecem pendentes de uma execucao dos scripts em terminal grafico normal.

## Artefatos de evidencia

- `wine/logs/static-analysis.log`: comandos e resultados da identificacao inicial;
- `wine/extracted/inventory.csv` e `.md`: 1.375 arquivos, hashes, tipos e metadados;
- `wine/extracted/Lineng-Tech.imports.txt`: imports do aplicativo;
- `wine/extracted/Lineng-Tech.disassembly.txt`: desassemblagem usada para os VAs citados;
- `wine/extracted/Lineng-Tech.strings-ascii.txt` e `strings-utf16le.txt`;
- `scripts/inspect-pe.py`: gerador passivo do inventario.

O proximo passo seguro e concluir a instalacao e uma execucao curta sem USB e sem rede. Depois, no Windows real, capturar a porta COM correspondente a `1a86:484a` com USBPcap/Wireshark, correlacionando os frames reais com a mensagem candidata. Nenhum pacote deve ser reproduzido no Linux antes dessa confirmacao.
