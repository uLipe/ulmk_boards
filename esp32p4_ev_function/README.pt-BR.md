# ESP32-P4 Function EV Board: do console à tela

[![Read this documentation in English](../docs/assets/icons/en.svg)](README.md)

Comece pela ponte serial. Mesmo sem o painel conectado, dá para acompanhar
a aplicação alternando o sinal da luz de fundo a cada 100 ms. Depois,
confira a memória externa antes de usá-la para alimentar a tela.

## Prepare o host e identifique os conectores

Mantenha `ulmk`, `ulmk_boards` e `ulmk_apps` lado a lado. Execute os
comandos em Bash a partir de **`ulmk/`**, no host. Instale CMake, Ninja e
um ambiente ESP-IDF para ESP32-P4 com `riscv32-esp-elf` (de preferência
GCC 14 ou mais recente), esptool e pySerial. Ajuste o caminho e a porta:

```bash
export IDF_PATH="$HOME/esp/esp-idf"
export ESP_IDF_PATH="$IDF_PATH"
source "$IDF_PATH/export.sh"
BOARD=../ulmk_boards/esp32p4_ev_function
ELF=../build/ulipe-riscv-esp32p4_ev_function/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
export ULMK_HIL_CONSOLE="$ULMK_HIL_SERIAL"
```

| Conexão | Uso |
|---|---|
| Ponte UART, muitas vezes `/dev/ttyUSB1` | Gravação a 460800 baud; leitura da UART0 a 115200 |
| USB Serial/JTAG, `303a:1001` | Depurador integrado, às vezes também `/dev/ttyACM*` |
| USB 2.0 “USB Device” / USB Full-speed | OTG de alta velocidade / OTG full-speed e alimentação, sem JTAG |
| J1 GPIO26 / GPIO27 | Jumpers personalizados da luz de fundo e do reset do LCD. A ligação original da luz de fundo usa GPIO23. |

[board.cmake](board.cmake) seleciona o build nativo (`UL_BOARD_HOST_BUILD=1`),
`rv32imafc` / `ilp32f`, pilha de 16 KiB para a raiz, cabeçalhos SOC/HAL do
ESP-IDF, inclusive `register/hw_ver3`, e gera as inclusões da ROM para o
linker. Usa [símbolos de periféricos](periph_syms.ld) e definições `PROVIDE`
da ROM, sem `libidf` nem FreeRTOS. Se faltar um cabeçalho de registradores,
confira primeiro a árvore do IDF.

## Compile e grave uma imagem

```bash
build_p4() {
    local component=$1
    shift
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$component" "$@"
}
build_p4 board_blinky
```

Pare se a compilação falhar. [flash.sh](scripts/flash.sh) usa `elf2image`
com segmentos, DIO, 80 MHz e flash de 16 MB. **Substitui o bootloader em
`0x2000`, a tabela de partições em `0x8000` e a aplicação em `0x10000`.**
Confira o alvo e guarde antes o firmware que quiser preservar. A
[partição de fábrica](scripts/partitions.csv) tem 3 MiB; alterar o CSV
não regenera as [imagens pré-compiladas](scripts/prebuilt/).

```bash
"$BOARD/scripts/flash.sh" "$ELF" && "$BOARD/scripts/monitor.sh"
```

Procure `blinky LED on` e `blinky LED off`. O [monitor](scripts/monitor.sh)
usa `ULMK_HIL_SERIAL`. Se a gravação e o console usarem portas diferentes,
defina `ULMK_HIL_CONSOLE` para a captura automática e acompanhe essa porta com
`python3 -m serial.tools.miniterm "$ULMK_HIL_CONSOLE" 115200`.

## Repita uma verificação na bancada

Feche o monitor. O [script de captura](scripts/hil-serial-capture.sh)
grava primeiro, limpa o buffer de entrada e aguarda até o limite em
segundos por uma expressão regular do Python. Recompile ao trocar de demo:

```bash
build_p4 board_spi_loopback && "$CAP" "$ELF" 'SPI: PASS both instances' 15
build_p4 board_can_loopback && "$CAP" "$ELF" 'rx id=0x100 len=8 PASS' 15
```

