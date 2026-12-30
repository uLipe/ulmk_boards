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
sobrescreve temporariamente duas palavras, limpa e invalida o cache, confere
o padrão e restaura as palavras. Faça isso antes de desenhar, nunca em um
buffer ativo.

## Escolha o controlador

| Serviço | Hardware e responsabilidades |
|---|---|
| [pinmux](pinmux/src/server.c), [gpio](gpio/src/server.c) | Função alternativa, resistores internos, direção e níveis. LEDs ativos em nível baixo: verde PG2, vermelho PB2, azul PG3. A assinatura genérica de EXTI retorna `ULMK_ENOTSUP`. |
| [uart](uart/src/server.c), [console](../board_console.c) | A USART1 continua disponível. O console e os diagnósticos do kernel usam [RTT](../board_rtt.c). |
| [timer](../board_timer.c), [pwm](pwm/src/server.c) | TIM2 mede o tempo a 240 MHz; as esperas via SysTick arredondam para cima em milissegundos. TIM12 CH1 PH6 controla a luz de fundo e TIM4 CH2 PB7, o buzzer. |
| [can](can/src/server.c) | FDCAN1 PH13/PH14 e FDCAN2 PB12/PB13 compartilham a RAM de mensagens. A demo usa dois controladores a 500 kbit/s, sem loopback interno. |
| [qspi](qspi/src/server.c) | W25Q128, PF6–10 e PG6. Mantenha WP# e HOLD# em nível alto no SPI de uma via. `qspi_cmd_read` e `qspi_read` aguardam o fim da transferência. |

## Compartilhe o DMA sem compartilhar os registradores

Um [servidor de DMA](dma/src/server.c) mapeia DMA1 e DMAMUX1 como recursos
separados. Mantém um dono por canal e copia dados por IPC. Cada buffer ocupa
uma linha de cache própria de 32 bytes. ARM inicia a transferência; WAIT
inicia o prazo do cliente em milissegundos e consome a conclusão, inclusive
se a IRQ chegou antes de WAIT. Não reutilize um canal armado.

O [ADC](adc/src/server.c) usa o canal 0 para uma conversão de dois bytes.
O [backend de I2C3](i2c/src/hardware.c) usa os canais 1 e 2 para TX e RX.
Confere STOP e erros separadamente da conclusão do DMA. O I2C admite 100
e 400 kHz; a configuração do toque usa 400 kHz.

O [driver de toque](touch/src/server.c) usa o FT5446 em `0x38` no I2C3
(PH7/PH8, 400 kHz). O próprio servidor mapeia EXTI e SYSCFG para tratar
a interrupção ativa em nível baixo de PH9 na EXTI9. Não é preciso assinar
um evento genérico de GPIO.

## Inicie só os serviços necessários do painel

Selecione `screen0`, `input0` ou ambos no perfil da imagem. O [DTS](../dts/board.dts)
descreve as dependências e o [BSP](../board_services.c) fornece as funções
de partida. Chame `ulmk_device_manager_init(info)` uma vez na raiz e confira
`ULMK_OK` antes de iniciar os consumidores. Não repita uma partida parcial.

- Toque: `input0` depende de `i2c0`. [board_touch_xy](../components/board_touch_xy/src/root_thread.c)
  abre `/dev/input0` e consome eventos INPUT. Dispensa tela e luz de fundo.
- Tela: `screen0` depende de `pwm0` e requer LTDC e SDRAM. Não inicia o toque.
  O consumidor abre `/dev/screen0`.

## Apresente um quadro

Use `<ulmk/screen.h>` na thread que desenha. Verifique `ulmk_screen_map`
antes de desenhar. A thread precisa de `ULMK_CAP_MAP_SHARED` e acesso ao
recurso SDRAM; abrir o caminho não concede acesso à memória.
Dois quadros RGB565 de 1024×600 ocupam `0x258000` bytes. O
pool de 5 MiB do LVGL começa logo depois deles, conforme [board_config.h](../board_config.h).

O cliente SCREEN envia quadros inteiros ou retângulos alterados diretamente
ao [servidor LTDC](display/src/server.c). O servidor cuida da manutenção de cache
e sincroniza a troca com o apagamento vertical. Confira o retorno antes de
reutilizar o buffer. A luz de fundo acesa não comprova que houve recarga.

A seguir: [Acompanhe o pedido de identificação da flash](../../docs/pt-BR/developer-guide/index.md).
