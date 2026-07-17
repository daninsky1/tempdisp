# Isolamento Wine do Aqua 120X

Estado: infraestrutura revisada em 2026-07-17. Nenhum `wineboot`, instalador ou aplicativo foi executado durante esta revisao.

## Modelo de identificacao

A descoberta do host e inteiramente baseada em sysfs e resolucao de symlinks; nenhum device node e aberto.

1. Percorre somente entradas USB que possuem `idVendor=1a86` e `idProduct=484a`.
2. Resolve o ancestral USB fisico em `/sys/devices`.
3. Para HID, aceita somente `bInterfaceNumber=02` e correlaciona `/sys/class/hidraw/*/device` cujo caminho canonico esta sob essa interface.
4. Para CDC, aceita interfaces de classe `02` ou `0a` sob o mesmo ancestral e correlaciona `/sys/class/tty/ttyACM*/device`.
5. Le `busnum`/`devnum` para calcular o no `/dev/bus/usb/BBB/DDD` atual.
6. Resolve symlinks em `/dev` e preserva somente os que apontam para os nos Aqua identificados. `/dev/aqua-120x` e sempre tratado como alvo, mesmo ausente.

Na unidade conectada durante o teste, a descoberta encontrou:

```text
USB ancestral: 1-7, /sys/devices/.../usb1/1-7
CDC control:   interface 00, classe 02
CDC data:      interface 01, classe 0a
HID vendor:    interface 02, /dev/hidraw5
CDC tty:       /dev/ttyACM0
USB node:      /dev/bus/usb/001/004 (dinamico; pode mudar)
```

A interface HID 03, atualmente `/dev/hidraw6`, e os hidraw de outros dispositivos sao excluidos da lista Aqua. Eles podem aparecer no log do sandbox sem causar falha.

## Barreira unica antes do comando

`run-in-aqua-sandbox.sh` executa descoberta, cria o Firejail e chama `probe-aqua-sandbox.sh` dentro dele. O comando solicitado e executado com `exec` somente se a propria sonda desse mesmo sandbox passar. Isto evita validar um sandbox e executar Wine em outro.

Bloqueios aplicados:

- `--private-dev` e `--net=none`;
- no HID interface 02, ttyACM, no USB e todos os symlinks Aqua descobertos;
- todo `/dev/bus/usb`;
- ancestral USB fisico do Aqua em `/sys/devices`;
- `/sys/bus/usb` e `/run/udev`;
- capabilities removidas e `no-new-privileges`;
- PE executado montado somente para leitura quando aplicavel.

A sonda interna registra resultados individuais e exige:

- apenas loopback, ou nenhuma interface de rede;
- cada no Aqua ausente ou sem acesso de leitura/escrita, verificado com `access(2)` via testes shell, sem `open(2)`;
- `/dev/aqua-120x` ausente;
- todo `/dev/bus/usb` ausente;
- nenhum descritor herdado apontando para um no Aqua;
- identidade `1a86:484a` ausente/inacessivel tanto nos caminhos conhecidos quanto em uma busca independente por `idVendor` em `/sys`.

Qualquer falha produz `ISOLATION result=FAIL ... command_not_executed=yes` e impede `wineboot`, instalador, aplicativo ou Wine Registry.

## Logs

Cada log inclui:

- `HOST`: dispositivo, ancestral, interfaces, nos e symlinks encontrados;
- `BLOCK`: caminhos entregues ao Firejail;
- `SANDBOX`: hidraw/tty visiveis e interfaces de rede;
- `CHECK`: resultado individual com `PASS` ou `FAIL`;
- `ISOLATION`: decisao final e status do comando.

`check-isolation.sh` cria um arquivo timestampado em `wine/logs/isolation-check-*.log`. Os outros fluxos usam `isolation-wineboot.log`, `isolation-install.log`, `isolation-run.log` e `isolation-registry.log`.

## Testes realizados

- `bash -n` em todos os scripts;
- fixture isolada cobrindo VID/PID, ancestral, HID 02, rejeicao do HID 03, rejeicao de outro VID/PID, CDC ACM, bus/dev e symlinks;
- portao negativo: um alvo deliberadamente acessivel impediu a criacao de um arquivo marcador;
- sondas Firejail sem Wine.

O Firejail aninhado do executor variou entre ocultar apenas `/dev` e ocultar apenas parte de sysfs. Em todos os casos incompletos a barreira terminou fechada antes do comando. Uma sonda chegou a passar quando os nos Aqua estavam ausentes/inacessiveis e a identidade estava oculta, mas a validacao operacional deve ser repetida diretamente em um terminal grafico normal.

## Execucao manual

Nao use `sudo`:

```sh
cd /path/to/aqua-driver
./wine/scripts/check-isolation.sh
```

Revise o log indicado. Prossiga somente se todas as linhas `CHECK` forem `PASS` e houver:

```text
ISOLATION result=PASS command_not_executed=yes
```

Depois, e somente depois da revisao:

```sh
./wine/scripts/init-prefix-isolated.sh
./wine/scripts/snapshot-prefix.sh "$PWD/wine/snapshots/before-install.txt"
./wine/scripts/install-isolated.sh
```

Esta revisao nao executou automaticamente nenhum desses tres comandos.

## Diagnostico apos a primeira tentativa

A primeira tentativa interativa de 2026-07-17 nao instalou o aplicativo. O isolamento passou, mas o Wine informou `could not load kernel32.dll`; o script antigo registrou incorretamente status zero e `Lineng Tech.exe` ficou ausente. O prefixo continha `kernel32.dll`, mas o `wineboot` anterior havia deixado o wineserver entre duas instancias Firejail.

A infraestrutura foi corrigida para:

- executar o comando sem pipelines `tee` persistentes;
- localizar o wineserver Ubuntu em `/usr/lib/*/wine/wineserver`;
- encerrar e aguardar o wineserver do prefixo antes de sair do sandbox;
- propagar o status interno por uma sentinela, pois Firejail pode retornar zero independentemente do filho;
- verificar a presenca real de `Lineng Tech.exe` antes de declarar a instalacao concluida;
- aceitar tentativas nomeadas, preservando os logs anteriores.

Testes isolados com `wine64 cmd /c exit 0` e `wine cmd /c exit 0` passaram. Um comando propositalmente encerrado com status 37 foi propagado como 37. Nenhum desses testes executou o instalador ou o aplicativo oficial.

Para uma nova tentativa manual, gere um snapshot atualizado e use um nome de tentativa:

```sh
./wine/scripts/snapshot-prefix.sh "$PWD/wine/snapshots/before-install-retry1.txt"
./wine/scripts/install-isolated.sh --attempt retry1
```

Se a instalacao concluir e o log terminar com `install_validation=PASS`, execute:

```sh
./wine/scripts/post-install-audit.sh --attempt retry1
```
