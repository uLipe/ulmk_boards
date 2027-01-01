# Manutenção dos patches do TC275 Lite para aurix-openocd

[![Read this documentation in English](../../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../../README.pt-BR.md) · [TC275 Lite](../../README.pt-BR.md) · [Tutorial do host](../../scripts/README-openocd.pt-BR.md) · [Seleção de alvos](../README.pt-BR.md)

## Entender a versão de referência

O instalador acompanha a branch
`aurix_support` de [go2sh/aurix-openocd](https://github.com/go2sh/aurix-openocd).
A série foi testada sobre **`4fbdce8`**. Um checkout novo
da branch pode não corresponder a essa revisão.

| Ordem de aplicação | O que preservar em uma atualização |
|---|---|
| `0001` | Página e burst `0x7A` na PFlash TC2xx, cargas WR64 no buffer de montagem, entrada de página separada da carga e verificação de `HF_BUSY` após cada bloco. |
| `0002` | Registradores TC2xx no GDB, breakpoints de hardware e execução passo a passo via `aurix_step`. |
| `0003` | Seleção do único alvo TAS disponível como alternativa, WR64 em PL0, um `send()` por PL0 e divisão da fila em `pl0_max_rw`. |

## Recompilar e exportar alterações

Em `ulmk_boards/tc275_lite`, com os diretórios de fonte e compilação
configurados pelo instalador, confira o trabalho local antes de alterar o clone:

```bash
source ~/.local/aurix/env.sh
SRC="$ULMK_AURIX_PREFIX/src/aurix-openocd"
BLD="$ULMK_AURIX_PREFIX/build/aurix-openocd"
git -C "$SRC" rev-parse --short HEAD
git -C "$SRC" status --short
```

Para uma árvore limpa e compatível, execute `openocd/patches/apply.sh "$SRC"`.
`apply.sh` usa `patch -p1` na ordem da série. **Uma simulação
que falha também imprime `skip (already applied)`**. Confira as três
alterações em `git -C "$SRC" diff HEAD` antes de recompilar. Não sobreponha
novos patches a uma série anterior sem comparar os dois conjuntos.

```bash
make -C "$BLD" -j"$(nproc)" && make -C "$BLD" install
```

Para trazer as edições de volta ao BSP, mantenha a série completa como
diferenças locais em relação ao `HEAD` de origem desejado. Só então execute
`scripts/regen-openocd-patches.sh "$SRC"`. O exportador
sobrescreve os três diffs e as cópias de `aurix.c`, `aurix.h` e `tc3xx.c`
em `overlays/`. Confira cada saída: mudanças já incluídas em commits do
clone não aparecem em `git diff HEAD`. O instalador usa os diffs, não as cópias.

## Verificar separadamente desempenho e reset autônomo

| Modo de gravação, cerca de 55 KiB | Tempo | Botão / PORST |
|---|---:|---|
| Somente página (`0xAA`) | ~32–40 s | Funcionou |
| Burst `0x7A`, entrada separada, consulta de estado e agrupamento TAS | **Meta** ~18–25 s | Deve continuar funcionando |
| Entrada e carga juntas, sem consulta ou sem reset final | ~15 s | Falhou |

Um burst de 256 bytes usa 37 operações. Dividir a sequência combinada
em 32 operações corrompeu BMHD0 no kit. Preserve a separação e a consulta
de ocupação. `flash.sh` termina com `reset run`
real para limpar o estado persistente de parada e depuração (HARR/OEN);
só liberar sem reset não equivale a isso. Sem OCDS, o watchdog roda antes
da configuração das CSAs, daí a necessidade de `board_wdt_early.S`.

Em um kit dedicado execute as [verificações de boot e passo a passo](../../scripts/README.pt-BR.md),
grave normalmente, desconecte o OpenOCD e confira o boot pelo botão e
ao religar a alimentação. Preserve [evidências do reset](../README.pt-BR.md#preservar-uma-falha-de-boot-autônomo)
antes de reconectar.

## Referência

- [`scripts/install-host-tools.sh`](../../scripts/install-host-tools.sh) — instalador
- [`series`](series) — série
- [`0001-flash-nor-tc27x-tc2xx-support.patch`](0001-flash-nor-tc27x-tc2xx-support.patch) — 0001
- [`0002-target-aurix-tc2xx-debug-step.patch`](0002-target-aurix-tc2xx-debug-step.patch) — 0002
- [`0003-jtag-tas-client-sole-target.patch`](0003-jtag-tas-client-sole-target.patch) — 0003
- [`apply.sh`](apply.sh)
- [`scripts/regen-openocd-patches.sh`](../../scripts/regen-openocd-patches.sh) — exportador
- [`scripts/flash.sh`](../../scripts/flash.sh) — flash.sh
- [`board_wdt_early.S`](../../board_wdt_early.S)
