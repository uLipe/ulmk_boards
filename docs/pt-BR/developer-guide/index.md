# Implemente uma chamada de driver em espaço de usuário

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/developer-guide/index.md)

Vamos ler os três bytes de identificação da flash serial da Linum. A
aplicação tem um vetor de destino, o controlador tem uma FIFO e só o
servidor precisa saber onde ficam os registradores. Para a aplicação,
a chamada é síncrona, embora uma interrupção conclua a leitura.

![O cliente envia o pedido por um endpoint. O servidor inicia a transferência, espera a notificação da interrupção e responde à aplicação.](../../assets/diagrams/driver.pt-BR.png)

[Fonte Draw.io](../../assets/diagrams/driver.pt-BR.drawio)

## Inicie o servidor antes da chamada

A [raiz da demo JEDEC](../../../witte_linum/components/board_qspi_jedec/src/root_thread.c)
chama `ulmk_device_manager_init(info)` com o perfil `qspi0` e verifica
`ulmk_device_open("/dev/qspi0", &flash)`. Ao contrário de um dispositivo PURE,
esse [dispositivo personalizado](../../../witte_linum/dts/board.dts) atende `OPEN` genérico. O
[servidor](../../../witte_linum/drivers/qspi/src/server.c) recebe apenas o
recurso QSPI, `ULMK_CAP_MAP_PERIPH` e `ULMK_CAP_IRQ`. A raiz bloqueia em uma
mensagem de partida. O servidor mapeia o controlador, solicita os pinos por
pinmux e associa a IRQ **5** da placa (origem NVIC **92**) ao bit **0** de
uma notificação. Veja [board_config.h](../../../witte_linum/board_config.h).
Só depois de uma resposta de sucesso o endpoint fica disponível aos clientes.
Não repita a inicialização do gerenciador após uma falha parcial.

## Defina a mensagem antes de acessar os registradores

A demo chama `ulmk_ioctl` com [QSPI_IOCTL_JEDEC](../../../witte_linum/drivers/qspi/include/qspi.h).
O próprio servidor do controlador executa `ulmk_dev_serve`. Seu callback
envia `0x9F` e lê três bytes. A resposta usa quatro palavras:

| Palavra | Significado |
|---|---|
| 0 | Código de retorno com sinal |
| 1 | Três bytes do ID, primeiro byte nos bits 7:0, válidos em caso de sucesso |
| 2, 3 | Valores dos registradores de estado (`SR`) e controle (`CR`) |

O cliente nativo independente usa outro [rótulo interno](../../../witte_linum/drivers/qspi/src/qspi_internal.h).
Na leitura por comando nativo, o formato é:

| Campo | Pedido | Resposta |
|---|---|---|
| `label` | `QSPI_MSG_CMD_READ` | Valor do registrador de controle (`CR`) |
| `words[0]` | `0x9F` (ler ID) | Código de retorno com sinal |
| `words[1]` | `3` bytes | Valor do registrador de estado |
| `words[2]` | Sem uso | Bytes do ID, primeiro byte nos bits 7:0 |
| `words[3..5]` | Sem uso | Demais dados nas respostas longas, até 16 bytes no total |

O [cliente](../../../witte_linum/drivers/qspi/src/client.c) rejeita destino nulo
ou tamanho fora do intervalo de 1 a 16. Confere `ulmk_ep_call` primeiro e só
copia dados se a operação tiver sucesso. O ponteiro de destino fica no cliente.
Usar o rótulo da resposta para `CR` preserva os bytes 13 a 16 para dados.

## Conclua o pedido no servidor

1. O servidor valida o pedido de novo. O [backend](../../../witte_linum/drivers/qspi/src/hardware.c)
   usa campos CMSIS Device: o CubeH7 não oferece LL dedicado ao QUADSPI e até
   `HAL_QSPI_Command_IT` consulta BUSY em laço com `HAL_GetTick`.
2. Para `0x9F`, o backend reinicia e acorda a flash antes da leitura. Limpa
   eventos antigos, grava o tamanho menos um e dispara a transferência.
