# Drivers do TC275 Lite: da thread raiz ao periférico

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto](../README.pt-BR.md) · [Projetos de exemplo](../components/README.pt-BR.md) · [HIL](../scripts/README.pt-BR.md)

## Iniciar os serviços necessários à aplicação

O manifesto do ADC requer
`ulmk_userspace_drivers` e seleciona `adc0`. No DTS,
`adc0` precisa do recurso VADC e depende de `base`, que inicia os
serviços da placa. A raiz
verifica `ulmk_device_manager_init(info)` antes de abrir `/dev/adc0`.
Não inicie os mesmos serviços à mão nem repita uma partida parcial.

`console` inicia pinmux e serial sem o tick. `uart0` depende de `console`
e publica a instância ASCLIN já iniciada em `/dev/uart0`. `base` também
depende de `console` e acrescenta o timer, GPIO e LEDs. Se a aplicação
precisar controlar o STM0, selecione apenas `console`.

O `scanner` seleciona
`i2c0` e abre `/dev/i2c0`. A abertura não prova que um dispositivo respondeu.
A partida da placa programa o divisor sob EndInit.
Os clientes portáveis ficam em `../ulmk_userspace_drivers`; consumidores
nativos como o [port AMP](../amp/README.pt-BR.md) têm sua própria partida.

## Acompanhar uma recepção CAN

![A aplicação chama o cliente IPC; o servidor do driver acessa o controlador, recebe uma notificação de IRQ e responde ao cliente](../../docs/assets/diagrams/driver.pt-BR.png)

[Fonte Draw.io](../../docs/assets/diagrams/driver.pt-BR.drawio)

1. A aplicação
   abre `/dev/can0` sem IPC. O cliente tipado de `<ulmk/can.h>` envia pedidos
   de recepção diretamente ao endpoint da instância, sem acessar registradores.
2. O backend do servidor CAN mapeia MultiCAN. TX e RX compartilham uma
   IRQ. Durante a única espera de 20 ms do kernel por TX, o servidor mascara
   a interrupção de RX sem desativar a recepção. Não precisa mapear um timer.
   O sucesso de TX exige `TXPND` com `TXRQ` zerado, não um quadro recebido.
   O servidor verifica `NEWDAT` e bloqueia na notificação se necessário.
3. O servidor lê o quadro e responde por IPC. O cliente desempacota o
   resultado. A aplicação o imprime via `board_console`,
   outro cliente IPC do ASCLIN, que usa interrupções
   de TX/RX. O log em RAM fica em `g_ulmk_console_log`.

## Conceder acesso por dispositivo

`board.dts` atribui IDs distintos aos dispositivos, sem
conceder acesso a toda a faixa `PERIPH`. Após zerar `.bss`, o BSP verifica
os clocks dos módulos antes de publicar os recursos que dependem dessa
sondagem. Ao criar cada servidor de hardware, conceda `ULMK_CAP_MAP_PERIPH`
e o bit do dispositivo. O servidor mapeia o bloco inteiro. Apenas os
consumidores de IRQ precisam de `ULMK_CAP_IRQ`.

| Responsável | Acesso no BSP convencional |
|---|---|
| Pinmux | Mapeia PORTs suportadas sob demanda. GPIO, ASCLIN, CAN, I2C e PWM pedem operações de pino por IPC, inclusive a habilitação do CAN. |
| GPIO | Mapeia apenas `SCU_ERU` (23), sem acesso ao watchdog ou à PLL. |
| Interface do console | Sem permissões de MMIO. |
| Kernel | SRC, INT, controle das CPUs e STM2 permanecem privados. `ulmk_irq_bind_hw()` aceita um endereço SRC sem mapeamento em espaço de usuário. O [perfil dual](../amp/README.pt-BR.md) tem outro inventário. |

`board_timer_init` mapeia STM0 (21) somente para
leitura na raiz e inicia o tick. Outra thread com permissões explícitas
precisa do direito de mapear periféricos, `ULMK_BOARD_RESOURCE(STM0)` e
sucesso em `board_timer_map_clock()` antes de `board_timer_now_ticks()`.
Dormir dispensa esses recursos: `board_timer_sleep_us()` arredonda para
cima em milissegundos inteiros, no mínimo um, e chama `ulmk_sleep_ms()`.
`silicon_irq_stress` dispensa o tick e usa STM0 para leitura e escrita.
STM1 (22) só fica disponível à aplicação em UP; em SMP pertence à CPU1.

## Limites dos dispositivos nesta placa

