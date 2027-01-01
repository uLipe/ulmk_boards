# Projetos no TC275 Lite: de um comando serial a três núcleos

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto CAN](../README.pt-BR.md) · [Tutorial de drivers](../drivers/README.pt-BR.md) · [Procedimentos HIL](../scripts/README.pt-BR.md)

## Alterar o exemplo em execução

Depois do primeiro loopback, experimente mudar `PERIOD_US` na
thread raiz do CAN de `200000u`
para `500000u`. Recompile e grave `board_can_loopback`. A sequência deve
avançar cerca de duas vezes por segundo; a taxa do barramento continua
em 500 kbit/s. Assim fica clara a diferença entre o ritmo da aplicação
e a configuração do controlador.

Para trocar de projeto, atribua a `APP` **um** dos nomes abaixo. Execute
no host, a partir de `ulmk`, com as [dependências](../deps/README.pt-BR.md)
instaladas. O caminho de saída é o mesmo. Só grave com o kit dedicado e
o [TAS ativo](../scripts/README-openocd.pt-BR.md): a gravação substitui
a aplicação na PFlash e exige acesso exclusivo ao depurador.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
APP=board_blinky
python3 tools/dev.py build --board "$BOARD" --clean \
  --no-components --component "$APP" &&
  "$BOARD/scripts/flash.sh" "$ELF"
```

Abra a VCOM em 115200 8N1 após a liberação da CPU. A mesma seleção vale
para `hello_world` (incluído no kernel) e `ping_pong` (no repositório
vizinho `ulmk_apps`). Cada um fornece sua thread raiz. Para
[criar um componente](../../docs/pt-BR/user-guide/index.md) em
`tc275_lite/components/`, registre um `NAME` exclusivo, o caminho do
fonte e `ROOT_THREAD`. A descoberta
dos componentes usa `ULMK_CHIP_DIR`. Os ensaios com várias imagens ficam em
`ulmk_assymetric/tests/tc275/` e usam o [port AMP](../amp/README.pt-BR.md).

## Interpretar os resultados na placa

| Componente | O que fazer e observar |
|---|---|
| `board_blinky` | LED1/2 alternam a cada 100 ms. Envie `help`, `status`, `led1 on`, `led1 off`, `led2 on` ou `led2 off`. Procure `led1=` no estado. |
| `gpio_led_notify` | Pressione Button1 em P00.7 para inverter os LEDs. Apesar do nome, a aplicação lê `/dev/input0` a cada 20 ms e dorme entre chamadas. P00.7 não tem entrada ERU. |
| `board_adc_pot` | Gire o potenciômetro em AN0, VADC G0CH0. `pot raw=` varia a cerca de 5 Hz; o fundo de escala é 4095 e a estimativa de tensão usa 3300 mV. |
| `board_pwm_led` | Observe rampas opostas de brilho de cerca de 4 s. GTM TOM0 CH12/13 controla P00.5/P00.6 em nível baixo ativo a 1 kHz, com ciclo de trabalho em milésimos. |
| `board_can_loopback` | O nó 0 transmite ao nó 1, ambos em LBM. TX P20.8, RX P20.7 e `#NEN` do TLE9251 em P20.6 baixo continuam configurados. `loopback=0` seleciona a via externa e requer um barramento real. |
| `board_i2c_scanner` | Use I2C0 a 100 kbit/s: SCL P15.4, SDA P15.5. Providencie pull-ups externos; o módulo do sensor pode já incluí-los. |
| `board_irq_attach_blinky` | Somente UP. Procure `attach ok` e `heartbeat hits=` crescente. STM1 CMP0 é rearmado a cerca de 5 Hz; a thread acordada altera os LEDs. |
| `freertos_blinky` e `freertos_sem_demo` | A camada de compatibilidade `freertos` executa tarefas sobre o ulmk em espaço de usuário, sem outro RTOS. Confira os LEDs alternados ou `Task A` e `Task B got sem`. |

**Leitura da grade I2C:** zero fica em branco; um endereço em hexadecimal
indica ACK e `--` indica NACK. `TO` marca timeout, `!!` outro erro e `..`
um endereço não testado após interromper a varredura. Confira se houve
`scan incomplete` antes de interpretar `found 0 device(s)` como barramento
vazio. Um teste positivo exige um dispositivo conhecido.