3. Cada transferência espera até 100 ms por notificação de IRQ. Confira o fim,
   os erros e a contagem de bytes da FIFO, esvazie a FIFO, limpe a causa, faça
   uma barreira e confirme a IRQ. Se a recuperação exigir abortar a operação,
   a espera é de 10 ms. Nenhum dos prazos limita o pedido inteiro com vários comandos.
4. O servidor devolve status e diagnósticos, além dos bytes em caso de sucesso.
   A raiz confere o fabricante. `TC OK` não comprova que o ID foi reconhecido.

## Teste o formato IPC sem a placa

Mantenha o empacotamento dos bytes e a validação dos tamanhos no cabeçalho
privado do driver. O cliente chama o endpoint; o servidor decodifica o
pedido antes de acionar o controlador. O formato varia entre os drivers:

| Driver | Pedido | Resposta em caso de sucesso |
|---|---|---|
| [CAN do TC275](../../../tc275_lite/drivers/can/src/can_internal.h) | SEND: ID, DLC e duas palavras de dados | RECV: status, ID com DLC a partir do bit 16 e duas palavras de dados |
| [I2C do TC275](../../../tc275_lite/drivers/i2c/src/i2c_internal.h) | Endereço, tamanho e até 8 bytes | Contagem de bytes e dados a partir da palavra 1 |
| [I2C da Linum](../../../witte_linum/drivers/i2c/src/i2c_internal.h) | Endereço, tamanhos e dados a partir da palavra 2 | Status, palavra reservada e até 16 bytes a partir da palavra 2 |

Na Linum, `i2c_writeread` envia um único pedido (1 a 4 bytes de escrita,
1 a 16 de leitura). O servidor aguarda o STOP antes de iniciar a leitura.
Se a escrita falhar, o pedido termina ali. O [cliente DMA](../../../witte_linum/drivers/dma/src/client.c)
divide uma escrita de 16 bytes em duas mensagens LOAD de 12 e 4 bytes
antes de armar o canal. No TC275, `i2c_writeread` faz duas chamadas IPC.

Execute os [testes de codecs](../../../tests/ipc_codecs/Makefile) na raiz
de `ulmk_boards`, com `ulmk` e `ulmk_userspace_drivers` no mesmo diretório pai:

```bash
docker run --rm --network none --tmpfs /tmp:exec \
  -v "$PWD:/ulmk_boards:ro" -v "$PWD/../ulmk:/ulmk:ro" \
  -v "$PWD/../ulmk_userspace_drivers:/ulmk_userspace_drivers:ro" \
  -w /ulmk_boards/tests/ipc_codecs ulipe-microkernel:dev \
  make ULMK=/ulmk BUILD=/tmp/codecs clean gen_config all run
```

Os testes de codecs usam clientes reais e endpoints simulados. Na Linum,
o despacho do I2C usa uma fase de hardware simulada. Com as dependências dos
dois fabricantes instaladas, substitua `ipc_codecs` pelo diretório de cada suíte
abaixo no mesmo comando:

- [Partida das placas](../../../tests/board_start/Makefile): clocks, sondagem de
  recursos, mapas do timer e arredondamento das esperas. [Sessões HIL](../../../tests/hil_sessions/Makefile)
  usam simulações temporárias, sem depurador físico.
- [Transferências do TC275](../../../tests/tc275_transfers/Makefile): CAN, GPIO,
  erros do scanner e política de falha do ADC na demo de acelerador.
- [Transferências da Linum](../../../tests/linum_transfers/Makefile): DMA, QSPI
  com 12/13/16 bytes, FIFO incompleta, timeout, abort e recuperação.
- [Drivers portáveis](../../../tests/portable/Makefile): compile os servidores
  de `../ulmk_userspace_drivers/classes/pwm/` e `classes/i2c/`
  com os backends de cada placa. Ambos aguardam uma resposta de partida antes
  de publicar o endpoint. Isso não implica formatos IPC nem limites físicos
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

Para uma exceção por latência, veja a [demo de timer do TC275](../../../tc275_lite/components/board_irq_attach_blinky/src/root_thread.c).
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
