# Drivers do TC275 Lite: da thread raiz ao periférico

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto](../README.pt-BR.md) · [Projetos de exemplo](../components/README.pt-BR.md) · [HIL](../scripts/README.pt-BR.md)

## Iniciar os serviços necessários à aplicação

O kernel inicia `ulmk_root_thread`, não `main`. Nessa thread, chame
[board_services_init](../board_services.c) uma vez. Ela inicia o pinmux,
o console ASCLIN0, o acesso ao relógio e o tick, depois o GPIO e os LEDs.
Inicie os servidores opcionais de hardware **na thread raiz**, antes de
executar seus clientes. Um servidor não deve criar outro driver durante
o atendimento de uma requisição.

Esta raiz inicia I2C0 e imprime uma amostra do potenciômetro. Use-a no
lugar da raiz de um componente, nunca junto com uma segunda raiz.

```c
#include <stdint.h>
#include <ulmk/microkernel.h>
#include <adc.h>
#include <i2c.h>
#include "board_config.h"
#include "board_console.h"
#include "board_services.h"

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	uint16_t raw;
	int rc;

	board_services_init(info);
	if (i2c_init(0u, ULMK_BOARD_I2C0_BITRATE_HZ) == ULMK_TID_INVALID) {
		board_console_puts("i2c_init failed\r\n");
		ulmk_thread_exit();
	}
	if (adc_init(0u) == ULMK_TID_INVALID) {
		board_console_puts("adc_init failed\r\n");
		ulmk_thread_exit();
	}
	rc = adc_config(0u);
	if (rc == ULMK_OK) {
		rc = adc_read(0u, &raw);
	}
	if (rc == ULMK_OK) {
		board_console_printf("pot raw=%u\r\n", (uint32_t)raw);
	} else {
		board_console_printf("ADC channel 0 failed rc=%d\r\n", rc);
	}
	ulmk_thread_exit();
}
```

- [I2C](i2c/include/i2c.h): `i2c_init(uint8_t n, uint32_t bitrate_hz)`
  não recebe estrutura de pinos. Use o valor da placa, 100000 Hz. O
  [servidor](i2c/src/server.c) guarda a taxa; a [inicialização da placa](../board_init.c)
  programa CLC1, FDIV (`INC=1`, `DEC=499`) e PISEL. Só mudar o argumento
  não altera o clock do barramento. Use o [scanner](../components/board_i2c_scanner/src/root_thread.c)
  para exercitar `i2c_probe()`; um ID de thread válido não prova que
  um dispositivo respondeu.
- [ADC](adc/include/adc.h): `adc_init(uint8_t n)` seleciona o módulo 0.
  O zero em `adc_config(0u)` e `adc_read(0u, &raw)` seleciona o canal
  lógico 0. O [cliente](adc/src/client.c) o traduz para grupo 0, canal 0.
  Confira o retorno antes de ler a saída.
