# Drivers da Linum: do pino ao framebuffer

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

O [primeiro boot](../README.pt-BR.md) exercita um pino e o temporizador.
A tela exige mais três condições: RAM externa disponível, mapeamento na
thread que desenha e uma interrupção que sinalize um momento seguro para
trocar os buffers.

## Inventário de memória

[board.dts](../dts/board.dts) inclui [zephyr.dts](../dts/zephyr.dts) e
seleciona os recursos do ulmk. Dele saem os bancos do linker e
`ulmk/resources.h`. [memory.ld](../memory.ld) define os tamanhos das
pilhas e o alinhamento, inclusive 256 KiB para código de usuário e 32 KiB
para RAM de usuário.

| Região | Endereço | Uso |
|---|---|---|
| Flash interna | `0x08000000` | 2 MiB, imagem de boot |
| SRAM AXI | `0x24000000` | Primeiros 384 KiB para `KERNEL_RAM`; `SHARED_RAM` começa em `0x24060000`, com tamanho `0x1FF00` |
| Marcador reservado | `0x2407FF00` | Últimos 256 bytes da SRAM AXI, fora da BSS |
| SDRAM no FMC | `0xC0000000` | 8 MiB, recurso de ID 1 só após a verificação bem-sucedida |
| NOR externa | QUADSPI | Comandos indiretos, sem uso como RAM no boot |

A [verificação na partida](../board_init.c) registra `0x53444F4B` em caso
de sucesso ou `0x53444641` em caso de falha. A [verificação em espaço de usuário](../board_sdram.c)
reescreve as duas primeiras palavras: faça isso antes que um framebuffer
ocupe esses endereços.

## Escolha o controlador

| Serviço | Hardware e responsabilidades |
|---|---|
| [pinmux](pinmux/src/server.c), [gpio](gpio/src/server.c) | Função alternativa, resistores internos, direção e níveis. LEDs ativos em nível baixo: verde PG2, vermelho PB2, azul PG3. A assinatura genérica de EXTI retorna `ULMK_ENOTSUP`. |
| [uart](uart/src/server.c), [console](../board_console.c) | A USART1 continua disponível. O console e os diagnósticos do kernel usam [RTT](../board_rtt.c). |
| [timer](../board_timer.c), [pwm](pwm/src/server.c) | TIM2 mede o tempo a 240 MHz; as esperas via SysTick arredondam para cima em milissegundos. TIM12 CH1 PH6 controla a luz de fundo e TIM4 CH2 PB7, o buzzer. |
| [can](can/src/server.c) | FDCAN1 PH13/PH14 e FDCAN2 PB12/PB13 compartilham a RAM de mensagens. A demo usa dois controladores a 500 kbit/s, sem loopback interno. |
| [qspi](qspi/src/server.c) | W25Q128, PF6–10 e PG6. Mantenha WP# e HOLD# em nível alto no SPI de uma via. `qspi_cmd_read` e `qspi_read` aguardam o fim da transferência. |

## Compartilhe o DMA sem compartilhar os registradores

O [serviço de DMA](dma/src/server.c) controla DMA1 e DMAMUX com uma thread
por canal de transferência. Os dados são copiados na entrada e na saída
por IPC. O [ADC](adc/src/server.c) usa o canal 0 para uma conversão avulsa
de dois bytes; `adc_scan_all` faz dez leituras. O [driver de I2C3](i2c/src/server.c)
usa os canais 1 e 2 para TX e RX, além da interrupção de evento. Ambos
inicializam o DMA em suas rotinas de partida, chamadas pela thread raiz.

O [driver de toque](touch/src/server.c) usa o FT5446 em `0x38` no I2C3
(PH7/PH8, 400 kHz). O próprio servidor mapeia EXTI e SYSCFG para tratar
a interrupção ativa em nível baixo de PH9 na EXTI9. Não é preciso assinar
um evento genérico de GPIO.

## Apresente um quadro

[board_devices_register](../board_devices.c) inicia a tela, mapeia a SDRAM
para a raiz, registra [display_dm](display_dm/src/server.c), ajusta a luz
de fundo e inicia o I2C antes do toque e de [touch_dm](touch_dm/src/server.c).
Os nomes dos dispositivos são `/dev/disp0` e `/dev/input0`.

Os mapeamentos valem por thread. Uma thread que desenha precisa de
`ULMK_CAP_MAP_SHARED` e deve chamar `board_devices_map_fb()` antes de
acessar os pixels. Use `ULMK_MMAP_SHARED` com atributos de memória Normal,
não Device. Dois quadros RGB565 de 1024×600 ocupam `0x258000` bytes. O
pool de 5 MiB do LVGL começa logo depois deles, conforme [board_config.h](../board_config.h).

O [servidor LTDC](display/src/server.c) atende `display_write` e
`display_flip`. Ele programa o endereço no registrador sombra, solicita a
recarga no intervalo de apagamento vertical e bloqueia até a interrupção
de linha. Se a luz de fundo acender mas a tela não atualizar, confira
separadamente o mapeamento e a notificação de recarga.

A seguir: [Acompanhe o pedido de identificação da flash](../../docs/pt-BR/developer-guide/index.md).