| Outros [componentes](components/) para `build_p4` | O que procurar |
|---|---|
| `hello_world` (kernel) | `hello from userspace` |
| `board_blinky` / `board_pwm_backlight` | `blinky LED off` / `pwm duty=` |
| `board_adc_scan` | De `ch0=` a `ch3=` |
| `board_dma_memcpy` / `board_gdma_axi_memcpy` | `DMA: PASS` / `GDMA_AXI: PASS` |
| `board_pmp_neg` | `PMP_NEG: PASS` para os casos exercitados, sem garantia geral de isolamento |

## Coloque a tela em funcionamento

Os [serviços da placa](board_services.c) tentam inicializar a PSRAM até
no `board_blinky`. Procure `psram tune ok` e `psram axi ok` após o reset.
Com o painel conectado, o [registro de dispositivos](board_devices.c)
expõe `/dev/disp0` e `/dev/input0`. Confira a tela azul e `dsi fb stream`;
na segunda execução, toque no painel. O LVGL 9.5 usa o submódulo de
**aplicações** e dois framebuffers em modo DIRECT.

```bash
build_p4 display_hello && "$CAP" "$ELF" 'display_hello: PASS' 20
build_p4 display_touch && "$CAP" "$ELF" 'press' 20
git -C ../ulmk_apps submodule update --init deps/lvgl
build_p4 lvgl_benchmark && "$CAP" "$ELF" 'lvgl bench DONE scenes=' 220
```

## Habilite o segundo núcleo

Por padrão, só um núcleo roda. A [partida da CPU](board_smp.c) libera a
CPU1 e define seu endereço de boot via `ets_set_appcpu_boot_addr`. As
interrupções por software usam HP_SYSTEM e a matriz de interrupções,
sem CLINT. Recompile para cada modo:

```bash
build_p4 silicon_smp_smoke --enable-smp &&
    "$BOARD/scripts/hil-silicon-smp-smoke.sh" "$ELF"
build_p4 silicon_e2e --enable-smp &&
    "$BOARD/scripts/hil-silicon-e2e.sh" "$ELF"
build_p4 smp_affinity_console --enable-smp &&
    "$CAP" "$ELF" '(?s)beat on CPU0.*beat on CPU1' 15
```

Espere `SILICON_SMP_SMOKE: PASS`, `SILICON_E2E: PASS` e
[mensagens periódicas dos dois núcleos](components/smp_affinity_console/src/root_thread.c).
Com a mesma opção, `smp_spi_can` verifica SPI2 e o ID `0x100`
antes de iniciar SPI na CPU0 e CAN na CPU1. `smp_display_touch` registra
a tela na CPU0 e inicia a leitura da entrada na CPU1. Os outros
[scripts de silício](scripts/) cobrem `silicon_unit` e `silicon_device_manager`;
passe a cada um o ELF correspondente.

## Depure e recupere a placa

Se o esptool não sincronizar, libere a serial, confira a ponte e tente
`ULMK_HIL_FLASH_BAUD=115200`. Se o reset automático falhar, segure BOOT,
pressione e solte RESET, solte BOOT e tente gravar de novo. Volte ao
`board_blinky` antes de depurar o painel. Se perdeu uma mensagem única,
reinicie a placa com o monitor já aberto.

Para depurar, use **USB Serial/JTAG**. [openocd-p4.sh](scripts/openocd-p4.sh)
procura o OpenOCD da Espressif e a configuração do depurador integrado do P4;
se necessário, defina `OPENOCD` com o caminho do executável.

```bash
lsusb -d 303a:1001
"$BOARD/scripts/openocd-p4.sh"
```

Em outro terminal com o ESP-IDF ativo, em `ulmk/`:

```bash
riscv32-esp-elf-gdb ../build/ulipe-riscv-esp32p4_ev_function/ulmk \
    -ex 'target remote :3333'
```

A seguir: [Drivers, memória e rotas de interrupção](drivers/README.pt-BR.md) ·
[Todas as placas](../README.pt-BR.md).
