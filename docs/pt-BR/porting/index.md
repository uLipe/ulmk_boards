# Porte o sistema para outra placa

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/porting/index.md)

Comece com um chip cuja arquitetura o ulmk já suporta. O port da placa
descreve memória, clocks, ligações e serviços. Para um conjunto de instruções
ou uma sequência de retorno de trap novos, primeiro é preciso portar a
camada de arquitetura do kernel.

## 1. Obtenha o mapa de link antes de mexer no alvo

Para reproduzir o primeiro build, parta da Linum e crie uma variante com
o mesmo STM32H753, memória e ligações. Prepare as [dependências](../getting-started/index.md)
antes. Em `ulmk/` no host, crie uma única vez um diretório **novo** ao lado
das outras placas:

```bash
BOARD=../ulmk_boards/my_board
test ! -e "$BOARD" && cp -a ../ulmk_boards/witte_linum "$BOARD"
```

Pare se o destino existir. Trabalhe na cópia; não versione as dependências
baixadas nem use o gravador copiado em outro alvo. Para outro chip, parta
do mapa de memória e do esquema elétrico. Estas são as entradas a adaptar;
a organização de cada periférico pode variar:

```text
my_board/
  board.cmake, board_config.h, memory.ld
  dts/board.dts, dts/zephyr.dts
  board_init.c, board_system.c, board_cache.c, board_printk.c
  board_services.c, board_console.c, board_rtt.c, board_timer.c, board_leds.c
  drivers/                 backends e partida dos controladores
  components/board_blinky/ CMakeLists.txt e src/root_thread.c
```

Em `board.cmake` escolha o port e confira a ABI de ponto flutuante. Este
início permite ao `dev.py` montar o diretório vizinho `common/` usado pela Linum.

<!-- example: witte_linum/board.cmake#cpu -->
```cmake
set(UL_BOARD_ARCH "arm")
set(UL_BOARD_USES_COMMON 1)
set(ULMK_BOARD_CPU "cortex-m7")

# The H753 FPU is double precision (fpv5-d16), which is also what CubeIDE
# emits — matching it keeps SDK consumers from having to retune the project.
# ABI follows ULMK_CONFIG_FPU.
include("${_ULMK_REPO_ROOT}/cmake/arm_fpu.cmake")
ulmk_arm_float_flags(cortex-m7 fpv5-d16)
```

Liste os fontes em `ULMK_BOARD_SOURCES`, diretórios de headers públicos em
`ULMK_BOARD_INCLUDES` e flags do chip em `ULMK_BOARD_CFLAGS`. Em `board_config.h`
defina uma CPU ativa, número de regiões da MPU, frequências, pinos e slots de IRQ.
Em `memory.ld` reserve pilhas, especifique alinhamento da MPU e das áreas de
usuário e selecione recursos da arquitetura. Esta é a entrada completa da Linum:

<!-- example: witte_linum/memory.ld -->
```ld
/* witte_linum/memory.ld — STM32H753ZI Layer 3 chip input. */
/* MEMORY is generated from dts/board.dts. */

ULMK_KERNEL_STACK_SIZE = 0x1000;
ULMK_ISR_STACK_SIZE    = 0x0800;
ULMK_MPU_ALIGN         = 32;

/* PMSAv7 power-of-two regions: see linker/kernel/user_ram_start.ld.in. */
/* One eighth of flash: large userspace images can use the last seven subregions. */
ULMK_USER_TEXT_ALIGN   = 0x40000;
ULMK_USER_RAM_ALIGN    = 0x8000;

HAVE_CSA        = 0;
HAVE_SMALL_DATA = 0;
HAVE_BMHD       = 0;
```

Em `dts/board.dts`, nomeie os bancos físicos após descontar as reservas do
bootloader. Esta variante inclui uma árvore base; uma árvore independente
pode declarar os bancos diretamente. O primeiro trecho mantém a flash
interna e destina os primeiros 384 KiB da SRAM AXI a `KERNEL_RAM`:

<!-- example: witte_linum/dts/board.dts#kernel-banks -->
```dts
/include/ "zephyr.dts"

/* The STM32 bindings already use CPU physical addresses. */
&flash { ranges; };
&flash0 { ulmk,name = "KERNEL_FLASH"; };

/* Split AXI SRAM before giving the remaining block to userspace. */
&sram0 {
	ulmk,name = "KERNEL_RAM";
	reg = <0x24000000 0x60000>;
};
```

Dentro da raiz `/ { ... };`, separe os últimos 256 bytes para marcadores
de boot antes de exportar `SHARED_RAM`. `PERIPH` delimita o espaço de
periféricos, não concede acesso:

