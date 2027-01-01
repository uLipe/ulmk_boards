# OpenOCD no TC275 Lite: selecionar núcleos e preservar a causa de reset

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto](../README.pt-BR.md) · [Tutorial do host](../scripts/README-openocd.pt-BR.md) · [Série de patches](patches/README.pt-BR.md)

## Escolher uma tabela de alvos

O firmware decide quais CPUs executam. A configuração do OpenOCD decide
quais delas o depurador examina. Ler um log de RAM compartilhada pela CPU0
não exige consultar todos os núcleos de uma imagem SMP.

| Configuração | Quando usar |
|---|---|
| `tc275_lite_hil.cfg` | Somente CPU0. Usada por `flash.sh`, pelo `debug.sh` padrão e pelo HIL com log em RAM, inclusive o smoke SMP. |
| `tc275_lite_hil_smp.cfg` | CPU0 mais CPU1 e CPU2 com `-defer-examine`. Use quando precisar de um núcleo secundário. O script de smoke aceita a opção explícita `ULMK_HIL_OCD_CFG_SMP`. |
| `tc275_lite.cfg` | Os três alvos via `tc27x.cfg`, sem adiar o exame. |
| `tc275_lite_hotattach.cfg` | Leitura após uma falha sem acionar `/PORST`. Nunca use para gravar. |

A interface TAS com patches usa uma conexão com IDs distintos por núcleo.
O banco `pflash0` pertence à CPU0: 4 MiB em `0x80000000`. Os breakpoints
precisam ser de hardware porque o GDB não pode substituir instruções na PFlash.

## Examinar um núcleo secundário

Use uma [sessão TAS](../scripts/README-openocd.pt-BR.md) exclusiva, sem
`debug.sh` em execução. No host, em `ulmk_boards/tc275_lite`:

```bash
source ~/.local/aurix/env.sh
"$ULMK_AURIX_PREFIX/bin/openocd" \
  -s "$ULMK_AURIX_PREFIX/share/openocd/scripts" \
  -s "$PWD/openocd" -f "$PWD/openocd/tc275_lite_hil_smp.cfg"
```

A conexão normal pode reiniciar o kit. No GDB, conecte-se à porta
informada pelo OpenOCD e use o monitor para selecionar um alvo:

```gdb
monitor targets tc27x.cpu1
monitor halt
monitor targets
```

Para a CPU2, substitua por `tc27x.cpu2`. Parar um núcleo pode bloquear
os pares de IPC. Retome a execução do alvo antes de desconectar. Para
ler registradores pela CPU0, o espelho de CSFRs da CPU1 fica em
`0xF883FExx` e o da CPU2 em `0xF885FExx` (CORE_ID, PCXI, FCX, ICR).
`ULMK_OCD_CFG` altera o arquivo de alvos de `debug.sh`, mas a rotina de
saída `ulmk_release_run` só existe na configuração HIL da CPU0.

## Preservar uma falha de boot autônomo

Se ESR0 ficar vermelho após reset pelo botão ou pela alimentação,
**não reinicie de novo nem conecte com a configuração padrão**. No
mesmo diretório da placa, execute scripts/hil-reset-cause.sh
com o TAS disponível. O script conecta sem reset, lê o PC da CPU0 pelo
espelho em `0xF881FE08` e coleta o estado do reset e da SMU. Uma conexão
normal com `connect_assert_srst` pode apagar as evidências. Guarde a
captura com o ELF antes de voltar às [verificações de boot](../scripts/README.pt-BR.md).

## Referência

- [`tc275_lite_hil.cfg`](tc275_lite_hil.cfg)
- [`scripts/hil-silicon-smp-smoke.sh`](../scripts/hil-silicon-smp-smoke.sh) — smoke SMP
- [`tc275_lite_hil_smp.cfg`](tc275_lite_hil_smp.cfg)
- [`tc275_lite.cfg`](tc275_lite.cfg)
- [`target/infineon/tc27x.cfg`](target/infineon/tc27x.cfg) — tc27x.cfg
- [`tc275_lite_hotattach.cfg`](tc275_lite_hotattach.cfg)
- [`scripts/hil-reset-cause.sh`](../scripts/hil-reset-cause.sh)
