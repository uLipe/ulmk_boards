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
e `ulmk/resources.h`. A Linum deixa o bloco `MEMORY` a cargo desse gerador.
Sem a árvore da placa, forneça o bloco diretamente, como no
[mapa do P4](../../../esp32p4_ev_function/memory.ld). Não declare um banco
duas vezes. Confira `KERNEL_FLASH`, `KERNEL_RAM`, `SHARED_RAM` e `PERIPH`
no manual do chip. Mantenha os cabeçalhos de boot e os ajustes de seções
na placa, como os [vetores do P4](../../../esp32p4_ev_function/vectors.ld.in).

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
A Linum usa `ulmk_sleep_ms()` para esperar e TIM2 só para medir o tempo.
Para eventos de periférico, arme o evento e aguarde uma notificação,
sem consultar um contador em laço. Se o chip tiver
matriz de interrupções, use `ULMK_CONFIG_BOARD_IRQ_CTRL` e implemente os
[hooks de conexão e desconexão](../../../esp32p4_ev_function/board_irq.c)
para rotear a linha no momento da associação. Mantenha o tick, as
interrupções entre núcleos e as de periféricos no mesmo nível de prioridade.
O escalonamento ocorre na saída da trap ou da interrupção.

## 4. Adicione um driver e depois aumente a carga

Registre um único [componente raiz](../../../witte_linum/components/board_qspi_jedec/CMakeLists.txt)
em `components/`. Siga o [contrato cliente/servidor](../developer-guide/index.md).
Confira a primeira resposta, a segunda e o caso de erro. Repita as demos
originais de console e temporização se mudar clocks ou pinos compartilhados.
Só então acrescente buffers externos, manutenção de cache e adaptadores de tela.

Para vários núcleos, prepare as pilhas secundárias e uma interrupção real
entre núcleos antes de habilitar `--enable-smp`. Compare com a
[partida do P4](../../../esp32p4_ev_function/board_smp.c). Verifique se um
núcleo consegue acordar uma thread no outro quando este está ocioso. Uma
consulta em laço no idle esconderia a falta da interrupção. Registre o
comando de build, as ligações, o sinal de sucesso e a recuperação de cada caso.

A seguir: [Referência de comandos e código](../reference/index.md).
