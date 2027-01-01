# Implemente uma chamada de driver em espaço de usuário

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/developer-guide/index.md)

Adicione `/dev/adc0` a um BSP funcional e compare com a leitura JEDEC de
`/dev/qspi0`. Para o ADC a classe portátil já implementa cliente, codec e
laço de atendimento (**PURE**). Você fornece as operações do controlador e
a partida. A flash tem comandos próprios (**CUSTOM**) e usa o laço genérico
de dispositivos. Nos dois casos a aplicação faz uma chamada síncrona; quem
acessa o periférico e aguarda a conclusão é o servidor do driver.

![O cliente envia o pedido por um endpoint. O servidor inicia a transferência, espera a notificação da interrupção e responde à aplicação.](../../assets/diagrams/driver.pt-BR.png)

[Fonte Draw.io](../../assets/diagrams/driver.pt-BR.drawio)

## Ligue o ADC1 à classe ADC

Prepare as dependências do [primeiro boot](../getting-started/index.md).
Os caminhos abaixo partem de `ulmk_boards/witte_linum/`. Os trechos já
fazem parte do build dessa placa. Use-os nos arquivos correspondentes de
uma [nova variante](../porting/index.md); não duplique as definições.

### Separe os recursos físicos do serviço

No manual de referência do STM32H753 (RM0433), no header do chip e no
esquema da placa identifique a faixa de registradores, os clocks, a entrada
ADC, o pedido DMA e as duas fontes de interrupção. Em `dts/board.dts` ative
o nó `adc1` de `zephyr.dts` (`reg` com base `0x40022000`, tamanho `0x400`).
A janela precisa incluir os registradores comuns do ADC usados na preparação.

<!-- example: witte_linum/dts/board.dts#adc-resource -->
```dts
&adc1 {
	status = "okay";
	ulmk,name = "ADC1";
	ulmk,id = <6>;
	ulmk,kind = "mmio";
};
```

Dentro de `/ulmk-devices` adicione o serviço *lógico*. `adc0` é o nome de
seleção, `ulmk,adc` escolhe `ulmk_start_adc` e `/dev/adc0` é o caminho público.
A instância padrão é zero. `base` inicia antes console, tick, pinmux, GPIO
e LEDs. Liste todos os recursos necessários ao serviço:

<!-- example: witte_linum/dts/board.dts#adc-device -->
```dts
		adc0 {
			compatible = "ulmk,adc";
			ulmk,class = "ADC";
			ulmk,path = "/dev/adc0";
			ulmk,depends-on = "base";
			ulmk,resources = "ADC1", "DMA1", "DMAMUX1";
		};
```

A lista não concede à thread do ADC acesso aos registradores de DMA.
O servidor de DMA mapeia `DMA1` e `DMAMUX1`. Em `board_config.h` derive
base e tamanho de `ULMK_DT_ADC1_BASE` e `ULMK_DT_ADC1_SIZE`. Associe o
slot 14 de `ULMK_BOARD_IRQ_ADC` à fonte 18 de `ULMK_BOARD_NVIC_ADC`;
reserve o slot DMA 0 para o pedido DMAMUX 9, com IRQ de conclusão própria.

### Selecione os fontes e a raiz

Em `board.cmake` insira estas linhas dentro de `set(ULMK_BOARD_SOURCES ...)`.
O `client.c` existente atende a API antiga; um port PURE novo dispensa um
segundo cliente. Mantenha `drivers/adc/include` em `ULMK_BOARD_INCLUDES`
para essa API e restrinja os headers do fabricante ao código de hardware.

<!-- example: witte_linum/board.cmake#adc-sources -->
```cmake
	drivers/adc/src/hardware.c
	drivers/adc/src/server.c
	drivers/adc/src/client.c
```

No fim do mesmo arquivo selecione o DMA como serviço interno. A inclusão de
`common/drivers.cmake` já fornece `adc=ADC`, pinmux e os caminhos dos headers
de classe. Aqui entram só os bindings extras; usaremos `qspi=CUSTOM` adiante.

<!-- example: witte_linum/board.cmake#bindings -->
```cmake
set(ULMK_EXTRA_DRIVER_BINDINGS screen=SCREEN touch=INPUT qspi=CUSTOM)
set(ULMK_INTERNAL_SERVICES dma)
include("${CMAKE_CURRENT_LIST_DIR}/../common/drivers.cmake")
```

