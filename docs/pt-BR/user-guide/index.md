# Inclua um periférico: envie um quadro e confira a resposta

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/user-guide/index.md)

Continue no terminal do [primeiro boot](../getting-started/index.md). O
temporizador e o console já funcionam. Agora troque só o componente raiz
e observe os dados que voltam do controlador CAN. Execute apenas o comando
**do seu kit**. Cada captura grava novamente o alvo.

## TC275: compare os bytes

A [demo](../../../tc275_lite/components/board_can_loopback/src/root_thread.c)
usa loopback interno a 500 kbit/s. A cada 200 ms, envia o identificador
`0x321` e oito bytes. Os quatro primeiros formam um contador em little-endian;
os quatro últimos permanecem `CA FE BA BE`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=0x321' 15
```

![Captura do console do TC275: linhas sucessivas de transmissão e recepção CAN mostram o mesmo identificador e os mesmos bytes](../../assets/animations/board-console.gif)

[Transcrição](../../assets/animations/board-console.txt) · Trecho real com pausas editadas.

Compare cada `tx` com o `rx` correspondente e confira se o contador avança
no par seguinte. A expressão só verifica o identificador recebido. Este
experimento não valida o cabo, a terminação nem outro nó no barramento externo.

## P4: deixe a comparação por conta da demo

O [autoteste do TWAI0](../../../esp32p4_ev_function/components/board_can_loopback/src/root_thread.c)
confere o resultado do envio, o ID `0x100`, o tamanho e os oito bytes de
`1` a `8` uma vez por segundo. Procure o resultado final: mesmo uma tentativa
que falha imprime `rx id=`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=0x100 len=8 PASS' 15
```

## Linum: conecte dois controladores

Apesar do nome, [esta demo](../../../witte_linum/components/board_can_loopback/src/root_thread.c)
passa `0` nas flags dos dois controladores. O [driver](../../../witte_linum/drivers/can/src/server.c)
só ativa o loopback interno com `CAN_FLAG_LOOPBACK`. Ligue FDCAN1 e FDCAN2
por um barramento de bancada a 500 kbit/s, com terminação adequada e isolado
de equipamentos em operação. Espere `tx id=123` seguido de `rx id=123`.

```bash
build_demo board_can_loopback && "$CAP" "$ELF" 'rx id=123' 5
```

Sem barramento? Leia a identificação da flash da placa. `TC OK` indica que
a transferência terminou, não que o fabricante foi reconhecido.

```bash
build_demo board_qspi_jedec && "$CAP" "$ELF" 'QSPI: PASS' 5
```

## Inclua a operação na sua thread raiz

1. Parta do componente `board_blinky` da placa. Mantenha um único registro
   `ROOT_THREAD` como [este](../../../tc275_lite/components/board_can_loopback/CMakeLists.txt).
   Habilitar as duas demos daria à imagem dois pontos de entrada.
2. Em `ulmk_root_thread`, chame `board_services_init(info)` uma vez e
   inicialize ali o controlador adicional. Use o `can.h` **da placa**:
   [TC275](../../../tc275_lite/drivers/can/include/can.h),
   [P4](../../../esp32p4_ev_function/drivers/can/include/can.h) ou
   [Linum](../../../witte_linum/drivers/can/include/can.h). Verifique se
   o retorno é `ULMK_TID_INVALID` antes de chamar o driver.
3. Envie, confira o retorno, receba e compare os dados. Informe erros via
   `board_console_*`. Use `board_timer_sleep_us()` entre as iterações.
   Se a recepção bloquear, a espera da próxima iteração ainda nem começou.

## Quando a aplicação precisa rodar em outras placas

Para ter uma interface independente da placa, registre um dispositivo e abra
seu caminho. A [variante do TC275](../../../tc275_lite/components/board_can_loopback_dm/src/root_thread.c)
registra `/dev/can0`. Na [Linum](../../../witte_linum/board_devices.c)
e no [P4](../../../esp32p4_ev_function/board_devices.c), os exemplos comuns
são de tela e entrada, não de CAN. Com o painel conectado, experimente as
duas aplicações de `ulmk_apps` em imagens separadas:

```bash
build_demo display_hello && "$CAP" "$ELF" 'display_hello: PASS' 10
build_demo display_touch && "$CAP" "$ELF" 'press' 15
```

Primeiro procure uma tela azul. Na segunda execução, toque no painel durante
a captura. `display_touch: ready` indica apenas que `/dev/input0` abriu;
para aparecer `press`, é preciso um evento de entrada.

A seguir: [Implemente uma chamada de driver](../developer-guide/index.md).
