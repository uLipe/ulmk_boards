# Escreva uma aplicação CAN para os dois kits

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/user-guide/index.md)

Comece compilando `my_can` sem hardware. A aplicação envia um identificador
de 11 bits e um byte de sequência, depois confere o quadro recebido. Ela
é **diferente** da demo `board_can_loopback`. Na bancada você também pode
[conferir as demos fornecidas](#confira-as-demos-fornecidas).

## Crie um componente vazio

Faça a [preparação da compilação](../getting-started/index.md) para **os dois**
kits, incluindo a imagem Docker. Use Bash em **`ulmk/`** no host durante
todo o exercício. Crie um diretório vizinho, fora dos três repositórios:

```bash
mkdir ../my_can
```

Você escreve só `../my_can/CMakeLists.txt` e `../my_can/root_thread.c`.
O script fornecido escolhe o compilador e o BSP. O BSP já fornece o mapa
de memória, a árvore de dispositivos (DTS), os drivers, o timer e o console.

## Selecione uma thread raiz e o perfil de dispositivos

Salve este `CMakeLists.txt` completo:

<!-- example: examples/my_can/CMakeLists.txt -->
```cmake
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)

ulmk_component_register(
	NAME my_can
	ENABLED OFF
	REQUIRES ulmk_userspace_drivers
	SOURCES root_thread.c
	ROOT_THREAD
)
if(NOT TARGET ulmk_comp_my_can)
	return()
endif()

get_filename_component(kit "${ULMK_CHIP_DIR}" NAME)
if("${kit}" STREQUAL "tc275_lite")
	set(profile can0)
elseif("${kit}" STREQUAL "witte_linum")
	set(profile can0 can1)
else()
	message(FATAL_ERROR "No CAN profile for ${kit}")
endif()

set_property(GLOBAL PROPERTY ULMK_DEVICES_my_can ${profile})
list(GET profile -1 receiver)
target_compile_definitions(ulmk_comp_my_can PRIVATE RX_PATH="/dev/${receiver}")
```

`ROOT_THREAD` fornece o único ponto de entrada da aplicação na imagem.
O script habilita explicitamente `my_can` e a dependência de `REQUIRES`.
O sufixo de `ULMK_DEVICES_my_can` precisa coincidir com `NAME`. Os valores
são nomes de nós em `/ulmk-devices` no `dts/board.dts` de cada kit, não
caminhos. Aqui o último nó determina o caminho de recepção. Ambos os kits
usam `ulmk,can`.

| Diretório do BSP | Nós selecionados | Serviços iniciados primeiro | Percurso do quadro a 500 kbit/s |
|---|---|---|---|
| `tc275_lite` | `can0` | `console` → `base` | `/dev/can0` → mesmo dispositivo, loopback interno |
| `witte_linum` | `can0 can1` | `base` (inclui console RTT) | `/dev/can0` → barramento físico → `/dev/can1` |

O script preserva esses nomes de diretório em `ULMK_CHIP_DIR`. Use-o
neste exemplo: `dev.py` monta uma placa externa como `/board` e não
descobre `../my_can`. Não edite `board.dtb`, `devices.inc` nem o script
de linkedição gerados.

## Envie e confira um byte

Comece `root_thread.c` com este bloco. Um quadro CAN clássico com ID padrão
aceita de 0 a 8 bytes e ID até `0x7ff`. Confira o tamanho antes de ler o
byte. O sucesso do envio confirma TX no controlador, não a recepção.

<!-- example: examples/my_can/root_thread.c#client -->
```c
/* SPDX-License-Identifier: MIT */
#include <stdbool.h>
#include <stdint.h>
#include <ulmk/can.h>
#include <ulmk/microkernel.h>
#include "board_console.h"
#include "board_timer.h"

#define FRAME_ID	0x321u

static bool exchange(const ulmk_dev_t *sender, const ulmk_dev_t *receiver,
		     uint8_t seq)
{
	ulmk_can_frame_t tx = { .id = FRAME_ID, .dlc = 1u, .data = { seq } };
	ulmk_can_frame_t rx;
	int rc;

	rc = ulmk_can_send(sender, &tx);
	if (rc != ULMK_OK) {
		board_console_printf("send rc=%d\r\n", rc);
		return false;
	}
	board_console_printf("tx seq=%u\r\n", (uint32_t)seq);
	rc = ulmk_can_recv(receiver, &rx);
	if (rc != ULMK_OK) {
		board_console_printf("recv rc=%d\r\n", rc);
		return false;
	}
	if (rx.id != tx.id || rx.dlc != tx.dlc || rx.data[0] != seq) {
		board_console_puts("CAN mismatch\r\n");
		return false;
	}
	board_console_printf("matched seq=%u\r\n", (uint32_t)rx.data[0]);
	return true;
}
```

## Inicie os serviços e gerencie as referências

Acrescente este bloco **no mesmo arquivo**. O kernel entra em
`ulmk_root_thread`, não em `main`. Chame o gerenciador de dispositivos
(DM) uma vez. Se falhar, o console pode não existir e alguns servidores
já podem estar ativos: encerre sem tentar de novo. Em caso de sucesso,
use `board_console_*` por IPC.

<!-- example: examples/my_can/root_thread.c#root -->
```c
static void close_device(ulmk_dev_t *dev)
{
	int rc;

	rc = ulmk_device_close(dev);
	if (rc != ULMK_OK) {
		board_console_printf("close rc=%d\r\n", rc);
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_dev_t sender;
	ulmk_dev_t receiver;
	uint8_t seq = 0u;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
	board_console_puts("my_can: /dev/can0 -> " RX_PATH "\r\n");
	rc = ulmk_device_open("/dev/can0", &sender);
	if (rc != ULMK_OK) {
		board_console_printf("open TX rc=%d\r\n", rc);
		ulmk_thread_exit();
	}
	rc = ulmk_device_open(RX_PATH, &receiver);
	if (rc != ULMK_OK) {
		board_console_printf("open RX rc=%d\r\n", rc);
		goto close_sender;
	}
	rc = ulmk_can_set_filter(&receiver, FRAME_ID, ULMK_CAN_ID_MASK);
	if (rc != ULMK_OK) {
		board_console_printf("filter rc=%d\r\n", rc);
		goto close_receiver;
	}
	while (exchange(&sender, &receiver, seq++)) {
		rc = board_timer_sleep_us_checked(200000u);
		if (rc != ULMK_OK) {
			board_console_printf("sleep rc=%d\r\n", rc);
			break;
		}
	}
close_receiver:
	close_device(&receiver);
close_sender:
	close_device(&sender);
	ulmk_thread_exit();
}
```

Em dispositivos PURE, `open` consulta o registro estático localmente.
As chamadas CAN vão direto ao servidor por IPC. Cada thread abre suas
referências e fecha só as que conseguiu abrir. No TC275, as duas referências
chegam a **um único** servidor: o filtro é compartilhado e uma recepção
bloqueada impede outro cliente de enviar ou alterar o filtro ali. Envie
primeiro. `ULMK_CAN_ID_MASK` exige coincidência dos 11 bits do ID.

## Compile e altere o perfil sem kit

Execute em `ulmk/`. O comando monta o diretório pai em modo somente
leitura. O script expõe seu componente como única aplicação vizinha em
uma árvore temporária, executa o CMake duas vezes em `/tmp` e confere o
registro gerado e a string de percurso em cada ELF. Os artefatos somem
quando o contêiner é removido.

```bash
build_my_can() {
    docker run --rm --pull=never --network none \
        -v "$(cd .. && pwd):/repos:ro" -w /repos/ulmk_boards \
        "$@" ulipe-microkernel:dev bash examples/build-my-can.sh /repos/my_can
}
build_my_can
```

Procure `ROOT_THREAD: my_can` duas vezes e estes dois resultados de compilação:

```text
tc275_lite: my_can linked (can0 -> can0)
witte_linum: my_can linked (can0 -> can1)
```

No seu `CMakeLists.txt`, troque apenas `set(profile can0 can1)` por
`set(profile can0 can2)` e execute `build_my_can` de novo. O TC275 ainda
gera o ELF; a configuração da Linum falha com `unknown service can2`.
Restaure `can1` e repita. Os dois ELFs não comprovam boot nem tráfego CAN.

Para comparar com o exemplo **fornecido** em `examples/my_can` na CI,
omita o argumento da aplicação. A partir de `ulmk/`, os resultados devem
ser os mesmos:

```bash
docker run --rm --pull=never --network none \
    -v "$(cd .. && pwd):/repos:ro" -w /repos/ulmk_boards \
    ulipe-microkernel:dev bash examples/build-my-can.sh
```

## Verifique sua aplicação na bancada

Para guardar os dois ELFs, forneça um diretório de saída vazio ao contêiner:

```bash
images=$(mktemp -d)
build_my_can -v "$images:/out" -e OUT=/out
```

Pare se houver erro. Defina `BOARD` e `CAP` para **um** kit e prepare
o depurador como no [primeiro boot](../getting-started/index.md). Deixe
o barramento externo do TC275 desconectado. Na Linum, ligue FDCAN1 e
FDCAN2 por transceptores em um barramento de teste isolado a 500 kbit/s
com terminação adequada. Não conecte a equipamentos em operação.
O próximo comando **substitui o firmware**:

```bash
"$CAP" "$images/${BOARD##*/}.elf" 'matched seq=[0-9]+' 5
```

Estes são os critérios esperados em hardware, não uma captura deste exemplo.
Confira vários pares `tx seq=` e `matched seq=` com o mesmo byte,
avançando módulo 256. O script só exige uma correspondência. A thread
raiz dorme 200.000 µs após cada comparação. Para identificar sua versão,
troque o valor inicial de `seq` por `42u`, recompile com `OUT` como acima
e repita a captura. O primeiro byte passa a ser 42; a UART pode perder
esse quadro se a captura começar tarde.

| Sintoma | O que conferir |
|---|---|
| Sem mensagem `my_can:` | Confira o transporte, reinicie e inspecione o retorno do DM antes de presumir que o CAN iniciou. |
| `open RX rc=-6` | `ULMK_ESRCH`: compare `RX_PATH` aos caminhos selecionados no DTS. |
| `send rc=-7` | `ULMK_ETIMEOUT` não cancela TX pendente. Confira barramento, taxa e ACK antes de reiniciar. |
| Apenas `tx` | A recepção bloqueia sem prazo. Confira receptor, filtro e barramento; a espera do timer ainda não começou. |
| `CAN mismatch` | Compare ID, tamanho e sequência; descarte outro transmissor usando o mesmo ID. |

## Confira as demos fornecidas

Use `build_demo`, `$CAP` e o `$ELF` original do primeiro boot.
São aplicações independentes, não saídas de `my_can`. Execute apenas
os comandos do seu kit. **Cada captura grava novamente o alvo.**

### TC275: compare os bytes

A [demo do kit](../../../tc275_lite/components/README.pt-BR.md)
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

### Linum: conecte dois controladores

Apesar do nome, esta demo usa dois controladores:
`/dev/can0` transmite e `/dev/can1` recebe.
O DTS seleciona a via externa. Ligue FDCAN1 e FDCAN2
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

### Linum: tela e toque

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
