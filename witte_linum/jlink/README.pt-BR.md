# Linum com J-Link: gravação, depuração e recuperação

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

## Conecte e grave

Selecione `STM32H753ZI`, SWD a 4000 kHz. Confira alimentação, tensão de
referência, terra, SWDIO e SWCLK. Conecte o reset para recuperação.
Execute os comandos em `ulmk/` após [compilar com sucesso](../README.pt-BR.md).
Feche os programas que já usam o depurador. A gravação substitui a imagem
em `0x08000000`.

```bash
BOARD=../ulmk_boards/witte_linum
ELF=../build/ulipe-arm-witte_linum/ulmk
ULMK_PROBE=jlink "$BOARD/scripts/flash.sh" "$ELF"
```

`flash.sh` converte o ELF em um binário temporário,
grava, verifica, reinicia e libera o processador. Espere `flash + start — done`.
Ajustes: `ULMK_JLINK`, `ULMK_OBJCOPY`, `ULMK_FLASH_TIMEOUT` (60 s).
Outra opção é `ULMK_PROBE=stlink` com a configuração do OpenOCD.

## Depure e acompanhe o console

Inicie o servidor GDB no mesmo terminal:

```bash
ULMK_PROBE=jlink "$BOARD/scripts/debug.sh"
```

Em outro terminal, em `ulmk/`:

```bash
arm-none-eabi-gdb ../build/ulipe-arm-witte_linum/ulmk \
    -ex 'target remote :3333'
```

`ULMK_JLINK_GDB` seleciona o executável do servidor e `ULMK_GDB_PORT`
altera a porta; ajuste o comando do GDB de acordo. Execute `JLinkRTTClient`
em outro terminal para ler o canal 0. Se a CPU estiver parada, retome a
execução pelo GDB.

## Recupere uma captura sem saída

Encerre primeiro o servidor GDB e os clientes em tempo real. A
captura RTT exige `JLinkExe` no `PATH`,
mesmo que a gravação avulsa use outro depurador. O script localiza
`_SEGGER_RTT` com `arm-none-eabi-nm`, para o alvo brevemente para ler
o bloco de controle e os dados e procura o padrão com `grep -E`.
Não faça capturas simultâneas: os caminhos temporários são compartilhados.

- **Símbolo ausente:** use o ELF com símbolos da compilação exata gravada na placa.
- **Assinatura RTT ausente:** confira se a CPU chegou à partida do console.
  `ULMK_HIL_SKIP_FLASH=1` pula a gravação, mas a captura ainda reinicia o alvo.
- **Buffer vazio:** repita com espera curta e sem outro leitor.
  O buffer RTT tem capacidade limitada e pode descartar saída.
- **SWD desconecta após a CPU dormir:** a partida mantém
  a depuração do domínio D1 nos estados de baixo consumo. Confira a ligação
  de reset, reconecte com o alvo em reset pelas ferramentas do depurador se
  necessário e regrave uma imagem conhecida de `board_blinky`. Não comece
  o diagnóstico apagando toda a memória.

A seguir: [Confira a memória externa e a tela](../README.pt-BR.md).

## Referência

- [`scripts/flash.sh`](../scripts/flash.sh) — flash.sh
- [`openocd/witte_linum.cfg`](../openocd/witte_linum.cfg) — configuração do OpenOCD
- [`scripts/debug.sh`](../scripts/debug.sh) — servidor GDB
- [`scripts/hil-rtt-capture.sh`](../scripts/hil-rtt-capture.sh) — captura RTT
- [`board_console.c`](../board_console.c) — partida do console
- [`deps/SEGGER_RTT_Conf.h`](../deps/SEGGER_RTT_Conf.h) — buffer RTT
- [`board_init.c`](../board_init.c) — partida
