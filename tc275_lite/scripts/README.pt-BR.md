# Verificações em hardware no TC275 Lite: UART, logs em RAM e benchmarks

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto](../README.pt-BR.md) · [Ferramentas do host](README-openocd.pt-BR.md) · [Tutorial de CAN](../../docs/pt-BR/user-guide/index.md)

## Escolher a evidência necessária

| Pergunta | Procedimento |
|---|---|
| A suíte completa em silício passa? | Execute o inventário UP/SMP abaixo. Ele verifica a **UART**, não o JTAG. |
| Uma imagem chegou à raiz e imprimiu o resultado? | Use o script de boot ou de log em RAM com o ELF correspondente. |
| O periférico funcionou? | Capture o componente da placa e confira o resultado físico. A mensagem inicial só confirma a partida. |
| A latência mudou? | Compare capturas de release, separadas do smoke `silicon_wcet`. |

Use os checkouts vizinhos `ulmk`, `ulmk_apps`, `ulmk_boards` e `ulmk_userspace_drivers`, a imagem
de desenvolvimento do ulmk, [iLLD](../deps/README.pt-BR.md) e [TAS](README-openocd.pt-BR.md).
As capturas UART exigem Python 3 com pySerial no host. Tenha `fuser`,
`flock` e `pgrep` disponíveis. Execute os comandos no host, em **`ulmk`**.

**Exceto pela listagem do inventário e pelo relatório offline, considere
que estes procedimentos podem substituir a aplicação na PFlash.** Reserve
um kit e uma sessão TAS. Feche OpenOCD e clientes da UART. Os scripts
recusam uma sessão ocupada e só encerram os filhos que criaram.
Identifique a VCOM do kit antes de definir o caminho
do exemplo, de preferência via `/dev/serial/by-id/`.

```bash
BOARD="$(realpath ../ulmk_boards/tc275_lite)"
ELF="$PWD/../build/ulipe-tricore-tc275_lite/ulmk"
export ULMK_HIL_SERIAL=/dev/ttyUSB1
```

## Executar o inventário completo em silício

```bash
"$BOARD/scripts/hil-silicon-regression.sh" --list
```

Isso confere o inventário de `ulmk_apps/silicon` sem compilar nem acessar
hardware. O script de regressão define a ordem
e inclui casos novos automaticamente. O conjunto de referência tem 15 casos
UP e 17 SMP. `silicon_smp_ipc` e `silicon_smp_smoke` só rodam em SMP.

Depois de conferir o inventário, inicie a execução real:

```bash
"$BOARD/scripts/hil-silicon-regression.sh"
```

Sem `ULMK_HIL_SERIAL`, o script pode selecionar automaticamente uma única
VCOM do Lite Kit. Ele bloqueia o diretório da placa para uso exclusivo,
confere se OpenOCD e UART estão livres, recompila cada componente do zero,
confere ELF e opções de modo/componente/WCET do CMake, grava e espera até
20 s por `<NOME_DO_COMPONENTE_EM_MAIÚSCULAS>: PASS` a 115200. Só `silicon_wcet`
habilita a instrumentação do roteador. Captura e gravação herdam o mesmo
lock até o fim da regressão. Saída `0`: todos passaram; `1`: casos com falha;
`2`: erro de ambiente ou inventário. **Exija aprovação completa antes das
[capturas AMP](../amp/README.pt-BR.md)**, que usam outras imagens.

## Isolar um caso

Use esta função nos próximos exemplos. Ela só compila. Mantenha o `&&`
para que uma falha na compilação não leve à gravação de um ELF antigo.

```bash
build_one() {
  local app=$1
  shift
  python3 tools/dev.py build --board "$BOARD" --clean \
    --no-components --component "$app" "$@"
}
build_one silicon_unit && "$BOARD/scripts/hil-silicon-unit.sh" "$ELF"
build_one silicon_smp_smoke --enable-smp &&
  "$BOARD/scripts/hil-silicon-smp-smoke.sh" "$ELF"
```

