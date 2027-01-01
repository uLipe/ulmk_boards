# Primeiro boot: faça uma luz piscar

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/getting-started/index.md)

Use `board_blinky` para distinguir a geração do ELF, o boot e a execução
periódica. Dá para compilar sem o kit. Só o comando de captura grava o firmware.

## Prepare a compilação sem placa

Use Bash, Python 3, Git e Docker no host. Coloque `ulmk`, `ulmk_boards`
e `ulmk_userspace_drivers` lado a lado. Acrescente `ulmk_apps` só para os
exemplos gráficos e de silício dos próximos capítulos. Execute os comandos
a partir de **`ulmk/`** no mesmo terminal. A primeira chamada a `tools/dev.py`
cria a imagem `ulipe-microkernel:dev` se ela faltar. Reserve acesso à rede
para essa etapa e para baixar as dependências dos fabricantes.

Escolha **um** dos kits abaixo para o blinky. Se preferir
[escrever uma aplicação para as duas placas](../user-guide/index.md),
instale os dois conjuntos de dependências. Se necessário, execute
`python3 tools/dev.py` e digite `exit` no contêiner para preparar a
imagem antes de compilar sem rede. Ainda não precisa do depurador nem
das ferramentas de gravação.

### TC275 Lite

Instale a [iLLD para TC27D](../../../tc275_lite/deps/README.pt-BR.md) e
volte a `ulmk/`. Troque a porta serial do exemplo antes da captura.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
EXPECT='TC275 Lite blinky|Type help'
```

### Witte Linum

Confira os [destinos de CMSIS, LL e RTT](../../../witte_linum/deps/README.pt-BR.md)
antes de baixar os pacotes. O console usa o canal 0 do RTT, não a USART1.

```bash
BOARD=../ulmk_boards/witte_linum
ELF=../build/ulipe-arm-witte_linum/ulmk
CAP=$BOARD/scripts/hil-rtt-capture.sh
EXPECT='Witte-Linum blinky'
"$BOARD/deps/fetch.sh"
```

## Compile antes de gravar

```bash
build_demo() {
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$1"
}
build_demo board_blinky
```

`--no-components` ignora a seleção salva; `--component` escolhe uma thread
raiz e inclui as dependências declaradas. `--clean` substitui o diretório
da placa em `../build/`. Confira `ROOT_THREAD: board_blinky`, código de
saída zero e o ELF em `$ELF`. Em caso de falha, pare e confira se o
repositório de drivers é vizinho e se os headers do fabricante estão
no lugar. Mantenha o terminal para o próximo capítulo.

## Grave e observe

O comando abaixo **substitui o firmware** no alvo conectado. Confira o
depurador, a placa e a porta, guarde o firmware que quiser preservar e feche
os outros monitores. O próprio script de captura faz a gravação. Prepare
apenas o kit escolhido:

- **TC275:** siga o [guia do kit](../../../tc275_lite/README.pt-BR.md)
  para preparar o OpenOCD com os patches e o TAS. Instale o pySerial,
  identifique a UART USB (115200 8N1) e confira `ULMK_HIL_SERIAL`.
  A captura recusa UART ocupada ou uma sessão ativa de OpenOCD.
- **Linum:** conecte um [J-Link via SWD](../../../witte_linum/jlink/README.pt-BR.md).
  Instale as ferramentas do J-Link, `arm-none-eabi-objcopy` e `arm-none-eabi-nm`.

```bash
"$CAP" "$ELF" "$EXPECT" 5
```

No TC275, a janela de cinco segundos da UART começa após a gravação e a
partida. Procure `TC275 Lite blinky` e os dois LEDs alternando a cada
100 ms. Na Linum, o script espera cinco segundos antes de ler a memória do
console. Procure `Witte-Linum blinky` e o LD1 verde mudando de estado a cada
100 ms. Uma mensagem inicial não prova que a thread volta a acordar periodicamente.

## Se nada acontecer

Zero bytes é falha. Distinga erro de gravação de captura vazia. Confira a alimentação
e o depurador selecionado. Se a gravação deu certo, verifique o canal do
console. Se perdeu uma mensagem única, reinicie a placa com o monitor já
aberto. Na Linum, use o ELF correspondente com símbolos, sem terminal serial.

## Troque a aplicação

Mantenha a placa e troque apenas o componente:

```bash
build_demo board_can_loopback
```

Confira `ROOT_THREAD: board_can_loopback`. Isso substitui `$ELF` no host,
mas o blinky continua rodando na placa. Não reutilize o `$EXPECT` dele.
O [guia de CAN](../user-guide/index.md) mostra como escrever seu cliente
e como [capturar as demos fornecidas](../user-guide/index.md#confira-as-demos-fornecidas)
com as conexões e expressões adequadas.
