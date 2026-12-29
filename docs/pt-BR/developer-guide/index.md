# Implemente uma chamada de driver em espaço de usuário

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/developer-guide/index.md)

Vamos ler os três bytes de identificação da flash serial da Linum. A
aplicação tem um vetor de destino, o controlador tem uma FIFO e só o
servidor precisa saber onde ficam os registradores. Para a aplicação,
a chamada é síncrona, embora uma interrupção conclua a leitura.

![O cliente envia o pedido por um endpoint. O servidor inicia a transferência, espera a notificação da interrupção e responde à aplicação.](../../assets/diagrams/driver.pt-BR.png)

[Fonte Draw.io](../../assets/diagrams/driver.pt-BR.drawio)

O diagrama mostra a ordem usual: limpe o evento no dispositivo e depois
confirme a interrupção na linha. Na Linum, a leitura da FIFO da flash é
uma etapa separada. Observe as duas confirmações em `wait_tc` mais adiante.

## Inicie o servidor antes da chamada

A [thread raiz da demo JEDEC](../../../witte_linum/components/board_qspi_jedec/src/root_thread.c)
inicia os serviços da placa, chama `qspi_init(0u)` e confere o ID da thread.
A [implementação do servidor](../../../witte_linum/drivers/qspi/src/server.c)
cria um endpoint para pedidos e uma notificação para o fim da transferência.
São objetos distintos: o cliente envia o pedido; o kernel sinaliza a
notificação quando o hardware gera a interrupção.

`ulmk_irq_bind_hw` associa a linha **5** da placa ao bit **0** da notificação.
A origem **92** do NVIC usa a codificação de [board_config.h](../../../witte_linum/board_config.h).
`qspi_init` habilita a linha, cria uma thread `ULMK_PRIV_DRIVER` e concede
`ULMK_CAP_MAP_PERIPH` e `ULMK_CAP_IRQ`. O ID devolvido é o dessa thread.
Inicie as dependências na raiz. Não crie outro servidor dentro de um
servidor já em execução.

## Defina a mensagem antes de acessar os registradores

A [API pública](../../../witte_linum/drivers/qspi/include/qspi.h) expõe
`qspi_cmd_read`. A demo usa `qspi_cmd_read_dbg` para obter mais dados de
diagnóstico. As duas funções usam o mesmo [rótulo interno](../../../witte_linum/drivers/qspi/src/qspi_internal.h).
Para este pedido, o formato é:

| Campo | Pedido | Resposta |
|---|---|---|
| `label` | `QSPI_MSG_CMD_READ` | `0` |
| `words[0]` | `0x9F` (ler ID) | Código de retorno com sinal |
| `words[1]` | `3` bytes | Valor do registrador de estado |
| `words[2]` | Sem uso | Bytes do ID, primeiro byte nos bits 7:0 |
| `words[5]` | Sem uso | Valor do registrador de controle |

O [cliente](../../../witte_linum/drivers/qspi/src/client.c) rejeita um destino
nulo ou um tamanho fora do intervalo de 1 a 16. Chama `ulmk_ep_call`,
confere primeiro o resultado do transporte e só extrai os bytes se a
operação também teve sucesso. O ponteiro fica com o chamador. Em mensagens
novas, reserve campos distintos para diagnóstico e dados: aqui `words[5]`
se sobrepõe aos bytes 13 a 16 de uma resposta longa. A leitura de três
bytes não usa esse espaço.

## Conclua o pedido no servidor

1. `qspi_server` mapeia o controlador com `ULMK_MMAP_PERIPH`, configura
   os pinos e recebe a mensagem e o ID do remetente via `ulmk_ep_recv`.
   Valide o rótulo e o tamanho de novo, mesmo que o cliente já tenha validado.
2. Para `0x9F`, `do_cmd_read` reinicia e acorda a flash, grava `3 - 1` no
   registrador de tamanho e inicia uma leitura indireta.
3. `wait_tc` confirma a interrupção antes e depois de `ulmk_notif_wait`
   e verifica a flag de fim de transferência. A notificação acorda a thread,
   mas não traz o resultado. Neste controlador, a flag fica ativa até a
   leitura da FIFO.
