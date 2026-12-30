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

## Linum: conecte dois controladores

Apesar do nome, [esta demo](../../../witte_linum/components/board_can_loopback/src/root_thread.c)
usa dois controladores: `/dev/can0` transmite e `/dev/can1` recebe.
O [DTS](../../../witte_linum/dts/board.dts) seleciona a via externa. Ligue FDCAN1 e FDCAN2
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
2. Adicione `REQUIRES ulmk_userspace_drivers` e defina o perfil da imagem.
   No TC275, `set_property(GLOBAL PROPERTY ULMK_DEVICES_board_can_loopback can0)`
   seleciona `can0` em `/ulmk-devices` no [DTS](../../../tc275_lite/dts/board.dts).
   Substitua `board_can_loopback` pelo nome do seu componente.
3. Confira `ulmk_device_manager_init(info)` uma vez em `ulmk_root_thread`.
   Cada cliente abre seu próprio `ulmk_dev_t` com `ulmk_device_open("/dev/can0", &dev)`.
   Para PURE, a busca usa o registro estático sem IPC. Verifique `ULMK_OK`
   antes de usar `<ulmk/can.h>` para chamar o servidor diretamente.
4. Envie, confira o retorno, receba e compare os dados. Informe erros via
   `board_console_*`. Use `board_timer_sleep_us()` entre as iterações.
   Se a recepção bloquear, a espera da próxima iteração ainda nem começou.

## Leve o cliente a outra placa

Compare os perfis. Ambas as placas usam `compatible = "ulmk,can"`, mas o
[perfil da Linum](../../../witte_linum/components/board_can_loopback/CMakeLists.txt)
seleciona `can0 can1` em vez da instância única da
[demo do TC275](../../../tc275_lite/components/README.pt-BR.md). Deixe a
configuração do controlador no BSP e o formato da mensagem no cliente.

**Só na Linum**, experimente estas aplicações de `ulmk_apps` em imagens
separadas. A primeira abre `/dev/screen0`; a segunda só precisa de
`/dev/input0` e suas dependências.

```bash
build_demo display_hello && "$CAP" "$ELF" 'display_hello: PASS' 10
build_demo display_touch && "$CAP" "$ELF" 'press' 15
```

Primeiro procure uma tela azul. Na segunda execução, toque no painel durante
a captura. `display_touch: ready` indica a partida; para ver `press`,
é preciso um evento de entrada.

A seguir: [Implemente uma chamada de driver](../developer-guide/index.md).
