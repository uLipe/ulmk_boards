# Dependências da Linum: cabeçalhos STM32 e console RTT

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

## Baixe os fontes

Em `ulmk/`, com Git e acesso à rede, execute:

```bash
../ulmk_boards/witte_linum/deps/fetch.sh
```

`fetch.sh` confere os checkouts Git existentes com as tags abaixo.
Se a tag faltar ou o commit divergir, o script para sem apagar arquivos
locais. Ele não verifica edições sem commit. Use checkouts limpos nas medições.

| Destino | Revisão em uma instalação nova | Arquivo necessário |
|---|---|---|
| `cmsis_device_h7` | ST `v1.10.7` | `Include/stm32h753xx.h` |
| `cmsis_core` | ST `v5.9.0` | `Core/Include/core_cm7.h` |
| `stm32h7xx_hal_driver` | ST `v1.11.6` | `Inc/stm32h7xx_ll_gpio.h` |
| `rtt` | SEGGER RTT `V8.58.0` | `RTT/SEGGER_RTT.c` |

## O que entra no executável

`stm32ll.cmake` seleciona as definições de registradores
do CMSIS e as funções inline da camada LL da ST. `board_ll.h`
reúne os cabeçalhos; `board.cmake` define `STM32H753xx`
e `RTT_USE_ASM=0`. O executável não inclui os arquivos `.c` da HAL do
Cube nem as rotinas `HAL_*`. `board_init.c` configura
os clocks. Controladores sem cobertura da LL, como o FDCAN,
usam diretamente as definições do CMSIS. O backend USART1
usa LL para a FIFO e o baud rate, mas CMSIS para direção e seleção de eventos.
As funções LL correspondentes usam acessos exclusivos em memória do tipo
Device. Só o servidor escreve em CR1.

`rtt.cmake` compila `SEGGER_RTT.c`. A configuração local
reserva 4096 bytes no sentido placa-host e 64 bytes no sentido inverso.
Esse é o canal do console, independente da USART1. Se a configuração
parar por falta de arquivo, confira a tabela e a revisão instalada antes
de recompilar. Para o benchmark, o LVGL fica em `ulmk_apps/deps/lvgl`;
este script não o instala.

A seguir: [Compile a primeira imagem da Linum](../README.pt-BR.md).

## Referência

- [`fetch.sh`](fetch.sh)
- [`stm32ll.cmake`](stm32ll.cmake)
- [`board_ll.h`](board_ll.h)
- [`board.cmake`](../board.cmake)
- [`board_init.c`](../board_init.c)
- [`drivers/can/src/hardware.c`](../drivers/can/src/hardware.c) — FDCAN
- [`drivers/uart/src/hardware.c`](../drivers/uart/src/hardware.c) — backend USART1
- [`rtt.cmake`](rtt.cmake)
- [`SEGGER_RTT_Conf.h`](SEGGER_RTT_Conf.h) — configuração local