Selecione o serviço no `components/board_adc_scan/CMakeLists.txt` da aplicação
(arquivo completo). Só incluir o fonte na lista do BSP não inicia o dispositivo.

<!-- example: witte_linum/components/board_adc_scan/CMakeLists.txt -->
```cmake
ulmk_component_register(
	NAME board_adc_scan
	ENABLED OFF
	REQUIRES ulmk_userspace_drivers
	SOURCES src/root_thread.c
	ROOT_THREAD
)
set_property(GLOBAL PROPERTY ULMK_DEVICES_board_adc_scan adc0)
```

### Implemente o contrato de hardware

Ative os clocks dos GPIOs dos pinos e acrescente estas habilitações em
`periph_clocks()` de `board_init.c`. Deixe o RCC no BSP. Antes de reutilizar
esta configuração confira o limite do clock do ADC na revisão do chip e na
resolução escolhida.

<!-- example: witte_linum/board_init.c#adc-clocks -->
```c
	LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);
	LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_ADC12);
	/* Sync ADC to AHB (HCLK/2) — avoids needing a separate ker_ck source. */
	LL_RCC_SetADCClockSource(LL_RCC_ADC_CLKSOURCE_CLKP);
```

Em `drivers/adc/src/_hardware.h` complete o tipo opaco declarado por
`ulmk_userspace_drivers/classes/adc/_hardware.h`. Este é o header local
inteiro; `adc_prepare` é uma operação da placa, não uma API pública nova.

<!-- example: witte_linum/drivers/adc/src/_hardware.h -->
```c
/* SPDX-License-Identifier: MIT */
#ifndef UL_LINUM_ADC_HARDWARE_H
#define UL_LINUM_ADC_HARDWARE_H

#include <adc.h>
#include <adc/_hardware.h>

struct adc_hw {
	void *regs;
};

int adc_prepare(struct adc_hw *hw, ulmk_notif_t ready);

#endif
```

Em `drivers/adc/src/hardware.c` inclua `stdint.h`, `dma.h`, `pinmux.h`,
`board_ll.h` e o `_hardware.h` local. Defina `ADC_READY_MS` como `10u`
e `ADC_DMA_WAIT_MS` como `100u`. Implemente ali as operações a seguir.
A classe valida o canal lógico antes de chamar `adc_hw_configure`. Use a
ordem do conector em `board_config.h`: o índice 0 é PA3, **entrada 15 do ADC**,
não a entrada 0. Peça ao pinmux o modo analógico por IPC.

<!-- example: witte_linum/drivers/adc/src/hardware.c#pads -->
```c
struct adc_pad {
	uint8_t port;
	uint8_t pin;
	uint8_t channel;
};

static const struct adc_pad g_pads[ADC_CH_MAX] = {
	{ 0u, 3u, ULMK_BOARD_ADC_CH0 }, { 0u, 4u, ULMK_BOARD_ADC_CH1 },
	{ 0u, 6u, ULMK_BOARD_ADC_CH2 }, { 1u, 0u, ULMK_BOARD_ADC_CH3 },
	{ 1u, 1u, ULMK_BOARD_ADC_CH4 }, { 8u, 0u, ULMK_BOARD_ADC_CH5 },
	{ 8u, 5u, ULMK_BOARD_ADC_CH6 }, { 7u, 2u, ULMK_BOARD_ADC_CH7 },
	{ 7u, 3u, ULMK_BOARD_ADC_CH8 }, { 8u, 6u, ULMK_BOARD_ADC_CH9 },
};

int adc_hw_configure(struct adc_hw *hw, uint8_t n)
{
	pinmux_cfg_t pad = { .dir = PINMUX_DIR_ANALOG };

	(void)hw;
	pad.port = g_pads[n].port;
	pad.pin = g_pads[n].pin;
	return pinmux_config(0u, &pad);
}
```

Na partida mapeie ADC1 **no servidor** e arme `ADRDY` antes de habilitar
o conversor. O clock comum usa o modo síncrono com divisor dois. O tick
precisa estar ativo para a espera do regulador e o timeout da notificação.
A IRQ indica prontidão, não uma amostra. Confira a causa e confirme a IRQ
mesmo se a espera falhar; preserve o primeiro erro.

