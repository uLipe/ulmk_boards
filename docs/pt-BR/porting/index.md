# Porte o sistema para outra placa

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/porting/index.md)

Comece com um chip cuja arquitetura o ulmk já suporta. O port da placa
descreve memória, clocks, ligações e serviços. Para um conjunto de instruções
ou uma sequência de retorno de trap novos, primeiro é preciso portar a
camada de arquitetura do kernel.

## 1. Obtenha o mapa de link antes de mexer no alvo

Crie uma pasta ao lado das placas existentes. Use como guia a arquitetura
mais próxima, sem copiar os endereços dela. Comece por estes arquivos:

| Entrada | Decisões |
|---|---|
| [board.cmake](../../../witte_linum/board.cmake) | Defina `UL_BOARD_ARCH`, `ULMK_BOARD_CPU`, fontes, diretórios de inclusão e flags do compilador. Confira a ABI de ponto flutuante. |
| [board_config.h](../../../witte_linum/board_config.h) | Defina o número de núcleos, clocks, interrupções, pinos e tamanhos dos mapeamentos. Comece com um núcleo ativo. |
| [memory.ld](../../../witte_linum/memory.ld) | Reserve pilhas, defina o alinhamento e os recursos da arquitetura. Desconte a memória reservada pelo boot. |
| [dts/board.dts](../../../witte_linum/dts/board.dts) | Nomeie os bancos físicos, atribua IDs estáveis e tipos aos recursos exportados e marque os que exigem uma verificação na partida. |

Com `dts/board.dts`, o build do kernel gera `resources.ld`, `resources.c`
e `ulmk/resources.h`. Não duplique um banco de memória gerado. Veja um exemplo
de seção específica no [cabeçalho de boot do TC275](../../../tc275_lite/bmhd.ld.in).
Confira endereços físicos, clocks, pinos e interrupções no manual do chip.
O DTS descreve hardware, não caminhos de fontes nem política da aplicação.
Compare IDs, bases e tamanhos gerados com cada janela solicitada. Na Linum,
DMA1 e DMAMUX1 são recursos distintos: não autorize uma janela única para
ambos só porque os registradores são adjacentes.

## 2. Chegue à thread raiz com um núcleo

Mantenha as interrupções desligadas e limite `ulmk_board_init()` aos
pré-requisitos, como latência da flash, clocks e memória. A função roda
antes da cópia de `.data` e da limpeza de `.bss`: nada de globais
inicializadas, syscalls ou criação de servidores. Para RAM opcional,
registre o resultado da verificação fora da área que será zerada e informe
a disponibilidade por `ulmk_board_ready_resources()`, como na
[partida da Linum](../../../witte_linum/board_init.c). Se a verificação
falhar, a raiz não deve receber um descritor utilizável.

Implemente os hooks obrigatórios da placa com símbolos fortes. Habilite os
opcionais por configuração. Um [hook de printk](../../../tc275_lite/board_printk_stub.c)
silencioso é uma decisão sobre o console, não motivo para criar um símbolo
fraco. Implemente os serviços e o console de que a primeira aplicação
precisa. Em `ulmk/`, substitua `my_board` pelo nome do novo diretório:

```bash
python3 tools/dev.py build --board ../ulmk_boards/my_board \
    --clean --no-components --component hello_world
```

Confira o endereço de entrada, os segmentos de carga e os limites das
pilhas. Prepare um gravador específico que verifique a imagem e retome a
execução. Documente como recuperar o alvo **antes** da primeira gravação.

## 3. Verifique a temporização e a entrega de interrupções

Alterne uma saída periodicamente com um [serviço de temporização](../../../witte_linum/board_timer.c).
Nos dois kits, `board_timer_sleep_us()` arredonda para cima em milissegundos
inteiros (mínimo de um) e usa `ulmk_sleep_ms()`. Pedir 200 µs resulta em um
pedido de 1 ms, não em um prazo de 200 µs. A resolução do tick e o escalonamento
também afetam o despertar. Ativar o tick não concede acesso ao contador de
medição (STM0 no TC275, TIM2 na Linum). `board_timer_init()` ativa o tick mesmo
se o mapeamento falhar. Use `board_timer_map_clock()` na thread leitora autorizada
sem mapa herdado e `board_timer_sleep_us_checked()` para detectar erros de espera.

Arme o evento e bloqueie em uma notificação, sem consultar um contador em laço.
Se houver uma matriz de interrupções, roteie as linhas na associação pelos
hooks de IRQ da placa. Mantenha o tick, as interrupções entre núcleos e as de
periféricos no mesmo nível de prioridade. O escalonamento ocorre na saída da
trap ou da interrupção.

## 4. Adicione um driver e depois aumente a carga

Registre um único [componente raiz](../../../witte_linum/components/board_qspi_jedec/CMakeLists.txt)
em `components/`. Siga o [contrato cliente/servidor](../developer-guide/index.md).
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

