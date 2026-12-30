# Primeiro boot: faça uma luz piscar

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/getting-started/index.md)

Use `board_blinky` para responder a três perguntas: a compilação gerou a
imagem? O processador iniciou? Uma ação temporizada se repete? O sucesso
da gravação só confirma que o gravador conseguiu escrever a imagem.

## Prepare uma bancada

Coloque `ulmk`, `ulmk_boards` e `ulmk_userspace_drivers` lado a lado.
Acrescente `ulmk_apps` para os
exemplos gráficos e de silício dos próximos capítulos. Execute os exemplos
em Bash a partir de **`ulmk/`**. Python 3 e Docker geram a imagem na pasta
vizinha `build/`. A gravação e a captura rodam no host. Prepare **uma**
das opções a seguir no mesmo terminal.

### TC275 Lite

Siga o [guia do kit](../../../tc275_lite/README.pt-BR.md) para preparar a iLLD,
o OpenOCD com os patches e o TAS. Identifique a serial USB do kit e troque
a porta do exemplo. Reserve o kit e feche os outros clientes. O script de
captura recusa OpenOCD ativo ou UART ocupada. Capturar zero bytes é falha.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
EXPECT='TC275 Lite blinky|Type help'
```

### Witte Linum

Conecte um [J-Link via SWD](../../../witte_linum/jlink/README.pt-BR.md).
Instale no host os utilitários binários Arm e as ferramentas do J-Link.
Confira os [destinos das dependências](../../../witte_linum/deps/README.pt-BR.md)
antes de baixá-las.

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
de build da placa. Confira se a compilação terminou com sucesso e se o
caminho gerado confere com `$ELF`. Mantenha o terminal para o próximo capítulo.

## Grave e observe

O comando abaixo **substitui o firmware** no alvo conectado. Confira o
depurador, a placa e a porta, guarde o firmware que quiser preservar e feche
os outros monitores. O próprio script de captura faz a gravação.

```bash
"$CAP" "$ELF" "$EXPECT" 5
```

No TC275, a captura começa após a gravação e a partida. Confira a alternância
dos LEDs. Na Linum, o script espera cinco segundos antes de ler a memória do
console; observe o LD1 verde. Uma mensagem inicial não prova que a thread
volta a acordar periodicamente.

## Se nada acontecer

Distinga falha de gravação de captura vazia. Confira primeiro a alimentação
e o depurador selecionado. Se a gravação deu certo, verifique o canal do
console. Se perdeu uma mensagem única, reinicie a placa com o monitor já
aberto. Na Linum, use o ELF correspondente com símbolos, sem terminal serial.

A seguir: [Envie um quadro e confira a resposta](../user-guide/index.md).