- [CAN](can/include/can.h): `can_init(0u, 500000u, 1)` seleciona loopback.
  [PWM](pwm/include/pwm.h): `pwm_init(0u)` inicia um servidor GTM para
  os canais 0 e 1. Confira o TID do servidor e depois o retorno de cada
  operação. Para clientes portáveis, siga o [tutorial de caminhos de dispositivo](../components/README.pt-BR.md#comparar-o-mesmo-periférico-pelo-caminho-de-dispositivo).

## Acompanhar uma recepção CAN

![A aplicação chama o cliente IPC; o servidor do driver acessa o controlador, recebe uma notificação de IRQ e responde ao cliente](../../docs/assets/diagrams/driver.pt-BR.png)

[Fonte Draw.io](../../docs/assets/diagrams/driver.pt-BR.drawio)

1. A [aplicação](../components/board_can_loopback/src/root_thread.c)
   chama `can_recv()`. O [cliente](can/src/client.c) envia `CAN_MSG_RECV`
   ao endpoint da instância. Ele nunca acessa os registradores.
2. O [servidor](can/src/server.c) mapeia MultiCAN na própria thread. Se
   `NEWDAT` estiver zerado, reconhece a IRQ e aguarda a notificação de RX
   vinculada por `can_init()`. Se já houver um quadro, não precisa esperar.
3. O servidor lê o quadro e responde por IPC. O cliente desempacota o
   resultado. A aplicação o imprime via [board_console](../board_console.c),
   outro cliente IPC do [ASCLIN](asclin/src/server.c), que usa interrupções
   de TX/RX. O log em RAM fica em `g_ulmk_console_log`.

## Conceder acesso por dispositivo

[board.dts](../dts/board.dts) atribui IDs distintos aos dispositivos, sem
conceder acesso a toda a faixa `PERIPH`. Após zerar `.bss`, o BSP verifica
os clocks dos módulos antes de publicar os recursos que dependem dessa
sondagem. Ao criar cada servidor de hardware, conceda `ULMK_CAP_MAP_PERIPH`
e o bit do dispositivo. O servidor mapeia o bloco inteiro. Apenas os
consumidores de IRQ precisam de `ULMK_CAP_IRQ`.

| Responsável | Acesso no BSP convencional |
|---|---|
| [Pinmux](pinmux/src/server.c) | Mapeia PORTs suportadas sob demanda. GPIO, ASCLIN, CAN, I2C e PWM pedem operações de pino por IPC, inclusive a habilitação do CAN. |
| [GPIO](gpio/src/server.c) | Mapeia apenas `SCU_ERU` (23), sem acesso ao watchdog ou à PLL. |
| Interface do console e [adaptadores](../board_devices.c) | Sem permissões de MMIO. |
| Kernel | SRC, INT, controle das CPUs e STM2 permanecem privados. `ulmk_irq_bind_hw()` aceita um endereço SRC sem mapeamento em espaço de usuário. O [perfil dual](../amp/dual_ulmk/README.pt-BR.md) tem outro inventário. |

[board_timer_start](../board_timer.c) mapeia STM0 (21) somente para
leitura na raiz e inicia o tick. Outra thread com permissões explícitas
precisa do direito de mapear periféricos, `ULMK_BOARD_RESOURCE(STM0)` e
sucesso em `board_timer_map_clock()` antes de `board_timer_now_ticks()`.
Dormir dispensa esses recursos: `board_timer_sleep_us()` arredonda para
cima em milissegundos inteiros, no mínimo um, e chama `ulmk_sleep_ms()`.
`silicon_irq_stress` dispensa o tick e usa STM0 para leitura e escrita.
STM1 (22) só fica disponível à aplicação em UP; em SMP pertence à CPU1.

## Referência de hardware

| Item | Restrição |
|---|---|
| CPU0 | TC1.6E (1.6.1), diferente de `qemu_tc3xx` (1.6.2). DSPR0 tem **112 KiB**, `0x70000000`–`0x7001BFFF`. A faixa reservada começa em `0x7001C000` (classe 4). Não use 120 ou 240 KiB. |
| [Clocks e pinagem](../board_config.h) | Cristal de 20 MHz, CPU a 200 MHz, STM e GTM a 100 MHz. ASCLIN0 TX P14.0 / RX P14.1 usa `ULMK_BOARD_FA_HZ` = Baud2 = `fMAX / BAUD2DIV` = 200 MHz, não o clock do barramento. |
| Tick | STM0 em `0xF0000000`, CMP0/SR0 no SRC `0xF0038490`, bit SRE 10, SRPN 2. |
| Boot | [BMHD0](../bmhd.c) tem endereço de execução `0xA0000000` e de carga `0x80000000` (`KERNEL_FLASH_NC`, nome histórico). O [layout](../bmhd.ld.in) deve manter `_start` no STAD `0xA0000020`; o [CRC](../tools/gen_bmhd_crc.py) deve corresponder. |
| Dados | Os primeiros 24 KiB de cada núcleo secundário ficam reservados ao kernel. `USER_HEAP` ocupa 64 KiB na DSPR1 em `0x60008000` (24). A LMU compartilhada tem 32 KiB em `0x90000000`; o alias `0xB0000000` não é outro banco. |
| MPU | 16 faixas de dados e 8 de código por núcleo ([manual TC27x-D §5.8.3](https://www.infineon.com/assets/row/public/documents/10/44/infineon-tc27x-d-step-usermanual-en.pdf)). As janelas sob demanda voltam de DPR15 para `ULMK_ARCH_MPU_USER_DPR_BASE`. |

### Por que a CPU0 reserva 272 contextos

Cada área de salvamento de contexto (CSA) ocupa 64 bytes. Com 256 quadros,
`silicon_pool_exhaust` em UP chegou a `FCX=0` (classe 3) com 24 threads
em yield e os serviços da placa. Uma syscall suspensa pode reter toda a
cadeia de chamadas, além dos dois quadros iniciais. [memory.ld](../memory.ld)
reserva 272 quadros (17 KiB) na CPU0 e 128 em cada núcleo secundário.
O 1 KiB adicional vem da DSPR0, não do heap. O teste ainda cria 24 threads
antes da exaustão e verifica a recuperação de threads, endpoints e
notificações. Essa medida não define o limite de aplicações com outras
profundidades de chamada.
