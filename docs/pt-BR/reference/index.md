# Referência de comandos e código das placas

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/reference/index.md)

Os caminhos dos comandos partem de `ulmk/`. Os links apontam para arquivos
de `ulmk_boards`. Cada linha seleciona um alvo físico, não um simulador.

## Entradas e saídas do build

| `BOARD` | `ELF` | Ambiente de compilação |
|---|---|---|
| `../ulmk_boards/tc275_lite` | `../build/ulipe-tricore-tc275_lite/ulmk` | [TriCore, contêiner](../../../tc275_lite/board.cmake) |
| `../ulmk_boards/witte_linum` | `../build/ulipe-arm-witte_linum/ulmk` | [Arm, contêiner](../../../witte_linum/board.cmake) |

| Opção de `python3 tools/dev.py build` | Efeito |
|---|---|
| `--board "$BOARD"` | Escolhe o diretório passado ao CMake como `ULMK_CHIP_DIR` |
| `--clean` | Recria o diretório de build da placa, substituindo também o ELF anterior |
| `--no-components` | Ignora `.ulmk/components.conf` |
| `--component NAME` | Inclui um componente e suas dependências; selecione um único `ROOT_THREAD` |
| `--enable-smp` | Habilita vários núcleos com o mesmo kernel no TC275; difere das imagens independentes do TC275 |

## Gravação e captura

`"$BOARD/scripts/flash.sh" "$ELF"` grava e inicia o alvo.
Para verificações com hardware na bancada (HIL), use **no lugar dele** o
script de captura com `"$ELF" 'padrão' segundos`. Por padrão, ele já grava o alvo.

| Kit | Captura | Configuração do host |
|---|---|---|
| [TC275](../../../tc275_lite/README.pt-BR.md) | [Prazo de leitura da serial](../../../tc275_lite/scripts/hil-serial-capture.sh) | `ULMK_HIL_SERIAL`, `ULMK_HIL_SERIAL_BAUD=115200`, TAS e OpenOCD com patches |
| [Linum](../../../witte_linum/README.pt-BR.md) | [Leitura do RTT após a espera](../../../witte_linum/scripts/hil-rtt-capture.sh) | J-Link, `ULMK_NM`, `ULMK_OBJCOPY`; ST-Link só para gravação ou depuração avulsa |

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

| Kit | Console | Partida | API nativa e exemplos |
|---|---|---|---|
| TC275 | [ASCLIN0](../../../tc275_lite/board_console.c) | [Serviços](../../../tc275_lite/board_services.c) | [Drivers](../../../tc275_lite/drivers/README.pt-BR.md) · [Demos](../../../tc275_lite/components/README.pt-BR.md) |
| Linum | [RTT no canal 0](../../../witte_linum/board_console.c) | [Serviços](../../../witte_linum/board_services.c) | [Drivers e pinagem](../../../witte_linum/drivers/README.pt-BR.md) |

## Entradas do BSP e contratos dos controladores

| Alvo | Clocks, IRQs e boot | Memória e recursos | Timer |
|---|---|---|---|
| TC275 | [Definições](../../../tc275_lite/board_config.h), [partida](../../../tc275_lite/board_init.c), [printk silencioso](../../../tc275_lite/board_printk_stub.c) | [DTS](../../../tc275_lite/dts/board.dts), [entrada do linker](../../../tc275_lite/memory.ld), [cabeçalho de boot](../../../tc275_lite/bmhd.ld.in) | [STM0](../../../tc275_lite/board_timer.c) |
| Linum | [Definições](../../../witte_linum/board_config.h), [partida e sondagens](../../../witte_linum/board_init.c), [printk via RTT](../../../witte_linum/board_printk.c) | [Árvore base](../../../witte_linum/dts/zephyr.dts), [DTS](../../../witte_linum/dts/board.dts), [entrada do linker](../../../witte_linum/memory.ld) | [SysTick e TIM2](../../../witte_linum/board_timer.c) |

- [TC275](../../../tc275_lite/deps/README.pt-BR.md): prefira funções iLLD compatíveis,
  depois auxiliares Std ou inline e então definições IFX. Confira dependências de
  `mfcr` e EndInit antes de chamar uma rotina em espaço de usuário.
- [Linum](../../../witte_linum/deps/README.pt-BR.md): prefira Cube LL. Descarte
  operações HAL que assumam o SysTick, bloqueiem internamente ou exijam callbacks
  ausentes. Para acessos manuais registre operação, contexto, API descartada,
  motivo, alternativa e teste. Não use globais inicializadas antes do runtime.

### Como verificar cada port

Os links abaixo localizam as operações de hardware. Clientes, codecs e
servidores PURE ficam em `ulmk_userspace_drivers/classes/`. O BSP seleciona
[bindings e serviços internos](../../../common/drivers.cmake).

