# Primeiro boot: faça uma luz piscar

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/getting-started/index.md)

Use `board_blinky` para responder a três perguntas: a compilação gerou a
imagem? O processador iniciou? Uma ação temporizada se repete? O sucesso
da gravação só confirma que o gravador conseguiu escrever a imagem.

## Prepare uma bancada

Coloque versões compatíveis de `ulmk`, `ulmk_apps` e `ulmk_boards` lado a
lado. Execute os exemplos em Bash a partir de **`ulmk/`**. O resultado fica
na pasta vizinha `build/`. Use Python 3 e Docker no TC275 ou na Linum; o P4
usa CMake, Ninja e as ferramentas da Espressif no host. A gravação e a
captura rodam no host. Prepare **uma** das opções abaixo no mesmo terminal.

### TC275 Lite

Siga o [guia do kit](../../../tc275_lite/README.pt-BR.md) para preparar a iLLD,
o OpenOCD com os patches e o TAS. Identifique a serial USB do kit e troque
a porta do exemplo. Reserve a sessão: o auxiliar de captura encerra processos
do OpenOCD e os que mantêm essa serial aberta.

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

### ESP32-P4 Function EV

Use a [ponte UART](../../../esp32p4_ev_function/README.pt-BR.md) e ajuste
o caminho do ESP-IDF e a porta. Confira o jumper do GPIO26 antes de procurar
alguma luz piscando.

```bash
BOARD=../ulmk_boards/esp32p4_ev_function
ELF=../build/ulipe-riscv-esp32p4_ev_function/ulmk
CAP=$BOARD/scripts/hil-serial-capture.sh
export IDF_PATH="$HOME/esp/esp-idf"
export ESP_IDF_PATH="$IDF_PATH"
source "$IDF_PATH/export.sh"
export ULMK_HIL_SERIAL=/dev/ttyUSB1
export ULMK_HIL_CONSOLE="$ULMK_HIL_SERIAL"
EXPECT='blinky LED off'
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
os outros monitores. No P4, o script também grava o bootloader e a tabela
de partições. O próprio script de captura faz a gravação.

```bash
"$CAP" "$ELF" "$EXPECT" 5
```

Nos kits com serial, a captura aguarda até cinco segundos após a gravação.
A Linum roda por cinco segundos antes da leitura da memória do console.
Observe os LEDs alternados no TC275, o LD1 verde na Linum ou as mensagens
`blinky LED on` e `blinky LED off` no P4. Uma mensagem de abertura confirma
que o sistema iniciou, mas não que a thread volta a acordar periodicamente.

## Se nada acontecer

Distinga falha de gravação de captura vazia. Confira primeiro a alimentação
e o depurador selecionado. Se a gravação deu certo, verifique o canal do
console. Se perdeu uma mensagem única, reinicie a placa com o monitor já
aberto. Na Linum, use o ELF correspondente com símbolos, sem terminal serial.
No P4, se as mensagens se repetem mas nada pisca, confira primeiro a pinagem.

A seguir: [Envie um quadro e confira a resposta](../user-guide/index.md).
