# Witte Linum: do LED piscando à tela em funcionamento

[![Read this documentation in English](../docs/assets/icons/en.svg)](README.md)

A Witte Technology Linum tem um Cortex-M7 a 480 MHz. Comece pelo LD1
verde e pelo console que você pode ler pelo depurador. Antes de tentar
desenhar na tela, confira se a thread raiz recebeu a memória externa.

## Prepare a bancada

Mantenha `ulmk`, `ulmk_boards` e `ulmk_userspace_drivers` lado a lado.
Acrescente `ulmk_apps` para os
casos gráficos e de silício. Use Python 3 e Docker para o build. Estas são
instruções de bancada; a validação física da migração está pendente.
No host, conecte o [J-Link via SWD](jlink/README.pt-BR.md)
e instale as ferramentas da SEGGER, `arm-none-eabi-objcopy` e
`arm-none-eabi-nm`. O console usa **RTT no canal 0**, não a USART1.
Confira a [preparação das dependências](deps/README.pt-BR.md) antes de
baixar os cabeçalhos e o RTT.

Execute estes comandos em Bash a partir de **`ulmk/`**:

```bash
BOARD=../ulmk_boards/witte_linum
ELF=../build/ulipe-arm-witte_linum/ulmk
CAP=$BOARD/scripts/hil-rtt-capture.sh
"$BOARD/deps/fetch.sh"
```

## Compile e observe a primeira imagem

```bash
build_linum() {
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$1"
}
build_linum board_blinky
```

Pare se a compilação falhar. O próximo comando **substitui o firmware** em
`0x08000000`, confere a gravação, inicia o alvo e captura o console.
Confira o depurador e guarde o que precisar antes de prosseguir.

```bash
"$CAP" "$ELF" 'Witte-Linum blinky' 3
```

Espere `status LED = green LD1 (GPIOG2), 100 ms` e uma luz alternando
de estado a cada 100 ms. O último argumento é o **tempo de espera**:
o script de captura reinicia a CPU, deixa
o programa rodar por três segundos e então lê o buffer RTT. Ele não procura
o padrão em tempo real. Para só gravar, use `flash.sh`
no lugar da captura; o padrão é J-Link e `ULMK_PROBE=stlink` seleciona OpenOCD.

## Verifique a memória antes de desenhar

```bash
build_linum board_sdram_smoke && "$CAP" "$ELF" 'SDRAM: PASS' 3
```

A partida inicializa o controlador de memória externa e
confere duas palavras em `0xC0000000`. Só publica o banco de 8 MiB se a
verificação passar. O componente de diagnóstico
distingue três falhas:

| Sufixo após `SDRAM: FAIL` no RTT | O que conferir primeiro |
|---|---|
| `(early probe)` | Marcador da partida, tipo, base e tamanho do descritor |
| `(mmap)` | Permissão para mapear memória compartilhada, tamanho e endereço devolvido |
| `(probe)` | Verificação de disponibilidade após o mapeamento |

`SDRAM: PASS` confirma a partida, não testa toda a memória. Com o painel
conectado, experimente as aplicações gráficas de `ulmk_apps` separadamente:

```bash
build_linum display_hello && "$CAP" "$ELF" 'display_hello: PASS' 5
build_linum display_touch && "$CAP" "$ELF" 'press' 10
```

A primeira abre `/dev/screen0` para exibir um quadro azul. A segunda
abre `/dev/input0` sem tela nem luz de fundo; toque no painel e solte
para ver `press` e `release`. Para
o benchmark do LVGL 9.5 em modo DIRECT com dois buffers, inicialize o
submódulo de **aplicações**:

```bash
git -C ../ulmk_apps submodule update --init deps/lvgl
build_linum lvgl_benchmark && "$CAP" "$ELF" 'lvgl benchmark' 5
```

Isso só verifica a partida. Use um cliente RTT em tempo real para acompanhar
as cenas até `lvgl bench DONE scenes=`.

## Verifique um periférico por vez

Recompile para cada linha: `build_linum NOME` substitui o mesmo ELF.
Confira o efeito físico além do log; a mensagem de abertura do PWM não
comprova a forma de onda.

| Componente | Evidência |
|---|---|
| `board_adc_scan` | De `ch0=` a `ch9=` a cada 500 ms |
| `board_pwm_backlight` | `PWM backlight` e variação gradual de brilho com portadora de 1 kHz |
| `board_pwm_buzzer` | `PWM buzzer` e tom de 2 kHz alternando entre som e silêncio a cada 250 ms |
| `board_can_loopback` | `tx id=123` e depois `rx id=123` em um [barramento de bancada conectado](../docs/pt-BR/user-guide/index.md) |
| `board_qspi_jedec` | `QSPI JEDEC:` e `QSPI: PASS`; só `TC OK` indica ID não reconhecido |
| `board_touch_xy` | `waiting for touch...` e, ao tocar, `touch x=` |

```bash
build_linum board_qspi_jedec && "$CAP" "$ELF" 'QSPI: PASS' 5
build_linum board_touch_xy && "$CAP" "$ELF" 'touch x=' 10
```

## Rode um caso em silício ou recupere o console

Os scripts de silício usam RTT e o componente correspondente
de `ulmk_apps`. A placa tem um único núcleo; não passe `--enable-smp`.

```bash
build_linum silicon_e2e && "$BOARD/scripts/hil-silicon-e2e.sh" "$ELF"
build_linum silicon_device_manager &&
    "$BOARD/scripts/hil-silicon-device-manager.sh" "$ELF"
```

`silicon_device_manager` exercita o protocolo genérico opcional com servidores simulados,
sem os drivers do painel. Use os exemplos gráficos para testar o hardware real.

Se LD1 piscar mas o RTT vier vazio, feche outros clientes do depurador,
confira se o símbolo `_SEGGER_RTT` corresponde à imagem gravada e repita a
captura curta de `board_blinky`. Se a placa não iniciar mais, consulte o
[guia de depuração e recuperação](jlink/README.pt-BR.md).

A seguir: [Drivers, ligações e memória](drivers/README.pt-BR.md) · [Todas as placas](../README.pt-BR.md).

## Referência

- [`scripts/hil-rtt-capture.sh`](scripts/hil-rtt-capture.sh) — script de captura
- [`scripts/flash.sh`](scripts/flash.sh) — flash.sh
- [`board_init.c`](board_init.c) — partida
- [`components/board_sdram_smoke/src/root_thread.c`](components/board_sdram_smoke/src/root_thread.c) — componente de diagnóstico
- [`board_sdram.c`](board_sdram.c) — Verificação de disponibilidade
- [`components`](components/) — Componente
- [`scripts`](scripts/) — scripts de silício