<!-- example: witte_linum/drivers/adc/src/hardware.c#prepare -->
```c
int adc_prepare(struct adc_hw *hw, ulmk_notif_t ready)
{
	ADC_TypeDef *adc;
	uint32_t bits;
	int rc;
	int ack;

	adc = ulmk_mem_map_resource(ULMK_RESOURCE_ID_ADC1,
				    ULMK_PERM_READ | ULMK_PERM_WRITE);
	if (!adc) {
		return ULMK_ENOMEM;
	}
	hw->regs = adc;
	LL_ADC_SetCommonClock(ADC12_COMMON, LL_ADC_CLOCK_SYNC_PCLK_DIV2);
	LL_ADC_DisableDeepPowerDown(adc);
	LL_ADC_EnableInternalRegulator(adc);
	/* Regulator startup requires at least 10 us before enabling the ADC. */
	rc = ulmk_sleep_ms(1u);
	if (rc != ULMK_OK) {
		return rc;
	}
	LL_ADC_SetResolution(adc, LL_ADC_RESOLUTION_16B);
	LL_ADC_REG_SetDataTransferMode(adc, LL_ADC_REG_DMA_TRANSFER_LIMITED);
	LL_ADC_ClearFlag_ADRDY(adc);
	LL_ADC_EnableIT_ADRDY(adc);
	LL_ADC_Enable(adc);
	rc = ulmk_notif_wait_timeout(ready, 1u, &bits, ADC_READY_MS);
	LL_ADC_DisableIT_ADRDY(adc);
	if (rc == ULMK_OK && !LL_ADC_IsActiveFlag_ADRDY(adc)) {
		rc = ULMK_ETIMEOUT;
	}
	LL_ADC_ClearFlag_ADRDY(adc);
	ack = ulmk_irq_ack(ULMK_BOARD_IRQ_ADC);
	return rc != ULMK_OK ? rc : ack;
}
```

Na leitura o servidor compartilhado chama `adc_hw_drain`, `adc_hw_configure`
e `adc_hw_convert`, parando no primeiro erro. Rejeite um disparo anterior ainda
ativo, descarte o resultado antigo, arme o DMA **antes** de disparar e devolva
a amostra de 16 bits só após sucesso. O serviço de DMA espera a própria IRQ
e devolve os bytes por IPC; `raw` não é o destino do DMA.

<!-- example: witte_linum/drivers/adc/src/hardware.c#convert -->
```c
int adc_hw_drain(struct adc_hw *hw)
{
	ADC_TypeDef *adc = hw->regs;

	/* DMA timeout stops the stream, not the converter. Never arm a new
	 * destination while the previous trigger can still produce data. */
	if (LL_ADC_REG_IsConversionOngoing(adc)) {
		return ULMK_ETIMEOUT;
	}
	if (LL_ADC_IsActiveFlag_EOC(adc)) {
		(void)LL_ADC_REG_ReadConversionData32(adc);
	}
	return ULMK_OK;
}

int adc_hw_convert(struct adc_hw *hw, uint8_t n, uint16_t *out)
{
	ADC_TypeDef *adc = hw->regs;
	uint32_t channel;
	uint8_t raw[2];
	int ret;

	channel = __LL_ADC_DECIMAL_NB_TO_CHANNEL(g_pads[n].channel);
	LL_ADC_SetChannelPreselection(adc, channel);
	LL_ADC_SetChannelSamplingTime(adc, channel, LL_ADC_SAMPLINGTIME_810CYCLES_5);
	LL_ADC_REG_SetSequencerRanks(adc, LL_ADC_REG_RANK_1, channel);
	ret = dma_arm(ULMK_BOARD_DMA_SLOT_ADC,
		      LL_ADC_DMA_GetRegAddr(ADC1, LL_ADC_DMA_REG_REGULAR_DATA), NULL, 2u);
	if (ret != ULMK_OK) {
		return ret;
	}
	__DSB();
	LL_ADC_REG_StartConversion(adc);
	ret = dma_wait(ULMK_BOARD_DMA_SLOT_ADC, raw, 2u, ADC_DMA_WAIT_MS);
	if (ret == ULMK_OK) {
		*out = (uint16_t)raw[0] | ((uint16_t)raw[1] << 8);
	}
	return ret;
}
```

