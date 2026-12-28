# Referência de comandos e código das placas

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/reference/index.md)

Os caminhos dos comandos partem de `ulmk/`. Os links apontam para arquivos
de `ulmk_boards`. Cada linha seleciona um alvo físico, não um simulador.

## Entradas e saídas do build

| `BOARD` | `ELF` | Ambiente de compilação |
|---|---|---|
| `../ulmk_boards/tc275_lite` | `../build/ulipe-tricore-tc275_lite/ulmk` | [TriCore, contêiner](../../../tc275_lite/board.cmake) |
| `../ulmk_boards/witte_linum` | `../build/ulipe-arm-witte_linum/ulmk` | [Arm, contêiner](../../../witte_linum/board.cmake) |
| `../ulmk_boards/esp32p4_ev_function` | `../build/ulipe-riscv-esp32p4_ev_function/ulmk` | [RISC-V, host com ESP-IDF](../../../esp32p4_ev_function/board.cmake) |

| Opção de `python3 tools/dev.py build` | Efeito |
|---|---|
| `--board "$BOARD"` | Escolhe o diretório passado ao CMake como `ULMK_CHIP_DIR` |
| `--clean` | Recria o diretório de build da placa, substituindo também o ELF anterior |
| `--no-components` | Ignora `.ulmk/components.conf` |
| `--component NAME` | Inclui um componente e suas dependências; selecione um único `ROOT_THREAD` |
| `--enable-smp` | Habilita vários núcleos com o mesmo kernel no TC275 ou P4; difere das imagens independentes do TC275 |

## Gravação e captura

`"$BOARD/scripts/flash.sh" "$ELF"` grava e inicia o alvo.
Para verificações com hardware na bancada (HIL), use **no lugar dele** o
script de captura com `"$ELF" 'padrão' segundos`. Por padrão, ele já grava o alvo.

| Kit | Captura | Configuração do host |
|---|---|---|
| [TC275](../../../tc275_lite/README.pt-BR.md) | [Prazo de leitura da serial](../../../tc275_lite/scripts/hil-serial-capture.sh) | `ULMK_HIL_SERIAL`, `ULMK_HIL_SERIAL_BAUD=115200`, TAS e OpenOCD com patches |
| [Linum](../../../witte_linum/README.pt-BR.md) | [Leitura do RTT após a espera](../../../witte_linum/scripts/hil-rtt-capture.sh) | J-Link, `ULMK_NM`, `ULMK_OBJCOPY`; ST-Link só para gravação ou depuração avulsa |
| [P4](../../../esp32p4_ev_function/README.pt-BR.md) | [Prazo de leitura da serial](../../../esp32p4_ev_function/scripts/hil-serial-capture.sh) | `ULMK_HIL_SERIAL`, `ULMK_HIL_CONSOLE`, `ULMK_HIL_BAUD=115200`, `ULMK_HIL_FLASH_BAUD=460800` |

Faça uma captura por vez. Cada script `hil-silicon-*.sh` precisa do ELF
da aplicação `silicon_*` correspondente. Por exemplo, depois de definir as
[variáveis da placa](../getting-started/index.md):

```bash
python3 tools/dev.py build --board "$BOARD" --clean --no-components \
    --component silicon_e2e &&
    "$BOARD/scripts/hil-silicon-e2e.sh" "$ELF"
```

Resultado esperado: `SILICON_E2E: PASS`. Recompile mesmo que o próximo
script use o mesmo nome de arquivo. O [executor da regressão do TC275](../../../tc275_lite/scripts/hil-silicon-regression.sh)
cuida das próprias compilações.

## Onde encontrar cada serviço

| Kit | Console | Registro | Exemplos de hardware |
|---|---|---|---|
| TC275 | [ASCLIN0](../../../tc275_lite/board_console.c) | [CAN, PWM, ADC e GPIO](../../../tc275_lite/board_devices.c) | [Componentes](../../../tc275_lite/components/README.pt-BR.md) |
| Linum | [RTT no canal 0](../../../witte_linum/board_console.c) | [Tela e entrada](../../../witte_linum/board_devices.c) | [Drivers e pinagem](../../../witte_linum/drivers/README.pt-BR.md) |
| P4 | [Serviço da UART0](../../../esp32p4_ev_function/board_services.c) | [Tela e entrada](../../../esp32p4_ev_function/board_devices.c) | [Drivers e barramentos](../../../esp32p4_ev_function/drivers/README.pt-BR.md) |

`/dev/disp0` e `/dev/input0` são nomes do gerenciador de dispositivos no
firmware, não arquivos do host. `display_hello`, `display_touch`,
`lvgl_benchmark` e as aplicações `silicon_*` vêm de `ulmk_apps`. O benchmark
do LVGL usa o submódulo `deps/lvgl` desse repositório.

A seguir: [Escolha o kit](../../../README.pt-BR.md) ou [repita o experimento de loopback](../user-guide/index.md).

## Termos e manutenção

No repositório vizinho `ulmk`, consulte `ulmk/docs/pt-BR/glossary/index.md`
para os termos comuns e `ulmk/docs/pt-BR/editorial/index.md` para revisar
as duas versões com `tools/docs.py`.