- [TC275](../../../tc275_lite/deps/README.pt-BR.md): prefira funções iLLD compatíveis,
  depois auxiliares Std ou inline e então definições de registradores IFX.
  Confira dependências de `mfcr` e EndInit antes de usar uma rotina em userspace.
- [Linum](../../../witte_linum/deps/README.pt-BR.md): prefira STM32Cube LL. Considere
  a HAL só se não assumir o SysTick, bloquear internamente ou depender de callbacks
  ausentes. O pacote não oferece LL dedicado a QSPI; use campos CMSIS Device
  quando não houver operação compatível.
- Para acessos manuais, registre operação, contexto, API descartada, motivo,
  alternativa e teste. No boot inicial, não dependa de globais inicializadas.

Os contratos portáveis ficam em `../ulmk_userspace_drivers/classes/`.
Compare `pwm/_hardware.h` com os dois backends. O [backend do TC275](../../../tc275_lite/drivers/pwm/src/hardware.c)
usa clock fixo, assume 1 kHz para frequência zero e limita o duty a 1000.
O [backend da Linum](../../../witte_linum/drivers/pwm/src/hardware.c) usa prescaler
e rejeita essas entradas. Teste canais independentes, arredondamento e duty de
0 e 100% em cada um. Para I2C, consulte `i2c/_hardware.h`.
Teste limites de tamanho, NACK, perda de arbitragem
e recuperação. STOP seguido de START não equivale a repeated START. Registre à
parte os resultados físicos: kit, build, ligações, marcador e recuperação. Um
scanner sem dispositivo não prova uma transferência com sucesso; GPIO exige
apertar o botão e CAN externo precisa de outro nó. Sem o kit, o HIL da Linum
continua pendente.

### Como verificar cada port

Os links apontam para as operações de hardware. O cliente, o codec e o
servidor de cada classe ficam em `ulmk_userspace_drivers/classes/`.
Os arquivos `server.c` locais configuram e iniciam as instâncias.
Confira os caminhos em [TC275](../../../tc275_lite/dts/board.dts) e
[Linum](../../../witte_linum/dts/board.dts).

| Classe ou serviço | TC275 Lite | Witte Linum | Verificação |
|---|---|---|---|
| ADC | [adc](../../../tc275_lite/drivers/adc/src/hardware.c) | [adc](../../../witte_linum/drivers/adc/src/hardware.c) | `board_adc_pot`, `bindings-linum` |
| CAN | [can](../../../tc275_lite/drivers/can/src/hardware.c) | [can](../../../witte_linum/drivers/can/src/hardware.c) | `tc275_transfers`, `linum_native` |
| GPIO | [gpio](../../../tc275_lite/drivers/gpio/src/hardware.c) | [gpio](../../../witte_linum/drivers/gpio/src/hardware.c) | `bindings-tc`, `bindings-linum` |
| I²C | [i2c](../../../tc275_lite/drivers/i2c/src/hardware.c) | [i2c](../../../witte_linum/drivers/i2c/src/hardware.c) | `ipc_codecs`, `portable` |
| INPUT | [button](../../../tc275_lite/drivers/button/src/hardware.c) | [touch](../../../witte_linum/drivers/touch/src/hardware.c) | `gpio_led_notify`, `board_touch_xy` |
| PWM | [pwm](../../../tc275_lite/drivers/pwm/src/hardware.c) | [pwm](../../../witte_linum/drivers/pwm/src/hardware.c) | `board_pwm_led`, `board_pwm_buzzer` |
| SCREEN | — | [display](../../../witte_linum/drivers/display/src/hardware.c) | `display_hello`, `display_touch`, `lvgl_benchmark` |
| SPI | — | — | `tests/conformance/spi` (2 CS) |
| CUSTOM | — | [qspi](../../../witte_linum/drivers/qspi/src/hardware.c) | `board_qspi_jedec`, `linum_transfers` |
| Pinmux | [pinmux](../../../tc275_lite/drivers/pinmux/src/hardware.c) | [pinmux](../../../witte_linum/drivers/pinmux/src/hardware.c) | `driver_unit`, `linum_native` |
| DMA | — | [dma](../../../witte_linum/drivers/dma/src/hardware.c) | `linum_transfers` |
| GPSR | [gpsr](../../../tc275_lite/drivers/gpsr/src/_hardware.h) | — | `drivers/gpsr/tests`, AMP |

O traço indica que não há driver físico desse tipo. O build compila as nove
classes nos dois alvos. SPI usa um controlador simulado com dois dispositivos;
a flash QUADSPI não é um barramento SPI genérico. Pinmux, DMA e GPSR usam
`services/`, sem caminhos públicos. Execute `bash tests/run-docker.sh`
no host para as suítes do BSP. Em `ulmk_userspace_drivers`, execute
`make -C tests/profiles gen_config run examples` no contêiner para verificar
as imagens e os consumidores do SDK. Isso não substitui HIL.

A seguir: [Referência de comandos e código](../reference/index.md).