<!-- example: witte_linum/dts/board.dts#shared-reserved -->
```dts
	memory@24060000 {
		device_type = "memory";
		reg = <0x24060000 0x1ff00>;
		ulmk,name = "SHARED_RAM";
		ulmk,id = <0>;
		ulmk,kind = "ram";
	};

	reserved-memory {
		#address-cells = <1>;
		#size-cells = <1>;
		ranges;
		marker@2407ff00 {
			ulmk,name = "SDRAM_MARK";
			reg = <0x2407ff00 0x100>;
		};
	};

	aperture@40000000 {
		ulmk,name = "PERIPH";
		reg = <0x40000000 0x20000000>;
	};
```

Dê a cada recurso exportado um `ulmk,id` único e estável e um `ulmk,kind`.
Mantenha DMA1 e DMAMUX1 separados mesmo que adjacentes. Use
`ulmk,requires-probe;` nos recursos opcionais. Descreva serviços em
`/ulmk-devices`; deixe os caminhos dos fontes no CMake e a seleção de serviços
no perfil da aplicação. Para uma variante do TC275 revise também `bmhd.ld.in`
e os endereços do cabeçalho de boot.

Com os fontes copiados, faça o link **sem gravar**. Mantenha o shell para as
próximas etapas. Cada build limpo substitui o ELF anterior da variante.

```bash
build_variant() {
    python3 tools/dev.py build --board "$BOARD" --clean --no-components \
        --component "$1"
}
build_variant hello_world
OUT=../build/ulipe-arm-my_board
```

Em `$OUT/generated/` confira `board.dtb`, `resources.ld`, `resources.c` e
`ulmk/resources.h` com o manual: verifique fins dos bancos, IDs e cada janela
solicitada. `generated/ulmk.ld` é **saída**; nunca o forneça como `memory.ld`
nem o versione. Confira em `$OUT/ulmk.map` e no ELF `ulmk` o ponto de entrada,
segmentos de carga, vetores e limites das pilhas. Em caso de sobreposição
corrija as faixas de entrada, não o arquivo gerado.

## 2. Chegue à thread raiz com um núcleo

Mantenha as interrupções desligadas e limite `ulmk_board_init()` aos
pré-requisitos, como latência da flash, clocks e memória. A função roda
antes da cópia de `.data` e da limpeza de `.bss`: nada de globais
inicializadas, syscalls ou criação de servidores. Para RAM opcional,
registre o resultado da verificação fora da área que será zerada e informe
a disponibilidade por `ulmk_board_ready_resources()`. Em `board_init.c`
invalide primeiro o marcador do boot anterior. Ajuste tensão e latência da
flash antes de elevar o clock. Para este cristal, PLL1P = 25 MHz / 5 × 192 / 2
= 480 MHz; AHB divide por dois e APB por dois de novo. Limite cada espera
de estabilização e registre a etapa que falhou em RAM reservada. Este trecho
interrompe a partida em caso de erro fatal no clock:

<!-- example: witte_linum/board_init.c#boot-clock -->
```c
	fault = clock_init_480mhz();
	if (fault != CLOCK_OK) {
		mark[1] = fault;
		__DSB();
		for (;;) {
			__WFI();
		}
	}
	periph_clocks();
```

Só após o teste de escrita e leitura da SDRAM grave `SDRAM_MARK_OK` em
`mark[0]` e tente ativar o clock de pixel. Este hook informa apenas os
recursos cuja sondagem teve sucesso:

<!-- example: witte_linum/board_init.c#ready -->
```c
uint64_t ulmk_board_ready_resources(void)
{
	const volatile uint32_t *mark = (const volatile uint32_t *)ULMK_DT_SDRAM_MARK_BASE;
	uint64_t ready;

	if (*mark != SDRAM_MARK_OK) {
		return 0u;
	}
	ready = ULMK_BOARD_RESOURCE(SDRAM);
	if (LL_APB3_GRP1_IsEnabledClock(LL_APB3_GRP1_PERIPH_LTDC) &&
	    LL_RCC_PLL3_IsReady()) {
		ready |= ULMK_BOARD_RESOURCE(LTDC);
	}
	return ready;
}
```

Implemente os hooks obrigatórios com símbolos fortes e habilite os opcionais
por configuração. Recompile `hello_world`. **Antes de substituir o firmware**,
documente a recuperação e prepare um gravador para o chip que verifique a
imagem e retome a execução. Só em bancada autorizada, pare em `ulmk_root_thread`
e examine `info` com o depurador. Uma falha de sondagem da SDRAM não pode deixar
um descritor utilizável para ela. Se a raiz não executar, confira o vetor de
reset e `mark[1]` antes de diagnosticar o console.

### Da raiz ao console

Use a raiz existente de `hello_world`, sem `main()`. Ela chama
`board_services_init(info)` sem registro de dispositivos. Implemente o IPC do
console em `board_console.c` e inicie o servidor a partir da raiz. Esta é a
ordem completa em `board_services.c` da Linum:

