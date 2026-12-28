# Drivers do P4: acompanhe a transferência da memória até a tela

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

Depois do [primeiro boot](../README.pt-BR.md), separe três etapas: a CPU
consegue ler a RAM externa, o DMA consegue ler os mesmos bytes e a tela
os consome no ritmo certo. O teste de memória só confirma a primeira.

## Boot e limites da memória

O mapa da revisão 1 em [memory.ld](../memory.ld) reserva os primeiros
128 KiB da SRAM HP para a L2. O bootloader carrega o kernel na RAM interna;
a aplicação executa diretamente da flash.

| Região | Base e tamanho | Restrição |
|---|---|---|
| `KERNEL_FLASH` | `0x40000020`, 2 MiB | Deslocamento do cabeçalho da imagem; [descritor da aplicação](../app_desc.ld.in) e código de usuário |
| `KERNEL_IRAM` | `0x4FF20000`, `0xCBD0` bytes | [Partida e traps](../vectors.ld.in), [código do kernel](../kernel_text.ld.in) |
| Área de trabalho da ROM | De `0x4FF2CBD0` até antes de `0x4FF40000` | Mantenha `.bss` longe dos ponteiros `rom_spiflash_legacy_*` |
| `KERNEL_RAM` | `0x4FF40000`, 384 KiB | [Dados](../kernel_data.ld.in), BSS, pilhas e pool |
| `SHARED_RAM` | `0x50108000`, 32 KiB | SRAM LP |
| PSRAM | `0x48000000`, 8 MiB | Dois buffers RGB565, margem de 64 KiB, heap de 5 MiB do LVGL em `0x48268000` |

A [partida](../board_init.c) desarma os watchdogs do boot, restabelece
as respostas de erro do barramento e seleciona o [clock de 400 MHz da CPU](../board_cpu_clk.c).
Os [serviços da placa](../board_services.c) inicializam a PSRAM depois dos
pinos e restauram de novo as respostas de erro e os limites de espera do
barramento após as chamadas à ROM.

A [configuração de PMP](../board_config.h) tem 16 entradas: o boot trava
0–2 e 15, as [janelas da placa](../board_pmp.c) ocupam 9–13 e os mapeamentos
temporários compartilham a 14. Com `ULMK_ARCH_PMP_URAM_TOR=0`, o arredondamento
da janela de RAM do usuário inclui mais memória que a alocação exata.
Não presuma uma fronteira rígida entre a RAM do kernel e a do usuário neste port.

## Quem controla cada transferência?

| Código | Responsabilidade |
|---|---|
| [pinmux](pinmux/src/server.c), [gpio](gpio/src/server.c), [pwm](pwm/src/server.c) | IOMUX e matriz GPIO, níveis, canal 0 do LEDC com clock do cristal no GPIO26. O blinky e a luz de fundo compartilham o pino. |
| [uart](uart/src/server.c) | Um servidor por controlador UART0–4. O serviço de console escreve na FIFO da UART0 com espera limitada para evitar encadear chamadas à UART. |
| [adc](adc/src/server.c), [dma](dma/src/server.c) | Amostragem contínua ADC-Digi, polarização do SAR via REGI2C e recepção por AHB-PDMA. Chame `dma_init(0u)` antes do ADC. O serviço de DMA também faz cópias em memória. |
| [spi](spi/src/server.c), [gdma_axi](gdma_axi/src/server.c) | Full duplex com pares independentes de transmissão e recepção AXI-PDMA. GPSPI2 nos pinos 2/3/4/5 e GPSPI3 nos pinos 9/10/11/12 na ordem clock/MOSI/MISO/CS. O loopback por software exige entrada habilitada no MOSI. |
| [can](can/src/server.c) | Autorrecepção do TWAI0; TX/RX nos pinos 16/17 |
| [i2c](i2c/src/server.c), [touch](touch/src/server.c) | I2C0 com SCL/SDA nos pinos 8/7, opcode 6 para repeated start; o GT911 é procurado em `0x5D` e depois `0x14` |
| [display_dm](display_dm/src/server.c), [touch_dm](touch_dm/src/server.c) | Adaptadores de classe registrados por [board_devices](../board_devices.c) em `/dev/disp0` e `/dev/input0` |

O [exemplo SPI](../components/board_spi_loopback/src/root_thread.c)
inicia o DMA AXI antes dos dois servidores. Cada um envia `A5 5A C3 3C`
e confere os quatro bytes de volta. O driver aguarda a conclusão pelo
DMA, sem consultar o registrador de estado do SPI em laço. Reserve o MSPI
para flash e PSRAM.

## Do framebuffer aos pixels

1. A [configuração da PSRAM](../board_psram.c) usa força de saída 2 e
   200 MHz DTR. A [calibração](../board_psram_tune.c) escolhe a fase do
   DQS e as linhas de atraso, depois refina a janela AXI. Confira a
   calibração e a leitura dos dados gravados antes de rodar o LVGL.
2. A [inicialização da tela](display/src/server.c) configura o
   [host do EK79007](dsi/src/dsi.c) sem padrão de teste: duas vias de
   1 Gbit/s, clock de pixel de 48 MHz, 1024×600 RGB565. Sem PSRAM, os
   pequenos buffers em software não comprovam a saída no painel completo.
3. A primeira troca de quadro inicia o [DW_GDMA que alimenta a ponte DPI](dsi/src/dsi_fb.c).
   Durante a transmissão, `dw_gdma_rearm` revalida o descritor e reinicia
   o canal antes de a ponte esvaziar. O retorno `true` permite ao kernel
   confirmar a interrupção e notificar quem apresenta o quadro. As chamadas
   seguintes descartam notificações antigas e aguardam até 100 ms por um
   novo quadro. `dsi_fb_present_timeouts()` conta os prazos perdidos.

## Diagnóstico de travamentos

- **Um núcleo trava com DMA concorrente.** [sync_map_for](../board_cache.c)
  seleciona apenas a L1 para SRAM HP e L1 mais L2 para endereços externos
  com cache. Enviar um endereço interno à L2 pode travar um núcleo sem trap
  nem resposta ao outro núcleo, com `mepc` na última instrução concluída.
- **Dados corrompidos após uma transferência.** Não escreva pelo alias sem
  cache para depois descarregar linhas antigas sobre os mesmos dados.
  Cada buffer SPI ocupa uma linha alinhada de 64 bytes. O descritor da tela
  usa o alias sem cache para dispensar operações de cache no callback.
- **A thread não acorda.** Confira a [rota](../board_irq.c) na CPU que faz
  o vínculo. O SYSTIMER usa a entrada 16 do CLIC, o I2C0 a 17, o DW_GDMA a
  18 e a interrupção entre núcleos a 32. Não confunda esses números com
  os das linhas da placa. O port usa CLIC vetorizado, sem PLIC; o retorno
  da trap precisa preservar `mcause` e restaurar o nível de interrupção.

A seguir: [Acompanhe um pedido e sua resposta](../../docs/pt-BR/developer-guide/index.md).