4. O servidor empacota os três bytes e chama `ulmk_ep_reply(sender, &reply)`.
   A raiz imprime os bytes e confere o fabricante. Se aparecer apenas `TC OK`,
   confira a flash e os pinos antes de mudar a rota da interrupção.

## Teste o formato IPC sem a placa

Mantenha o empacotamento dos bytes e a validação dos tamanhos no cabeçalho
privado do driver. O cliente chama o endpoint; o servidor decodifica o
pedido antes de acionar o controlador. O formato varia entre os drivers:

| Driver | Pedido | Resposta em caso de sucesso |
|---|---|---|
| [CAN do TC275](../../../tc275_lite/drivers/can/src/can_internal.h) | SEND: ID, DLC e duas palavras de dados | RECV: status, ID com DLC a partir do bit 16 e duas palavras de dados |
| [I2C do TC275](../../../tc275_lite/drivers/i2c/src/i2c_internal.h) | Endereço, tamanho e até 8 bytes | Contagem de bytes e dados a partir da palavra 1 |
| [SPI do P4](../../../esp32p4_ev_function/drivers/spi/src/_spi.h) | Tamanho, palavra reservada e 1 a 16 bytes | Status e dados a partir da palavra 1 |
| [I2C da Linum](../../../witte_linum/drivers/i2c/src/i2c_internal.h) | Endereço, tamanhos e dados a partir da palavra 2 | Status, palavra reservada e até 16 bytes a partir da palavra 2 |

Na Linum, `i2c_writeread` envia um único pedido (1 a 4 bytes de escrita,
1 a 16 de leitura). O servidor aguarda o STOP antes de iniciar a leitura.
Se a escrita falhar, o pedido termina ali. O [cliente DMA](../../../witte_linum/drivers/dma/src/client.c)
divide uma escrita de 16 bytes em duas mensagens LOAD de 12 e 4 bytes
antes de armar o canal. No TC275, `i2c_writeread` faz duas chamadas IPC.

Execute os [testes de codecs](../../../tests/ipc_codecs/Makefile) na raiz
de `ulmk_boards`, com `ulmk` no mesmo diretório pai:

```bash
docker run --rm --network none --tmpfs /tmp:exec \
  -v "$PWD:/ulmk_boards:ro" -v "$PWD/../ulmk:/ulmk:ro" \
  -w /ulmk_boards/tests/ipc_codecs ulipe-microkernel:dev \
  make BUILD=/tmp/codecs clean gen_config all run
```

Os testes usam os clientes IPC reais e um endpoint simulado. O teste da
Linum também executa o despacho do I2C com registradores em RAM. Verifique
nas placas a entrega das IRQs, a coerência de cache do DMA e os tempos dos
sinais elétricos.

## Adapte o modelo

Com vários controladores, indexe estado, endpoints e threads por instância;
veja o [servidor UART do P4](../../../esp32p4_ev_function/drivers/uart/src/server.c).
Confira cada alocação, concessão, mapeamento e vínculo de interrupção.
Defina como desfazer uma partida incompleta e devolver erros de timeout ao
cliente bloqueado. Exercite um tamanho inválido, uma falha de inicialização
e duas leituras seguidas: a segunda revela se a linha ficou sem rearme.

Prefira a notificação à consulta repetida de registradores. Uma exceção
rara é um prazo de hardware menor que o tempo para acordar uma thread:
a [atualização da tela do P4](../../../esp32p4_ev_function/drivers/dsi/src/dsi_fb.c)
usa `ulmk_irq_attach_hw` para revalidar o descritor e reiniciar o DMA.
Durante a transmissão, `true` pede ao kernel que confirme a interrupção e
sinalize a notificação. Nesse callback privilegiado, não faça syscalls,
logs, laços, chamadas à ROM nem manutenção de cache. Deixe o processamento
do quadro com o servidor em espaço de usuário.

A seguir: [Porte o sistema para outra placa](../porting/index.md).