| Serviço | Roteamento e limites |
|---|---|
| ADC | Canal lógico 0, 12 bits, referência nominal de 3300 mV. O driver espera até 10 ms pelo resultado e descarta conversões tardias. |
| GPIO | Quatro assinaturas de borda em pinos com rota pela ERU. O Button1 (P00.7) não tem rota. `gpio_led_notify` lê o nível a cada 20 ms e pode perder pulsos curtos. |
| INPUT | `/dev/input0` usa GPIO por IPC, sem MMIO. Button1 ativo baixo gera `KEY_ENTER` e `SYNC`. A aplicação faz o debounce. |
| UART | Compartilha a ASCLIN0 com o console. A interrupção da FIFO não confirma a saída do último bit na linha, por isso `drain` retorna `ULMK_ENOTSUP`. |
| PWM | Os canais 0 e 1 controlam LED1 e LED2, ativos em nível baixo. O FXCLK1 do GTM opera a 6,25 MHz. Períodos de 2 a 65535 ticks dão uma faixa nominal de 96 a 3.125.000 Hz. |
| I²C | I2C0 a 100 kHz, até 8 bytes por fase. Cada pacote ou STOP explícito espera até 5 ms pelo evento correspondente. A leitura combinada mantém o barramento entre pacotes. |
| CAN | O MultiCAN aceita 125, 250 e 500 kbit/s. O loopback interno vai do nó 0 ao nó 1. |

## Referência de hardware

| Item | Restrição |
|---|---|
| CPU0 | TC1.6E (1.6.1), diferente de `qemu_tc3xx` (1.6.2). DSPR0 tem **112 KiB**, `0x70000000`–`0x7001BFFF`. A faixa reservada começa em `0x7001C000` (classe 4). Não use 120 ou 240 KiB. |
| Clocks e pinagem | Cristal de 20 MHz, CPU a 200 MHz, STM e GTM a 100 MHz. ASCLIN0 TX P14.0 / RX P14.1 usa `ULMK_BOARD_FA_HZ` = Baud2 = `fMAX / BAUD2DIV` = 200 MHz, não o clock do barramento. |
| Tick | STM0 em `0xF0000000`, CMP0/SR0 no SRC `0xF0038490`, bit SRE 10, SRPN 2. |
| Boot | BMHD0 tem endereço de execução `0xA0000000` e de carga `0x80000000` (`KERNEL_FLASH_NC`, nome histórico). O layout deve manter `_start` no STAD `0xA0000020`; o CRC deve corresponder. |
| Dados | Os primeiros 24 KiB de cada núcleo secundário ficam reservados ao kernel. `USER_HEAP` ocupa 64 KiB na DSPR1 em `0x60008000` (24). A LMU compartilhada tem 32 KiB em `0x90000000`; o alias `0xB0000000` não é outro banco. |
| MPU | 16 faixas de dados e 8 de código por núcleo ([manual TC27x-D §5.8.3](https://www.infineon.com/assets/row/public/documents/10/44/infineon-tc27x-d-step-usermanual-en.pdf)). As janelas sob demanda voltam de DPR15 para `ULMK_ARCH_MPU_USER_DPR_BASE`. |

### Por que a CPU0 reserva 272 contextos

Cada área de salvamento de contexto (CSA) ocupa 64 bytes. Com 256 quadros,
`silicon_pool_exhaust` em UP chegou a `FCX=0` (classe 3) com 24 threads
em yield e os serviços da placa. Uma syscall suspensa pode reter toda a
cadeia de chamadas, além dos dois quadros iniciais. `memory.ld`
reserva 272 quadros (17 KiB) na CPU0 e 128 em cada núcleo secundário.
O 1 KiB adicional vem da DSPR0, não do heap. O teste ainda cria 24 threads
antes da exaustão e verifica a recuperação de threads, endpoints e
notificações. Essa medida não define o limite de aplicações com outras
profundidades de chamada.

## Referência

- [`components/board_adc_pot/CMakeLists.txt`](../components/board_adc_pot/CMakeLists.txt) — manifesto do ADC
- [`dts/board.dts`](../dts/board.dts) — DTS
- [`board_services.c`](../board_services.c) — serviços da placa
- [`components/board_adc_pot/src/root_thread.c`](../components/board_adc_pot/src/root_thread.c) — raiz
- [`components/board_i2c_scanner/src/root_thread.c`](../components/board_i2c_scanner/src/root_thread.c) — scanner
- [`board_init.c`](../board_init.c) — partida da placa
- [`components/board_can_loopback/src/root_thread.c`](../components/board_can_loopback/src/root_thread.c) — aplicação
- [`can/src/hardware.c`](can/src/hardware.c) — backend do servidor CAN
- [`board_console.c`](../board_console.c) — board_console
- [`asclin/src/hardware.c`](asclin/src/hardware.c) — ASCLIN
- [`pinmux/src/hardware.c`](pinmux/src/hardware.c) — Pinmux
- [`gpio/src/hardware.c`](gpio/src/hardware.c) — GPIO
- [`board_timer.c`](../board_timer.c) — board_timer_init
- [`button/src/hardware.c`](button/src/hardware.c) — INPUT
- [`board_config.h`](../board_config.h) — Clocks e pinagem
- [`bmhd.c`](../bmhd.c) — BMHD0
- [`bmhd.ld.in`](../bmhd.ld.in) — layout
- [`tools/gen_bmhd_crc.py`](../tools/gen_bmhd_crc.py) — CRC
- [`memory.ld`](../memory.ld)