| Classe ou serviço | TC275 Lite | Witte Linum | Verificação |
|---|---|---|---|
| ADC | [adc](../../../tc275_lite/drivers/adc/src/hardware.c) | [adc](../../../witte_linum/drivers/adc/src/hardware.c) | `board_adc_pot`, `board_adc_scan`, `bindings-linum` |
| CAN | [can](../../../tc275_lite/drivers/can/src/hardware.c) | [can](../../../witte_linum/drivers/can/src/hardware.c) | `tc275_transfers`, `linum_native` |
| GPIO | [gpio](../../../tc275_lite/drivers/gpio/src/hardware.c) | [gpio](../../../witte_linum/drivers/gpio/src/hardware.c) | `bindings-tc`, `bindings-linum` |
| I²C | [i2c](../../../tc275_lite/drivers/i2c/src/hardware.c) | [i2c](../../../witte_linum/drivers/i2c/src/hardware.c) | `ipc_codecs`, `portable` |
| INPUT | [button](../../../tc275_lite/drivers/button/src/hardware.c) | [touch](../../../witte_linum/drivers/touch/src/hardware.c) | `gpio_led_notify`, `board_touch_xy` |
| PWM | [pwm](../../../tc275_lite/drivers/pwm/src/hardware.c) | [pwm](../../../witte_linum/drivers/pwm/src/hardware.c) | `board_pwm_led`, `board_pwm_buzzer` |
| SCREEN | — | [display](../../../witte_linum/drivers/display/src/hardware.c) | `display_hello`, `display_touch`, `lvgl_benchmark` |
| SPI | — | — | `tests/conformance/spi` (2 CS) |
| CUSTOM | — | [qspi](../../../witte_linum/drivers/qspi/src/hardware.c) | `board_qspi_jedec`, `linum_transfers` |
| Pinmux | [pinmux](../../../tc275_lite/drivers/pinmux/src/hardware.c) | [pinmux](../../../witte_linum/drivers/pinmux/src/hardware.c) | `driver_unit`, `linum_native` |
| DMA | — | [dma](../../../witte_linum/drivers/dma/src/hardware.c) | `linum_transfers` |
| GPSR | [gpsr](../../../tc275_lite/drivers/gpsr/src/_hardware.h) | — | `drivers/gpsr/tests`, AMP |

O traço indica que não há driver físico desse tipo. O build completo de drivers
compila as nove classes nos dois alvos. SPI usa um controlador simulado com dois
dispositivos; a flash QUADSPI não é um barramento SPI genérico. Pinmux, DMA e
GPSR usam `services/`, sem caminhos públicos. Em `ulmk_boards/` no host execute
`bash tests/run-docker.sh` para as suítes do BSP no contêiner. Com `ulmk_apps`
e as dependências dos fabricantes disponíveis, em `ulmk_userspace_drivers/` no
contêiner execute `make -C tests/profiles gen_config run examples` para verificar
as imagens e os consumidores do SDK. Isso não substitui HIL.

### ADC e DMA

O [perfil da Linum](../../../witte_linum/components/board_adc_scan/CMakeLists.txt)
seleciona `adc0`. A [partida](../../../witte_linum/drivers/adc/src/server.c) e
o [auxiliar de IRQ](../../../witte_linum/drivers/common/_startup.h) usam ADC1
em `0x40022000` (tamanho `0x400`, recurso 6), NVIC 18 → slot 14, bit 0.
O [servidor de DMA](../../../witte_linum/drivers/dma/src/server.c) controla DMA1
e DMAMUX1 (IDs 13 e 14); o pedido 9 do ADC1 usa stream 0, NVIC 11 → slot 15.
Compare a [partida do TC275](../../../tc275_lite/drivers/adc/src/server.c):
VADC G0 SR0, prontidão pela configuração do canal, sem depender de DMA.

### PWM e I²C

O backend PWM do TC275 usa clock fixo, assume 1 kHz para frequência zero e
limita o duty a 1000. A Linum usa prescaler e rejeita essas entradas.
Teste canais independentes, arredondamento e duty de 0 e 100%.

Ambos os controladores I²C devolvem status na palavra 0 e dados a partir da
palavra 2. O limite por fase é 8 bytes no TC275 e 16 na Linum. Na API antiga
do TC275 o cliente calcula a contagem de bytes. `ulmk_i2c_write_read` mantém
a posse do barramento até o START repetido e a leitura; o antigo `i2c_writeread`
faz duas chamadas no TC275 e insere STOP entre as fases na Linum. Teste limites
de tamanho, NACK, perda de arbitragem e recuperação. Na Linum o cliente de
DMA divide 16 bytes em mensagens LOAD de 12 e 4 bytes.

### QUADSPI da Linum

[Perfil](../../../witte_linum/components/board_qspi_jedec/CMakeLists.txt) ·
[raiz](../../../witte_linum/components/board_qspi_jedec/src/root_thread.c) ·
[comandos](../../../witte_linum/drivers/qspi/include/qspi.h) ·
[codec](../../../witte_linum/drivers/qspi/src/qspi_internal.h) ·
[servidor](../../../witte_linum/drivers/qspi/src/server.c) ·
[cliente de compatibilidade](../../../witte_linum/drivers/qspi/src/client.c).

