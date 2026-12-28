# Dependências da Linum: cabeçalhos STM32 e console RTT

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

## Baixe os fontes

Em `ulmk/`, com Git e acesso à rede, execute:

```bash
../ulmk_boards/witte_linum/deps/fetch.sh
```

Confira antes os destinos. [fetch.sh](fetch.sh) conserva as pastas que
contêm um diretório `.git`, sem atualizar nem conferir a revisão. Ele
remove e recria os demais destinos com esses nomes. Antes de executar,
preserve as alterações locais ou as cópias instaladas manualmente.

| Destino | Revisão em uma instalação nova | Arquivo necessário |
|---|---|---|
| `cmsis_device_h7` | ST `v1.10.7` | `Include/stm32h753xx.h` |
| `cmsis_core` | ST `v5.9.0` | `Core/Include/core_cm7.h` |
| `stm32h7xx_hal_driver` | ST `v1.11.6` | `Inc/stm32h7xx_ll_gpio.h` |
| `rtt` | Branch padrão do SEGGER RTT, sem revisão fixa | `RTT/SEGGER_RTT.c` |

## O que entra no executável

[stm32ll.cmake](stm32ll.cmake) seleciona as definições de registradores
do CMSIS e as funções inline da camada LL da ST. [board_ll.h](board_ll.h)
reúne os cabeçalhos; [board.cmake](../board.cmake) define `STM32H753xx`
e `RTT_USE_ASM=0`. O executável não inclui os arquivos `.c` da HAL do
Cube nem as rotinas `HAL_*`. [board_init.c](../board_init.c) configura
os clocks. Controladores sem cobertura da LL, como o [FDCAN](../drivers/can/src/server.c),
usam diretamente as definições do CMSIS.

[rtt.cmake](rtt.cmake) compila `SEGGER_RTT.c`. A [configuração local](SEGGER_RTT_Conf.h)
reserva 4096 bytes no sentido placa-host e 64 bytes no sentido inverso.
Esse é o canal do console, independente da USART1. Se a configuração
parar por falta de arquivo, confira a tabela e a revisão instalada antes
de recompilar. Para o benchmark, o LVGL fica em `ulmk_apps/deps/lvgl`;
este script não o instala.

A seguir: [Compile a primeira imagem da Linum](../README.pt-BR.md).