<!-- example: witte_linum/board_services.c#services -->
```c
int board_services_start(const ulmk_boot_info_t *info)
{
	int rc;

	if (board_console_start(info) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	rc = board_timer_init();
	if (rc != ULMK_OK) {
		return rc;
	}
	if (pinmux_init(0u) == ULMK_TID_INVALID || gpio_init(0u) == ULMK_TID_INVALID) {
		return ULMK_ENOMEM;
	}
	return board_leds_init();
}

void board_services_init(const ulmk_boot_info_t *info)
{
	if (board_services_start(info) != ULMK_OK) {
		ulmk_thread_exit();
	}
}
```

Confira os retornos antes de esperar `ulmk: hello from userspace`. A raiz
termina se a partida falhar pela metade, mesmo que o console já funcione.
Na Linum leia o canal 0 do RTT, não a USART inicial. O TC275 usa ASCLIN0 e
um `printk` de kernel deliberadamente silencioso. Uma mensagem de kernel
não comprova o IPC de usuário.

## 3. Verifique a temporização e a entrega de interrupções

Em `board_timer.c` faça a raiz solicitar `ulmk_tick_start()` uma vez. Este
port Arm usa SysTick. Se o tick pertencer à placa, implemente `ulmk_board_tick_init`
e `ulmk_board_tick_ack` ao selecionar `ULMK_ARCH_HAVE_BOARD_TICK`.
Nos dois kits, `board_timer_sleep_us()` arredonda para cima em milissegundos
inteiros (mínimo de um) e usa `ulmk_sleep_ms()`. Pedir 200 µs resulta em um
pedido de 1 ms, não em um prazo de 200 µs. A resolução do tick e o escalonamento
também afetam o despertar. Ativar o tick não concede acesso ao contador de
medição (STM0 no TC275, TIM2 na Linum). `board_timer_init()` ativa o tick mesmo
se o mapeamento falhar. Use `board_timer_map_clock()` na thread leitora autorizada
sem mapa herdado e `board_timer_sleep_us_checked()` para detectar erros de espera.

Arme o evento e bloqueie em uma notificação, sem consultar um contador em laço.
Se houver uma matriz de interrupções, selecione `ULMK_CONFIG_BOARD_IRQ_CTRL`
e roteie na associação por `ulmk_board_irq_connect`; desfaça a rota em
`ulmk_board_irq_disconnect`. Mantenha o tick, as interrupções entre núcleos e as de
periféricos no mesmo nível de prioridade. O escalonamento ocorre na saída da
trap ou da interrupção.

## 4. Adicione um driver e depois aumente a carga

Use uma única raiz por imagem. Este `components/board_blinky/CMakeLists.txt`
completo seleciona só `base`; `ulmk_start_base` inicia os serviços da placa
para o gerenciador. Não chame também `board_services_init` nesse caminho.

<!-- example: witte_linum/components/board_blinky/CMakeLists.txt -->
```cmake
ulmk_component_register(
    NAME         board_blinky
    ENABLED      OFF
    REQUIRES     ulmk_userspace_drivers
    SOURCES
        src/root_thread.c
    ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_board_blinky base)
```

Execute `build_variant board_blinky`. Em bancada autorizada confira a mensagem
inicial **e** as transições repetidas do LD1 verde (PG2, ativo baixo, 100 ms
por transição). Uma só mudança não comprova a entrega do tick. Se parar,
verifique a fonte do tick e o retorno da API de espera com verificação.
Depois siga a [integração do ADC](../developer-guide/index.md) e execute
`build_variant board_adc_scan` numa variante compatível.
Confira a primeira resposta, a segunda e o caso de erro. Repita as demos
originais de console e temporização se mudar clocks ou pinos compartilhados.
Para vários núcleos, prepare as pilhas secundárias e uma interrupção real
entre núcleos antes de habilitar `--enable-smp`. Verifique um despertar remoto
com o núcleo de destino ocioso. Uma consulta em laço no idle esconderia a
falta da interrupção.

## 5. Adicione um backend de controlador

Mantenha a API pública sem tipos do fabricante. Cliente e servidor compartilham
um codec privado. O servidor serializa pedidos, valida tamanhos e controla
prazos, conclusão e respostas. Selecione o backend no build pela família do
controlador. Deixe nele a ordem de acesso aos registradores, eventos, recuperação
e barreiras, sem decodificar IPC. Não inclua headers privados de outro driver.

Para outro conversor, substitua as operações de hardware de `adc/_hardware.h`,
atualize o recurso no DTS e a partida, e mantenha a classe `ADC` e `/dev/adc0`
se o contrato ainda valer. Retire a dependência de DMA se a IRQ trouxer o
resultado diretamente. Outros controladores não precisam da sequência de
partida do ADC. Teste recurso ausente antes da primeira conversão e um timeout
seguido de nova leitura.

### Como verificar cada port

Escolha os testes na [matriz de ports](../reference/index.md#como-verificar-cada-port).
Registre separadamente build, mock e bancada: kit, imagem, ligações, marcador e
procedimento de recuperação. Scanner I²C vazio não prova transferência; teste
a entrada apertando o botão e o CAN externo com outro nó. O resultado do
TC275 não comprova o comportamento da Linum.

A seguir: [Referência de comandos e código](../reference/index.md).