Modo indireto: `QSPI` em `0x52005000`, tamanho `0x1000`, ID 19; não é a
faixa de endereços da NOR. HCLK de 240 MHz dividido por 16 (`PRESCALER=15`);
PG6, PF8–9 AF10, PF6–7 e PF10 AF9. NVIC 92 → slot 5, bit 0. O CubeH7 não
oferece LL dedicado ao QUADSPI e até `HAL_QSPI_Command_IT` consulta BUSY em
laço com `HAL_GetTick`. O backend usa campos CMSIS Device.

| `ioctl` | Entrada e saída (palavras de 32 bits) |
|---|---|
| `QSPI_IOCTL_JEDEC` (`0x4100`) | Sem entrada; 0 status com sinal, 1 três bytes do ID (primeiro nos bits 7:0) em caso de sucesso, 2 `SR`, 3 `CR` |
| `QSPI_IOCTL_CMD_READ` (`0x4101`) | 0 byte de comando, 1 tamanho (1–16 bytes); resposta 0 status, dados a partir de 1, byte baixo primeiro |
| `QSPI_IOCTL_READ` (`0x4102`) | Igual, com offset da flash no lugar do comando; a faixa deve caber; `0x0B`, endereço de 24 bits, oito ciclos dummy |
| `QSPI_IOCTL_CMD_READ_DBG` (`0x4103`) | Seis palavras: sucesso `SR` em 0, dados em 1–4; falha status negativo em 0, `SR` em 1; `CR` em 5 |

Essas posições são da mensagem IPC. `ulmk_ioctl` copia no máximo cinco palavras;
use `qspi_cmd_read_dbg` e `qspi_last_cr()` para obter a sexta. O cliente de
compatibilidade só copia bytes após sucesso. Argumentos inválidos
retornam `ULMK_EINVAL`, comandos desconhecidos `ULMK_ENOTSUP`. Para `0x9F` o
backend envia antes `FF 66 99 AB` (sair de QPI, habilitar reset, reset, sair
de power-down), dormindo 2 ms após cada um dos dois últimos comandos. Cada
transferência limpa eventos antigos, grava `DLR` (tamanho menos um para dados),
`CCR` e opcionalmente `AR`. A espera pela IRQ é de 100 ms **por transferência**,
não por pedido. Exija `TCF`, ausência de `TEF` e contagem exata da FIFO. Leia
byte a byte, limpe as flags por `FCR`, execute `DSB` e confirme a IRQ.
A recuperação descarta a notificação pendente, espera até 10 ms pelo abort
se necessário e esvazia a FIFO. Os [testes de transferência](../../../tests/linum_transfers/Makefile)
cobrem FIFO incompleta, timeout, abort e recuperação.

## Migre uma configuração existente

- Substitua os antigos adaptadores de `board_devices` por uma dependência:
  `REQUIRES ulmk_userspace_drivers`. Mantenha esse repositório ao lado de `ulmk`.
  O padrão `ULMK_EXTERNAL_COMPONENTS=ulmk_assymetric;ulmk_userspace_drivers`
  permite a descoberta; a aplicação escolhe o [perfil de dispositivos](../user-guide/index.md).
  O kernel mínimo e seu SDK sem drivers dispensam esse repositório.
  `hello_world`, `ping_pong` e os testes AMP do TC275 usam os fontes de
  drivers desse repositório com partida própria, sem registro de dispositivos.
- Faça um build limpo. `display_hello`,
  `display_touch`, `lvgl_benchmark` e `silicon_*` vêm de `ulmk_apps`; o LVGL usa
  o submódulo `deps/lvgl` desse repositório.
- O protocolo genérico opcional atende servidores personalizados.
  `silicon_device_manager` fornece servidores simulados de eco, tela e entrada.
  Mesmo no kit, esse caso testa o protocolo, não os drivers físicos.
- A ESP32-P4 foi retirada. Para reproduzir o cenário histórico em checkouts
  separados, use `ulmk` em `86c5d77`, `ulmk_boards` em `51b7baf` e `ulmk_apps`
  em `7d19f3c`. Havia panic antes da raiz em UP e SMP. O tamanho da RAM de
  usuário do SPI UP (21.376 bytes) não era representável por uma única região
  PMP NAPOT. Revise o layout e a proteção antes de qualquer retorno; essas
  revisões não são uma referência de HIL funcional.

A seguir: [Escolha o kit](../../../README.pt-BR.md) ou [repita o experimento de loopback](../user-guide/index.md).

## Termos e manutenção

No repositório vizinho `ulmk`, consulte `ulmk/docs/pt-BR/glossary/index.md`
para os termos comuns e `ulmk/docs/pt-BR/editorial/index.md` para revisar
as duas versões com `tools/docs.py`.
