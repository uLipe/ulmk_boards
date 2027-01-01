# Port AMP do TC275 Lite

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Lite Kit](../README.pt-BR.md) · [Verificações em silício](../scripts/README.pt-BR.md)

Este diretório fornece o suporte físico à partida a frio da CPU2 fora do
escalonador do host. O projeto de compilação, as aplicações, os benchmarks
e as verificações de imagem ficam em `ulmk_assymetric/tests/tc275/`.
Monte `ulmk_userspace_drivers` para o serviço GPSR e as dependências do console.
Consulte `ulmk_assymetric/docs/tc275.pt-BR.md` para as montagens do
contêiner, os comandos de compilação e a validação pela UART. Grave **só**
`build/tc275/<perfil>/host.elf`; ele incorpora a imagem da CPU2.

## Boot e recursos

- `amp.cmake` configura a topologia para um
  remoto `bare` ou `ulmk`. `board.cmake`, `resources.dtsi`
  e o fragmento do linker descrevem o host.
- Na sondagem dos recursos, `board_init.c` chama o hook
  forte `tc275_amp_start` de `boot.c` antes de criar a thread raiz.
  Ele verifica a CPU2 e as fontes de interrupção, inicializa o ECC da RAM
  local, carrega o ELF incorporado, roteia as interrupções e inicia a CPU2.
- `transport.c` e `tc275_amp.h` ligam o anel
  compartilhado da DSPR2 ao GPSR: GPSR21
  sinaliza a CPU2 e GPSR01 sinaliza a CPU0. `clock.c` usa o STM2
  para temporização, não para sinalizar mensagens.

## Kernel independente na CPU2

`DUAL-UP` executa o eco mínimo pelo proxy da aplicação. `DUAL-BENCH` mede
IPC, eco direto e RPC sem esse proxy. A CPU1 fica parada: a CPU0 usa STM0
e a CPU2 precisa de STM1 para seu tick. Só os perfis bare-metal (`UP`,
`SMP2`) transmitem PCM.

![DUAL-UP: a CPU0 publica na DSPR2, sinaliza a CPU2 via GPSR21 e recebe aviso via GPSR01](../../docs/assets/diagrams/dual.pt-BR.png)

[Fonte draw.io](../../docs/assets/diagrams/dual.pt-BR.drawio)

`remote/board.cmake` seleciona a CPU2 física como CPU0 lógica. A configuração,
o inventário e o mapa do linker reservam a PSPR2 para código e a
DSPR2 global em `0x50008000` para dados privados e CSAs. `local_init.c`
define um `ulmk_board_init` forte que desabilita apenas o watchdog local.
As duas imagens compilam `board_cpu.c` para as operações
locais de watchdog e EndInit. Nenhuma usa `--wrap` nem extrai objetos.

## Referência

- [`amp.cmake`](amp.cmake)
- [`topology.dts.in`](topology.dts.in) — topologia
- [`board.cmake`](board.cmake)
- [`resources.dtsi`](resources.dtsi)
- [`kernel_text.ld.in`](kernel_text.ld.in) — fragmento do linker
- [`board_init.c`](../board_init.c)
- [`boot.c`](boot.c)
- [`transport.c`](transport.c)
- [`tc275_amp.h`](tc275_amp.h)
- [`drivers/gpsr/include/gpsr.h`](../drivers/gpsr/include/gpsr.h) — GPSR
- [`clock.c`](clock.c)
- [`remote/board.cmake`](remote/board.cmake)
- [`remote/board_config.h`](remote/board_config.h) — configuração
- [`remote/dts/board.dts`](remote/dts/board.dts) — inventário
- [`remote/memory.ld`](remote/memory.ld) — mapa do linker
- [`remote/local_init.c`](remote/local_init.c) — local_init.c
- [`board_cpu.c`](../board_cpu.c)
