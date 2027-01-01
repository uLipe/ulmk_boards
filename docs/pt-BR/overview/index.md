# O que muda quando você troca de placa?

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/overview/index.md)

Compare `board_blinky` na Linum e no TC275.
Na primeira, pisca um LED verde. No segundo, dois LEDs se revezam enquanto
o console aceita comandos. O nome escolhe o experimento, não a implementação.

## Escolha pelo que você consegue observar

| Kit | Primeira observação | Experimento seguinte | Núcleos |
|---|---|---|---|
| [TC275 Lite](../../../tc275_lite/README.pt-BR.md) | Prompt na serial USB, comando `status` | Eco interno de CAN, depois uma thread por núcleo | 1 ou 3 TriCore |
| [Linum](../../../witte_linum/README.pt-BR.md) | LED verde e console em memória via J-Link | Verificar a RAM externa antes de desenhar na tela | 1 Cortex-M7 |

## Do reset à aplicação

`ulmk` fornece o kernel, a partida da arquitetura e as ferramentas de build.
`ulmk_boards` fornece o pacote de suporte da placa (BSP) e as demos de
hardware. Acrescente `ulmk_userspace_drivers` para perfis de dispositivos e
clientes tipados, e `ulmk_apps` para aplicações compartilhadas, exemplos de
FreeRTOS ou testes em silício. Cada imagem tem uma única raiz.

Após o reset, o código privilegiado prepara a memória e os clocks antes que
o ambiente C esteja pronto. Os serviços da placa partem mais tarde, em
`ulmk_root_thread(info)`, a primeira thread em espaço de usuário.
O componente escolhido fornece esse ponto de entrada, sem `main()` nem um
segundo kernel.

## Mapa do sistema

Acompanhe um pedido PURE da aplicação até o servidor, passando pelo cliente
da classe. A classe implementa o laço de mensagens. Só o backend do BSP, na
thread servidora, acessa o controlador. O perfil seleciona as instâncias.

![Que partes do serviço da placa executam em espaço de usuário](../../assets/diagrams/bsp_architecture.pt-BR.png)

[Fonte Draw.io](../../assets/diagrams/bsp_architecture.pt-BR.drawio)

## Onde roda o driver?

Um único executável não significa uma única pilha de chamadas. O cliente
envia uma mensagem à thread servidora que controla o periférico. O kernel
entrega mensagens e notificações de interrupção; o servidor trata a
transferência e responde. O perfil da imagem seleciona dispositivos lógicos
do DTS. A raiz inicia as dependências e publica o registro. Um cliente PURE
resolve o nome localmente e envia os pedidos diretamente ao servidor, sem
acessar registradores.

Comece com um núcleo, uma thread raiz e um sinal visível. Assim você tem
uma imagem de referência para recuperar a placa se o próximo periférico
não responder.

A seguir: [Compile, grave e acompanhe o primeiro boot](../getting-started/index.md).
