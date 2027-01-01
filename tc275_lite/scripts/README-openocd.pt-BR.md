# Ferramentas do TC275 Lite no host: TAS, gravação e GDB

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README-openocd.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto](../README.pt-BR.md) · [Tutorial de primeiro boot](../../docs/pt-BR/getting-started/index.md) · [HIL](README.pt-BR.md)

Use Linux x86-64 no host conectado por USB. O contêiner de desenvolvimento
compila o firmware; o host executa o servidor Tool Access Socket (TAS) da
Infineon e um cliente OpenOCD com patches. O OpenOCD da distribuição não
fornece esse conjunto.

## Instalar uma vez

1. Baixe o [TAS da Infineon](https://www.infineon.com/design-resources/platforms/aurix-software-tools/aurix-tools/tas)
   pelo navegador ([pacote 8.3.0](https://softwaretools-hosting.infineon.com/packages/com.ifx.tb.tool.infineontoolaccesssockettas/versions/8.3.0/artifacts/DAS_8.3.0_linux_x64.deb/download)).
   Aqui `DAS_*` é o nome do pacote Linux, não a interface gráfica do Windows.
   Sem arquivo local, o instalador tenta `DAS_*` e `TAS_*` automaticamente;
   a API pode exigir login.
2. Confira `install-host-tools.sh`. No Debian/Ubuntu
   ele usa `sudo` para apt e regras USB, inclui o usuário em `plugdev` e
   concede modo `0666` aos dispositivos USB dos fabricantes `058b` e `0403`.
   Em máquinas compartilhadas, use `--skip-udev` e configure acesso mais restrito.
3. Em `ulmk_boards/tc275_lite/scripts`, execute:

```bash
./install-host-tools.sh --skip-ftdi \
  --tas-archive ~/Downloads/DAS_8.3.0_linux_x64.deb
```

O `.deb` inclui `libftd2xx` 1.4.27, compatível com Ubuntu 22.04.
`--skip-ftdi` pula o download separado. Para pacotes antigos sem a
biblioteca, omita a opção e use `--ftdi-archive` com um `.tgz` local do
[D2XX](https://ftdichip.com/drivers/d2xx-drivers/). As versões 1.4.34/1.4.35
podem exigir glibc 2.38+. A cópia incluída no TAS tem preferência.

Confira o resumo final em `~/.local/aurix`: `lib/libftd2xx.so`, `tas/`
com `tas_server`, `bin/openocd`, `bin/tricore-elf-gcc` e
`bin/tricore-elf-gdb` (pacote de ferramentas 13.4.1), além de `env.sh`.
Use `--prefix /opt/aurix` para outro destino com permissão de escrita.
Carregue o `env.sh` correspondente em cada terminal para definir
`ULMK_AURIX_PREFIX`, `PATH`, `LD_LIBRARY_PATH` e `ULMK_TAS_SERVER`.
`aurix-env.sh` também verifica a pasta pessoal do usuário
original via `SUDO_USER`.

## Iniciar uma sessão dedicada

Após a mudança de grupo, entre novamente na sessão ou use `newgrp plugdev`.
Reconecte o kit por USB e inicie o TAS sem sudo no mesmo diretório:

```bash
source ~/.local/aurix/env.sh
./start-tas.sh
```

Deixe esse terminal aberto. `start-tas.sh` aguarda até 15 s
pela porta TCP 24817 e só encerra o filho que criou. Se a porta já estiver
em uso, o script não inicia outro servidor; confirme que o serviço atende
ao kit. Gravação, debug e HIL usam `flock` não bloqueante no diretório da
placa deste checkout. Recusam um OpenOCD ativo sem encerrá-lo. O lock não
abrange checkouts diferentes. Feche os demais clientes antes.

**TAS externo:** no DAS 8.3.0, outro FT232 (`0403:6001`) pode impedir que
o TAS encontre o kit (`058b:0043`). No lugar de `start-tas.sh`, passe ao
Docker apenas o nó USB do kit **e** mascare a entrada do FT232 em sysfs.
Com exatamente um dispositivo de cada tipo, redescubra os nós a cada reconexão:

```bash
(
  set -euo pipefail
  usb_node() {
    lsusb -d "$1" | awk 'NR==1 {sub(/:$/, "", $4); p="/dev/bus/usb/" $2 "/" $4}
                         END {if (NR != 1) exit 1; print p}'
  }
  kit=$(usb_node 058b:0043)
  ft=$(usb_node 0403:6001)
  mask=$(udevadm info -q path -n "$ft")
  docker run --rm -d --name ulmk-tc275-tas-isolated --user "$(id -u):$(id -g)" \
    --device="$kit:$kit:rw" --mount "type=tmpfs,dst=/sys$mask" \
    -v "$HOME/.local/aurix/tas/opt/Tools/DAS/8.3.0:/das:ro" \
    -v "$HOME/.local/aurix/lib:/aurix/lib:ro" -e LD_LIBRARY_PATH=/aurix/lib \
    -p 127.0.0.1:24817:24817 ubuntu:24.04 /das/bin/tas_server
)
```

Mantenha a UART no host (`ULMK_HIL_SERIAL`, de preferência a interface 01
do kit em `/dev/serial/by-id/`). Não é preciso enxergar o PID do TAS no host.
Se o Docker usar NAT sem porta visível em `/proc/net/tcp*`, confirme o serviço
antes e use `ULMK_HIL_REQUIRE_TAS=0` para dispensar só a verificação da porta.
Ao terminar, quem lançou o contêiner deve executar
`docker stop --timeout 5 ulmk-tc275-tas-isolated`.

Volte ao [primeiro projeto](../README.pt-BR.md) para compilar e gravar.
Se já tiver a imagem, em outro terminal em `tc275_lite/scripts`:

```bash
ELF="$(realpath ../../../build/ulipe-tricore-tc275_lite/ulmk)"
./flash.sh "$ELF"
```

Isso sobrescreve a aplicação na PFlash. `flash.sh` usa
`elf-flash-hex.py` para reunir apenas segmentos `PT_LOAD`
de flash em Intel HEX linear a partir de `0x80000000`. Endereços de RAM
do ELF bruto podem desviar o apagamento. Apagar e programar exige **sessões
OpenOCD separadas**; uma terceira executa `reset run` para restaurar o boot
autônomo. Aguarde `flash + start — done` antes de abrir a VCOM (115200 8N1).

`ULMK_FLASH_VERBOSE=1` exibe caminhos e tempos. `ULMK_FLASH_TIMEOUT`
reserva 90 s por padrão para programar; apagar e liberar têm 20 s cada.
`ULMK_FLASH_VERIFY=1` pede leitura de volta, que pode falhar no TAS. Com o
padrão `0`, gravar com sucesso não significa verificar byte a byte.

## Depurar a imagem correspondente

Após a gravação, inicie `debug.sh` no segundo terminal. Em um
terceiro terminal, também em `tc275_lite/scripts`, execute:

```bash
source ~/.local/aurix/env.sh
tricore-elf-gdb -ex 'target remote :3333' \
  ../../../build/ulipe-tricore-tc275_lite/ulmk
```

O alvo padrão é a CPU0. Veja a [seleção de alvos](../openocd/README.pt-BR.md)
para vários núcleos ou para preservar a causa de reset. Desconecte o GDB
e encerre `debug.sh` antes de gravar de novo. Na saída ele tenta liberar
a CPU sem reset; isso não equivale a verificar o boot autônomo com `reset run`.

## Reparar uma instalação

Em `tc275_lite/scripts`, repita a etapa do OpenOCD após atualizar o BSP:

```bash
./install-host-tools.sh --skip-apt --skip-ftdi --skip-tas \
  --skip-toolchain --skip-udev
```

O instalador pode reutilizar a compilação se encontrar os marcadores dos
patches. Para patches alterados, veja [recompilação manual e verificações](../openocd/patches/README.pt-BR.md).
Para repetir só a instalação do TAS, passe `--tas-archive` com `--skip-openocd`,
`--skip-toolchain`, `--skip-ftdi`, `--skip-apt` e `--skip-udev`.
`--quiet` oculta os comandos; `--jobs N` limita a compilação paralela.

| Sintoma | O que conferir |
|---|---|
| `openocd not found` ou configuração de interface ausente | Carregue o `env.sh` correto. Procure `share/openocd/scripts/interface/tas_client.cfg` no prefixo com patches. |
| `No matching target for OCDS` | Confira se há um só kit, a porta do TAS e o patch `0003`. |
| `Failed to start session` | Feche clientes OpenOCD ou `tas_basic_client_rw` antigos antes de repetir. |
| `Failed to execute flash erase sequence` ou `run after write 0xaf005554 failed` | Confira o patch `0001` e a separação entre as sessões de apagar e gravar. |
| `Failed to enque read` durante a verificação | Problema conhecido na leitura pelo TAS. Diferencie de uma falha de escrita. |
| `reg_num=36`, `Cannot insert breakpoint` ou `s` / `stepi` travado | Confira o patch `0002`, os breakpoints de hardware e `hil-step-test.sh`. |
| GDB do host exige `GLIBC_2.38` | Use o GDB do contêiner com a rede do host ou um host compatível. |
| USB negado ou TAS encerra | Confira cabo, biblioteca FTDI, regras udev e grupos ativos. O acesso à UART é separado. |
| Falha no configure | Verifique `autoconf automake libtool texinfo libusb-1.0-0-dev libhidapi-dev` e a etapa apt do instalador. |

## Referência

- [`install-host-tools.sh`](install-host-tools.sh)
- [`aurix-env.sh`](aurix-env.sh)
- [`start-tas.sh`](start-tas.sh)
- [`flash.sh`](flash.sh)
- [`elf-flash-hex.py`](elf-flash-hex.py)
- [`debug.sh`](debug.sh)
- [`hil-step-test.sh`](hil-step-test.sh)