Os scripts individuais usam `g_ulmk_console_log` via JTAG. Por exemplo,
`silicon_unit` espera `SILICON_UNIT: PASS`. `hil-config.sh`
localiza os auxiliares do kernel (`ULMK_ROOT` permite mudar o caminho) e
define 3333 como porta padrão do GDB. Use um caminho absoluto para montar
o diretório do ELF no Docker.

| Foco | Scripts individuais |
|---|---|
| Breakpoint na raiz e console | `baseline`, `e2e`, `unit` |
| Permissões e falhas | `cap_neg`, `mem_grant`, `fault_policy` |
| Ciclo de vida de objetos | `pool_exhaust`, `destroy_waiters`, `kill_rendezvous` |
| IPC e interrupções | `ipc_pi`, `recv_or_notif_race`, `irq_stress` |
| Carga e serviços | `stress`, `wcet`, `device_manager`, `smp_smoke` |

`silicon_device_manager` usa o protocolo genérico opcional e servidores simulados
próprios em uma imagem separada. O resultado não valida periféricos nem a
integração de drivers no BSP.

Para `silicon_smp_ipc`, use a captura UART; não há script de log em RAM
equivalente. `silicon_mem_grant` confere as duas extremidades da LMU de
32 KiB, grants anônimos e rotações repetidas da MPU (`rotate_64`).
`silicon_cap_neg` verifica que um driver restrito a ASCLIN0 lê seus
registradores, mas não pode mapear nem receber P00 e sofre falha ao ler
P00.OUT após troca de contexto. Um leitor com o ID de P00 lê o mapeamento
concedido e sofre falha após revogação; em SMP ele roda na CPU1. Veja o
[mapa de recursos](../drivers/README.pt-BR.md#referência-de-hardware).

Na manutenção do depurador, `boot-check` grava e para
em `ulmk_root_thread`; `step-test` usa a mesma imagem
gravada para avançar passo a passo a partir de `ulmk_kern_main`:

```bash
build_one silicon_baseline && "$BOARD/scripts/hil-boot-check.sh" "$ELF" &&
  "$BOARD/scripts/hil-step-test.sh" "$ELF"
```

## Capturar componentes da placa

`hil-serial-capture.sh` já grava o ELF. A janela
da UART começa **depois** de `flash + start — done`. Zero bytes após
a liberação indica falha; confira porta, taxa e boot. Um padrão com `|`
aceita qualquer alternativa, então confira também o restante da saída.

```bash
CAP="$BOARD/scripts/hil-serial-capture.sh"
build_one board_can_loopback && "$CAP" "$ELF" 'rx id=0x321' 15
build_one board_adc_pot && "$CAP" "$ELF" 'pot raw=' 15
build_one board_pwm_led && "$CAP" "$ELF" 'PWM|fade|duty' 15
build_one board_blinky && "$BOARD/scripts/hil-board-blinky.sh" "$ELF"
build_one board_i2c_scanner && "$BOARD/scripts/hil-board-i2c-scanner.sh" "$ELF"
build_one board_irq_attach_blinky && "$BOARD/scripts/hil-board-irq-attach-blinky.sh" "$ELF"
build_one gpio_led_notify && "$BOARD/scripts/flash.sh" "$ELF"
```

O script do blinky verifica a mensagem de abertura
na RAM, não a resposta interativa a `status`. O `scanner`
aceita `found 0 device(s)` e permite 60 s. A verificação de attach
é exclusiva de UP. Pressione Button1 manualmente para GPIO. Após mudar
drivers ou clocks, repita os componentes compatíveis com `--enable-smp`.
Para os [três exemplos SMP](../components/README.pt-BR.md#um-kernel-em-três-núcleos):

```bash
build_one smp_can_demo --enable-smp && "$CAP" "$ELF" 'CPU1 decoded seq' 20
build_one smp_console_3cpu --enable-smp && "$CAP" "$ELF" 'on CPU0|on CPU1|on CPU2' 20
build_one smp_tps_pwm --enable-smp && "$CAP" "$ELF" 'CPU2 servo|CPU0 req|CPU1 req' 25
```

## Comparar a latência de syscalls em release

Com o `size` do GNU instalado, use um diretório novo por captura. Cada
execução com `--capture` grava **quatro** imagens do benchmark:
UP e SMP, cada modo com e sem instrumentação do roteador.

```bash
python3 tools/hil/syscall_bench.py ../build/tc275-baseline --capture
```

Repita com `../build/tc275-candidate` na revisão candidata. Guarde juntos
`benchmark.json`, `benchmark.md`, ELFs e logs de compilação e UART.
Gere a comparação offline, sem `--capture`:

```bash
python3 tools/hil/syscall_bench.py ../build/tc275-candidate \
  --baseline ../build/tc275-baseline/benchmark.json
```

CCNT mede o roteador instrumentado; STM0 mede o tempo do chamador, inclusive
bloqueios, em outra compilação. O par de leituras de referência não é
subtraído. Casos repetidos descartam uma amostra de aquecimento e mantêm
128. Três chamadas de configuração de IRQ consomem recursos e rodam uma
vez por boot: não há distribuição de cauda para elas. Máximos observados
não constituem limites de WCET.

## Referência

- [`hil-silicon-regression.sh`](hil-silicon-regression.sh) — script de regressão
- [`hil-config.sh`](hil-config.sh)
- [`hil-baseline-check.sh`](hil-baseline-check.sh) — baseline
- [`hil-silicon-e2e.sh`](hil-silicon-e2e.sh) — e2e
- [`hil-silicon-unit.sh`](hil-silicon-unit.sh) — unit
- [`hil-silicon-cap-neg.sh`](hil-silicon-cap-neg.sh) — cap_neg
- [`hil-silicon-mem-grant.sh`](hil-silicon-mem-grant.sh) — mem_grant
- [`hil-silicon-fault-policy.sh`](hil-silicon-fault-policy.sh) — fault_policy
- [`hil-silicon-pool-exhaust.sh`](hil-silicon-pool-exhaust.sh) — pool_exhaust
- [`hil-silicon-destroy-waiters.sh`](hil-silicon-destroy-waiters.sh) — destroy_waiters
- [`hil-silicon-kill-rendezvous.sh`](hil-silicon-kill-rendezvous.sh) — kill_rendezvous
- [`hil-silicon-ipc-pi.sh`](hil-silicon-ipc-pi.sh) — ipc_pi
- [`hil-silicon-recv-or-notif-race.sh`](hil-silicon-recv-or-notif-race.sh) — recv_or_notif_race
- [`hil-silicon-irq-stress.sh`](hil-silicon-irq-stress.sh) — irq_stress
- [`hil-silicon-stress.sh`](hil-silicon-stress.sh) — stress
- [`hil-silicon-wcet.sh`](hil-silicon-wcet.sh) — wcet
- [`hil-silicon-device-manager.sh`](hil-silicon-device-manager.sh) — device_manager
- [`hil-silicon-smp-smoke.sh`](hil-silicon-smp-smoke.sh) — smp_smoke
- [`hil-boot-check.sh`](hil-boot-check.sh) — boot-check
- [`hil-step-test.sh`](hil-step-test.sh) — step-test
- [`hil-serial-capture.sh`](hil-serial-capture.sh)
- [`hil-board-blinky.sh`](hil-board-blinky.sh) — script do blinky
- [`hil-board-i2c-scanner.sh`](hil-board-i2c-scanner.sh) — scanner
- [`hil-board-irq-attach-blinky.sh`](hil-board-irq-attach-blinky.sh) — verificação de attach
- [`components/syscall_bench/src/root_thread.c`](../components/syscall_bench/src/root_thread.c) — benchmark