**Escolha da interrupção:** para bordas, use `ulmk_gpio_subscribe()` em um pino
da tabela ERU, como P00.4 (canal 2, seleção 2).
O GPIO trata EIFR e `SRC_SCUERU0`. Já o exemplo de attach usa um callback
confiável em modo supervisor. Ele só atende o timer e retorna `true` para
o kernel reconhecer a IRQ e sinalizar a notificação. Nunca chame o IPC dos
LEDs nesse callback. `board.cmake` habilita
`ULMK_CONFIG_IRQ_ATTACH` por padrão; desabilitá-lo resulta em `ENOTSUP`.

## Migre as quatro demos do Device Manager

Retire o sufixo histórico `_dm` das seleções salvas. Cada raiz requer
`ulmk_userspace_drivers` e seleciona um perfil do DTS.
Chame `ulmk_device_manager_init(info)` uma vez na raiz. Pare se falhar;
não inicie outro servidor GPIO nem repita uma partida parcial.

| Componente | Perfil, caminho e cabeçalho |
|---|---|
| `board_adc_pot` | `adc0` → `/dev/adc0`, `<ulmk/adc.h>` |
| `board_pwm_led` | `pwm0` → `/dev/pwm0`, `<ulmk/pwm.h>` |
| `board_can_loopback` | `can0` → `/dev/can0`, `<ulmk/can.h>` |
| `gpio_led_notify` | `input0` → `/dev/input0` (`<ulmk/input.h>`), `gpio0` → `/dev/gpio0` (`<ulmk/gpio.h>`) |

Cada consumidor verifica `ulmk_device_open(path, &dev)` antes de usar o
[cliente IPC tipado](../drivers/README.pt-BR.md). A abertura desses
dispositivos PURE é local; só as operações contatam o servidor.

## Um kernel em três núcleos

No mesmo terminal, substitua o passo de compilação por:

```bash
APP=smp_console_3cpu
python3 tools/dev.py build --board "$BOARD" --clean --enable-smp \
  --no-components --component "$APP" &&
  "$BOARD/scripts/flash.sh" "$ELF"
```

- `smp_console_3cpu`: procure mensagens
  periódicas nas **três CPUs** a cada 500 ms e nenhum alerta de afinidade.
- `smp_can_demo`: compare `CPU0 TX` com
  `CPU1 decoded seq` e confira os dois LEDs.
- `smp_tps_pwm`: gire o potenciômetro. CPU0
  e CPU1 pedem amostras a 10 Hz ao servidor da CPU2 e controlam saídas
  PWM complementares. Um erro de ADC mantém o duty anterior; uma amostra
  zero é válida.

Em SMP, a CPU1 usa STM1 para seu tick. Não combine esse modo com o exemplo
de attach UP. Para capturas automáticas, use o [guia HIL](../scripts/README.pt-BR.md).

## Referência

- [`board_can_loopback/src/root_thread.c`](board_can_loopback/src/root_thread.c) — thread raiz do CAN
- [`board_can_loopback/CMakeLists.txt`](board_can_loopback/CMakeLists.txt) — exemplo de registro
- [`board_blinky/src/root_thread.c`](board_blinky/src/root_thread.c) — board_blinky
- [`gpio_led_notify/src/root_thread.c`](gpio_led_notify/src/root_thread.c) — gpio_led_notify
- [`board_adc_pot/src/root_thread.c`](board_adc_pot/src/root_thread.c) — board_adc_pot
- [`board_pwm_led/src/root_thread.c`](board_pwm_led/src/root_thread.c) — board_pwm_led
- [`board_i2c_scanner/src/root_thread.c`](board_i2c_scanner/src/root_thread.c) — board_i2c_scanner
- [`board_irq_attach_blinky/src/root_thread.c`](board_irq_attach_blinky/src/root_thread.c) — board_irq_attach_blinky
- [`freertos_blinky/src/root_thread.c`](freertos_blinky/src/root_thread.c) — freertos_blinky
- [`freertos_sem_demo/src/root_thread.c`](freertos_sem_demo/src/root_thread.c) — freertos_sem_demo
- [`drivers/gpio/src/hardware.c`](../drivers/gpio/src/hardware.c) — tabela ERU
- [`board.cmake`](../board.cmake)
- [`dts/board.dts`](../dts/board.dts) — DTS
- [`smp_console_3cpu/src/root_thread.c`](smp_console_3cpu/src/root_thread.c) — smp_console_3cpu
- [`smp_can_demo/src/root_thread.c`](smp_can_demo/src/root_thread.c) — smp_can_demo
- [`smp_tps_pwm/src/root_thread.c`](smp_tps_pwm/src/root_thread.c) — smp_tps_pwm
