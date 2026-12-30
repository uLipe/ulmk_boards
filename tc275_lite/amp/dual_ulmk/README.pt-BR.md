# AMP dual no TC275 Lite: troca de mensagens entre dois kernels ulmk

[![Read this documentation in English](../../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../../README.pt-BR.md) · [Primeiro projeto](../../README.pt-BR.md) · [Tutorial SMP](../../components/README.pt-BR.md#um-kernel-em-três-núcleos) · [Verificações em silício](../../scripts/README.pt-BR.md)

O multiprocessamento assimétrico (AMP) com `-DPROFILE=DUAL-UP` seleciona
duas imagens de núcleo único (UP). A CPU0 inicializa a placa, controla o
console e inicia a CPU2. A CPU1 permanece parada. A CPU2 tem seu próprio
kernel, MPU, tick, thread raiz, driver de IRQ e serviço de eco sem privilégios.
É a CPU2 física, mas a CPU0 lógica do seu kernel. O teste parte do zero;
não é a partida de um núcleo secundário SMP nem uma conexão a quente.

O AMP-R2 usa GPSR21 e GPSR01 nos dois sentidos. O
[diagrama original](../../../docs/assets/diagrams/dual.pt-BR.drawio)
e as capturas históricas abaixo descrevem as antigas doorbells por STM2.

Só a mensagem atravessa a fronteira entre kernels. O endpoint do serviço
pertence à CPU2 e a notificação de IRQ pertence ao servidor GPSR. Nenhum desses
identificadores tem significado na CPU0.

## Compilar e inspecionar as imagens sem hardware

Na raiz de `ulmk_assymetric`, com `ulmk` e `ulmk_boards` ao lado e
a [dependência iLLD](../../deps/README.pt-BR.md) instalada, use o
[projeto CMake do BSP](../CMakeLists.txt). Cada perfil gera um SDK do
host; DUAL-UP gera outro para a CPU2.

```sh
build_gate() {
  docker run --rm --user "$(id -u):$(id -g)" \
    -v "$PWD:/amp" -v "$(realpath ../ulmk):/workspace:ro" \
    -v "$(realpath ../ulmk_boards/tc275_lite):/board:ro" \
    -v "$(realpath ../ulmk_boards/common):/common:ro" \
    -w /amp ulipe-microkernel:dev bash -ec '
      cmake -S /board/amp -B "build/tc275/$1" -G Ninja -DPROFILE="$1"
      cmake --build "build/tc275/$1"
    ' sh "$1"
}
build_gate UP
build_gate SMP2
build_gate DUAL-UP
```

Os testes de pré-validação não gravam a placa. Grave somente
`build/tc275/DUAL-UP/host.elf`. Ele contém o BMHD e a imagem reduzida
`payload.elf`, a imagem da CPU2 sem símbolos. `cpu2.elf`
mantém os símbolos para inspeção. A verificação do host confere janelas
do carregador, BMHD, espaço na PFlash e bytes incorporados.
[verify_dual.py](verify_dual.py) também confere opções de compilação da
CPU2, proteção da partida, cálculo do segmento das CSAs, slot lógico da
IRQ, seleção de STM1, símbolos fortes locais de watchdog/EndInit, separação
de privilégios e limites de RAM. A compilação recusa `SMP=1 DUAL=1`:
o host SMP precisaria de STM1.

## Acompanhar a divisão de recursos durante o boot

### Memória e partida

Compare a [topologia AMP](topology.dts) com o [inventário da CPU2](dts/board.dts).
O carregador e a CPU que executa o código enxergam endereços diferentes:

| Região | Endereço na CPU0 | Endereço na CPU2 | Tamanho |
|---|---|---|---:|
| Código da CPU2, RX | `0x50100000` | `0xc0000000` | 32 KiB |
| DSPR privada da CPU2, RW | `0x50008000` | `0x50008000` | 64 KiB |
| DSPR2 compartilhada | `0x50018000` | `0x50018000` | 16 KiB |
| Base de tempo STM2, somente leitura | `0xf0000210` | `0xf0000210` | 56 B host, 8 B remoto |

A CPU0 confere se a CPU2 está parada e as linhas necessárias estão
ociosas, remove STM1 da máscara de recursos da raiz, inicializa o ECC das
memórias locais e carrega os dois segmentos `PT_LOAD` da CPU2 antes de
chamar `ulmk_board_cpu_start`. O linker remoto coloca os dados inicializados
diretamente no destino (LMA = VMA). Os links de CSA precisam do segmento
global 5 da DSPR, não do alias local `0xd...`. O SDK da CPU2 não tem o
recurso `USER_HEAP` e nunca inicializa o heap da DSPR1 do host. As reservas
do BSP na parte baixa das memórias dos núcleos secundários ficam intactas.

O núcleo remoto usa `-DULMK_TRICORE_BOOT_CPU=2 -DULMK_ARCH_NUM_CPU=1` no
C e no assembly do kernel. [local_init.c](local_init.c) intercepta a
inicialização da placa para desabilitar apenas o watchdog local. O linker
extrai de `board_init.c.obj` as rotinas de watchdog e EndInit locais à CPU.
O descarte de seções remove os caminhos da PLL primária, Safety WDT,
sondagem da placa e partida de CPUs. Não há segundo BMHD, outra faixa de
execução na PFlash nem uma segunda gravação.

### Ticks e interrupções de mensagens

| Função | Periférico | SRC | Destino / SRPN |
|---|---|---|---|
| Tick do host | STM0 CMP0 | `0xf0038490` | CPU0 / 2 |
| Tick remoto | STM1 CMP0 | `0xf0038498` | CPU2 / 2 |
| Requisição | GPSR21 | `0xf0039044` | CPU2 / 10 |
| Prontidão no boot e respostas | GPSR01 | `0xf0039004` | CPU0 / 10 |

No TC27D a **base de STM1 é `0xf0000100`** e CMP0 fica em `0xf0000130`.
Cada raiz cria um [servidor GPSR](../../drivers/gpsr/include/gpsr.h) para
um cliente. Só esse driver vincula a linha RX e solicita o SETR privilegiado
na linha oposta. Nenhuma ponte precisa mapear o roteador, ter capability de
IRQ, usar IRQ attach ou fazer polling. STM2 serve apenas para medir tempo.

### Protocolo de partida e eco

Leia [dual_host.c](dual_host.c) junto com [remote.c](remote.c). As
[definições compartilhadas](_dual.h) especificam o marcador de prontidão
`0x554c4d32` e a área de filas de 8192 bytes.

1. A CPU0 inicia o tick e dorme 1.500 ms para permitir a captura UART após
   o reset. O servidor vincula e habilita GPSR01. O transporte mapeia os dois recursos,
   indica que o host está armado em `0x5001bffc` e aguarda uma notificação
   por até 3 s.
2. A CPU2 inicia seu tick. A raiz cria o endpoint de eco, o serviço com
   `ULMK_CAP_NONE`, a ponte e o servidor GPSR. A ponte abre GPSR21,
   conclui duas chamadas `ulmk_sleep_ms(1000)` e verifica uma vez o
   indicador do host. Se a CPU0 se atrasar, a CPU2 interrompe a operação
   sem nova tentativa. A CPU2 publica o progresso em `0x5001bfc0` e
   sinaliza GPSR01. Antes de enviar HELLO, o host exige a notificação, o
   marcador de prontidão, dois despertares, 1,9–2,5 s decorridos em STM2
   e nenhuma chamada inicial.
3. Após HELLO/OFFER/READY, a CPU0 mede seu IPC local e envia ao serviço 0
   128 requisições diretas e 128 via RPC, de seis palavras cada. Para
   cada uma, a CPU2 chama o serviço local com timeout de IPC de 500 ms.
   O serviço devolve os dados com uma contagem crescente de chamadas
   no rótulo do IPC. A ponte confere a contagem antes de responder.
   A CPU0 verifica cada eco, as 256 chamadas locais, o desligamento das
   IRQs e o último encontro de IPC na CPU0.

Se aparecer `DUAL: wait=`, inspecione `stage`, `sleeps` e `calls`
antes de analisar os dados. Dois despertares não provam que GPSR01 chegou
à CPU0. Uma divergência na contagem após READY aponta para a fase de
troca de mensagens ou de IPC local.

## Executar os três perfis em silício

Mantenha o mesmo terminal em `ulmk_assymetric` e a função `build_gate`.
Reserve o TC275 Lite e uma [sessão TAS](../../scripts/README-openocd.pt-BR.md)
exclusivos para o kit. Na bancada de referência, `udevadm info -q property -n /dev/ttyUSB1`
identificou `058b:0043`, número de série `LK7WL3NX`, interface 01.
Substitua pela VCOM confirmada no seu kit. Pare se o dispositivo for
inesperado ou estiver ocupado. Feche o OpenOCD e os clientes seriais
antes de iniciar a captura. O script do BSP substitui a
aplicação na PFlash e abre ASCLIN0 a 115200 **depois** de gravar e liberar
a CPU. Não grave nenhum dos ELFs da CPU2 separadamente.

Execute a [regressão completa UP e SMP em silício](../../scripts/README.pt-BR.md)
antes das capturas AMP. Isso exige também o checkout vizinho `ulmk_apps`
e pySerial. Pare se houver falha. Recompile cada perfil do zero e capture
as três imagens em ordem, com janela UART de 12 s para cada uma.

```sh
export ULMK_HIL_SERIAL=/dev/ttyUSB1
../ulmk_boards/tc275_lite/scripts/hil-silicon-regression.sh

capture() {
  bash ../ulmk_boards/tc275_lite/scripts/hil-serial-capture.sh \
    "$PWD/build/tc275/$1/host.elf" "AMP_TC275: PASS host=$1 remote=CPU2" 12
}

for p in UP SMP2 DUAL-UP; do capture "$p" || exit 1; done
```

## Interpretar o HIL registrado em 2026-12-28

Com GPSR, a CPU2 completou 2 esperas e 256 chamadas locais. O RTT mediano de RPC foi 180,06 µs. O ensaio histórico a seguir é anterior ao GPSR.

A configuração registrada usou 272 CSAs na CPU0 e 128 na CPU2. A suíte
em silício passou em 15/15 casos UP e 17/17 SMP antes das três capturas
AMP. Esta foi a saída UART do perfil dual:

```text
DUAL: CPU2 stage=554c4d32 sleeps=2 elapsed=204904525 hz=100000000
AMP: HELLO OFFER READY service=0
AMP DUAL-UP ipc_cpu0_cpu0: RTT ticks n=128 hz=100000000 p50=4118 p95=4118 p99=4628 max=4667 pp=887
AMP DUAL-UP direct: RTT ticks n=128 hz=100000000 p50=21294 p95=21805 p99=21854 max=22276 pp=985
AMP DUAL-UP rpc: RTT ticks n=128 hz=100000000 p50=21742 p95=22252 p99=22306 max=22665 pp=926
DUAL: CPU2 service=0 local IPC calls=256 expected=256
AMP: CPU0 <-> CPU0 IPC before+after OK
AMP_TC275: PASS host=DUAL-UP remote=CPU2
```

O host voltou da espera temporizada e o núcleo remoto concluiu as duas
esperas em 2,04904525 s na base de tempo de 100 MHz de STM2. Isso indica
progresso dos timers dos dois kernels, sem comprovar precisão exata de
1 kHz. A CPU2 usou 30.464 B da PSPR2, 128 CSAs em
`[0x5000bcc0, 0x5000dcc0)` e tinha 35.584 B no pool de alocação do kernel
antes da criação das threads. O ELF incorporado ocupou 31.692 B.
A imagem dual de PFlash da compilação limpa, empacotada pelo BSP, teve SHA-256
`59bf73fc15604f8c1b1527944952182c93498e3b2940c1b0059f6c8479db2887`.

| Compilação limpa | PFlash / setores | Direto p50 / p99 µs | RPC p50 / p99 µs | Resultado |
|---|---|---:|---:|---|
| UP, CPU2 bare-metal | 65.184 B / 0–3 | 80,17 / 85,35 | 84,62 / 89,81 | PASS |
| SMP2, CPU2 bare-metal | 69.032 B / 0–4 | 99,55 / 107,22 | 105,22 / 112,94 | PASS |
| DUAL-UP, CPU2 ulmk | 87.816 B / 0–5 | 212,94 / 218,54 | 217,42 / 223,06 | PASS |

As duas execuções bare-metal também verificaram 256 blocos estéreo com
os quatro créditos devolvidos e sem lacunas, descartes, estouros,
perdas de prazo ou devoluções tardias. O perfil dual não faz streaming.
Seu tempo de ida e volta (RTT) inclui **duas** comparações de 50 µs,
escalonamento do kernel remoto e IPC local. O caminho bare-metal usa
uma comparação de 5 µs e resposta por GPSR; subtrair as linhas não isola
o custo do kernel. Estas execuções curtas e serializadas não estabelecem
WCET, contenção de falhas contra um mestre de barramento hostil nem
suporte a reinicialização.