## Inicie o servidor antes da chamada

Em `drivers/adc/src/server.c` mantenha o endpoint `g_adc_ep` e a notificação
`ready_irq` para esta única instância; indexe ambos se acrescentar controladores.
Aqui `ADC_STACK_SIZE` é de 2048 bytes. A thread mantém `hw` durante toda a
execução de `adc_serve`. Informe a preparação à raiz que aguarda e entre no
laço existente com dez canais, amostras de 16 bits e sem anunciar tensão de
referência:

<!-- example: witte_linum/drivers/adc/src/server.c#entry -->
```c
static void adc_hw_entry(void *arg)
{
	static const ulmk_adc_caps_t caps = {
		.channels = ADC_CH_MAX, .resolution_bits = 16u,
	};
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	struct adc_hw hw;

	if (!report_startup(ep, adc_prepare(&hw, ready_irq))) {
		ulmk_thread_exit();
	}
	adc_serve(ep, &hw, &caps);
}
```

Execute este inicializador **na raiz**, não dentro de `adc_hw_entry`. Inicie
o DMA e reserve o canal. Na criação dê ao servidor ADC só a máscara de ADC1
e as capacidades de mapeamento e IRQ. Libere endpoint e canal se a partida
falhar:

<!-- example: witte_linum/drivers/adc/src/server.c#start -->
```c
ulmk_tid_t adc_init(uint8_t n)
{
	ulmk_thread_attr_t attr = {0};
	ulmk_tid_t tid;
	ulmk_ep_t ep;
	int ret;

	if (n != 0u || g_adc_ep != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	if (dma_init() == ULMK_TID_INVALID) {
		return ULMK_TID_INVALID;
	}
	ret = dma_channel_open(ULMK_BOARD_DMA_SLOT_ADC, ULMK_BOARD_DMAMUX_ADC1,
			       DMA_FLAG_PSIZE_16 | DMA_FLAG_MSIZE_16);
	if (ret != ULMK_OK) {
		return ULMK_TID_INVALID;
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		dma_channel_close(ULMK_BOARD_DMA_SLOT_ADC);
		return ULMK_TID_INVALID;
	}
	attr.name = "adc";
	attr.entry = adc_hw_entry;
	attr.arg = (void *)(uintptr_t)ep;
	attr.priority = 2u;
	attr.stack_size = ADC_STACK_SIZE;
	attr.privilege = ULMK_PRIV_DRIVER;
	attr.caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	attr.resource_mask = ULMK_BOARD_RESOURCE(ADC1);
	tid = start_irq_driver(&attr, ep, ULMK_BOARD_IRQ_ADC, ULMK_BOARD_NVIC_ADC,
			       &ready_irq);
	if (tid == ULMK_TID_INVALID) {
		ulmk_ep_destroy(ep);
		dma_channel_close(ULMK_BOARD_DMA_SLOT_ADC);
		return tid;
	}
	g_adc_ep = ep;
	return tid;
}
```

`start_irq_driver` de `drivers/common/_startup.h` associa o bit 0 com
`ulmk_irq_bind_hw`, habilita a linha, cria a thread e espera até 100 ms
pela resposta de partida. Se a chamada falhar, termina a thread; um servidor
que responde com erro sai por conta própria. O auxiliar desabilita a linha
em caso de falha de criação ou confirmação e preserva a notificação já
associada: `irq_detach` não desfaz essa associação.

Com `ULMK_USERSPACE_DRIVERS` habilitado, exponha o binding ao gerenciador.
A raiz chama `ulmk_device_manager_init(info)` uma vez. Devolva IDs reais
só após a confirmação; diferencie instância inválida de falha na partida:

<!-- example: witte_linum/drivers/adc/src/server.c#binding -->
```c
int ulmk_start_adc(const struct ulmk_device_desc *desc, const ulmk_boot_info_t *info,
		   struct ulmk_device_binding *out)
{
	ulmk_tid_t tid;

	(void)info;
	if (desc->instance != 0u) {
		return ULMK_EINVAL;
	}
	tid = adc_init(desc->instance);
	if (tid == ULMK_TID_INVALID) {
		return ULMK_ESRCH;
	}
	out->server = tid;
	out->ep = g_adc_ep;
	return ULMK_OK;
}
```

O TC275 também atende `/dev/adc0`, mas usa a IRQ de resultado do VADC e
verifica a configuração de um canal antes de publicar. Nem um servidor DMA
nem uma mensagem de partida específica são requisitos da classe ADC.

## Defina a mensagem antes de acessar os registradores

Para a flash da Linum ofereça identificação JEDEC e leituras da flash, não
um barramento SPI genérico. Em `/ulmk-devices` use `ulmk,custom` sem `ulmk,class`:

<!-- example: witte_linum/dts/board.dts#qspi-device -->
```dts
		qspi0 {
			compatible = "ulmk,qspi";
			ulmk,custom;
			ulmk,path = "/dev/qspi0";
			ulmk,depends-on = "base";
			ulmk,resources = "QSPI";
		};
```

Selecione `qspi0` em `components/board_qspi_jedec/CMakeLists.txt`. O binding
`qspi=CUSTOM` leva a `ulmk_start_qspi`, que exige a flag CUSTOM e classe
`NONE`. `start_flash` cria uma thread de driver com a máscara QSPI,
`ULMK_CAP_MAP_PERIPH` e `ULMK_CAP_IRQ`. A raiz envia `OPEN` por um endpoint
privado de partida. `open_flash` mapeia o controlador, solicita os pinos ao
pinmux e associa a IRQ 5 (NVIC 92) ao bit 0 da notificação. Publique só após
sucesso. As aberturas seguintes reutilizam o servidor; `close_flash` retorna
`ULMK_OK`.

Em `drivers/qspi/src/server.c` ligue os callbacks a **um único** laço
genérico. Mantenha a decodificação e a montagem da resposta em `qspi_internal.h`.
O cliente de compatibilidade usa os mesmos [comandos e codec](../reference/index.md#quadspi-da-linum).

<!-- example: witte_linum/drivers/qspi/src/server.c#custom -->
```c
static int read_flash(void *ctx, uint32_t req, uint32_t *args, uint32_t count)
{
	struct qspi_status status = { 0 };
	uint8_t data[QSPI_XFER_MAX];
	uint32_t value;
	uint32_t len;
	int rc;

	(void)ctx;
	if (!g_qspi_ep) {
		return ULMK_ESRCH;
	}
	rc = qspi_decode(req, args, count, &value, &len);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = qspi_hw_read(req == QSPI_IOCTL_READ, value, data, len, QSPI_WAIT_MS, &status);
	qspi_pack_reply(args, req, rc, data, len, status.sr, status.cr);
	return rc;
}

static void qspi_server(void *arg)
{
	static const struct ulmk_dev_ops ops = {
		.open = open_flash,
		.close = close_flash,
		.ioctl = read_flash,
	};

	ulmk_dev_serve((ulmk_ep_t)arg, &ops, NULL);
}
```

## Conclua o pedido no servidor

Após a partida do gerenciador a raiz JEDEC abre `/dev/qspi0` e chama
`ulmk_ioctl(&flash, QSPI_IOCTL_JEDEC, args, 4u)`. O callback valida o pedido,
acorda a flash e lê três bytes com `0x9F`. Confira conclusão, erros e contagem
da FIFO antes de consumir os dados. Devolva status e diagnósticos mesmo se
a transferência falhar. A raiz aceita os fabricantes `EF`, `C2` ou `C8`;
`QSPI: TC OK` sozinho não identifica a flash.

Em `ulmk/` no host, compile uma imagem por vez. O segundo build da Linum
substitui o primeiro; guarde os ELFs separadamente se precisar.

```bash
build_port() {
    python3 tools/dev.py build --board "../ulmk_boards/$1" --clean \
        --no-components --component "$2"
}
build_port witte_linum board_adc_scan
build_port tc275_lite board_adc_pot
build_port witte_linum board_qspi_jedec
```

O build comprova apenas o link. Em bancada autorizada confira duas varreduras
completas de `ch0=` a `ch9=` e varie uma entrada conhecida e eletricamente
segura. No TC275 gire o potenciômetro e confira se `pot raw=` muda.
`ADC scan init failed` indica falha na abertura ou nas capacidades; `ADC scan fail ch`
identifica falha de conversão. Se o gerenciador falhar, a raiz sai antes
da mensagem inicial: confira `base`, a alocação do DMA e a confirmação por
`ADRDY`. Não repita a partida do gerenciador após falha parcial.

## Teste o formato IPC sem a placa

Execute em `ulmk_boards/` no host, com `ulmk` e `ulmk_userspace_drivers` no
mesmo diretório pai e as dependências dos dois fabricantes instaladas. Teste
primeiro a classe ADC com hardware simulado e depois os bindings com syscalls
simuladas:

```bash
docker run --rm --network none --tmpfs /tmp:exec \
  -v "$PWD:/ulmk_boards:ro" -v "$PWD/../ulmk:/ulmk:ro" \
  -v "$PWD/../ulmk_userspace_drivers:/ulmk_userspace_drivers:ro" \
  -w /ulmk_userspace_drivers/tests/conformance ulipe-microkernel:dev \
  sh -ec 'make -C adc gen_config run && make -C gpio gen_config bindings'
```

Espere `ADC: client/server IPC, concurrent readers, late conversions and limits PASS`
e duas ocorrências de `DTS -> DM -> GPIO/UART/ADC: three servers, three endpoints PASS`,
uma por kit. O teste da Linum exercita o backend real com registradores
simulados: o timeout preserva a amostra anterior, uma conversão ativa impede
novo disparo e, após descartar o resultado tardio, a leitura seguinte dá `0xabcd`.

Para as suítes de BSP execute `bash tests/run-docker.sh` no mesmo diretório.
Para isolar uma, acrescente o nome, por exemplo `bash tests/run-docker.sh linum_transfers`.

- `ipc_codecs`: clientes reais e endpoints simulados. Na Linum o despacho
  do I²C usa uma fase de hardware simulada.
- `board_start`, `hil_sessions`: clocks, sondagem de
  recursos, mapas do timer e arredondamento das esperas. Sessões HIL
  usam simulações temporárias, sem depurador físico.
- `tc275_transfers`: CAN, GPIO,
  erros do scanner e política de falha do ADC na demo de acelerador.
- `linum_transfers`: DMA, QSPI
  com 12/13/16 bytes, FIFO incompleta, timeout, abort e recuperação.
- `portable`: compile os servidores
  de `../ulmk_userspace_drivers/classes/pwm/` e `classes/i2c/`
  com os backends de cada placa. Ambos aguardam uma resposta de partida antes
  de publicar o endpoint. Um codec por classe não implica limites físicos
  idênticos. Verifique IRQs, cache e temporização nas placas.

## Projete para falhas de partida e interrupções tardias

A raiz cria um servidor por controlador e delega só os recursos necessários.
Um TID válido identifica uma thread, não comprova o funcionamento do dispositivo.
Diferencie preparação, criação da thread e prontidão. A raiz deve bloquear
quando o servidor precisar executar. Em caso de falha, informe o chamador,
libere os recursos possíveis e invalide IDs antigos antes de tentar de novo.
Teste falhas de mapeamento, vínculo e concessão, além da falta de dependências.

Associe IRQs a notificações. Arme o evento antes de disparar a transferência,
preserve uma conclusão antecipada, confira o resultado, limpe a causa e
confirme a IRQ na ordem exigida pelo controlador. Use um prazo único com
unidade explícita. Timeout não cancela o DMA: pare o canal e descarte eventos
antigos antes de reutilizá-lo. Teste dois pedidos com uma IRQ tardia entre eles.

Para uma exceção por latência, veja a demo de timer do TC275.
O callback privilegiado rearma o timer e retorna `true` para o kernel confirmar
a IRQ e sinalizar a notificação. Não faça syscalls, chamadas ao fabricante,
laços, logs nem manutenção de cache ali. A thread de usuário trata os LEDs.

## Defina quem controla os buffers de DMA

Documente direção, alinhamento, tamanho e vida útil de cada buffer. Termine
as escritas da CPU e faça a limpeza de cache e a barreira necessárias antes
de entregar o buffer ao DMA. Espere a conclusão e faça a invalidação exigida
antes de consumir os bytes recebidos. A conclusão do DMA não significa que
o barramento está livre. Confira o estado do periférico e os erros antes de
responder. Teste se um resultado antecipado é preservado até o consumo e se
um timeout afeta o próximo pedido. Só a placa confirma o comportamento real
do cache e das IRQs.

A seguir: [Porte o sistema para outra placa](../porting/index.md).
