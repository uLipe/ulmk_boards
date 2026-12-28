# O que muda quando você troca de placa?

[![Read this documentation in English](../../assets/icons/en.svg)](../../en/overview/index.md)

Na Linum, `board_blinky` pisca um LED verde. No P4, alterna o nível do
pino da luz de fundo. No TC275, dois LEDs se revezam enquanto o console
aceita comandos. O nome escolhe o experimento; a placa escolhe a implementação.
Compare as threads raiz da [Linum](../../../witte_linum/components/board_blinky/src/root_thread.c),
do [P4](../../../esp32p4_ev_function/components/board_blinky/src/root_thread.c) e
do [TC275](../../../tc275_lite/components/board_blinky/src/root_thread.c).

## Escolha pelo que você consegue observar

| Kit | Primeira observação | Experimento seguinte | Núcleos |
|---|---|---|---|
| [TC275 Lite](../../../tc275_lite/README.pt-BR.md) | Prompt na serial USB, comando `status` | Eco interno de CAN, depois uma thread por núcleo | 1 ou 3 TriCore |
| [Linum](../../../witte_linum/README.pt-BR.md) | LED verde e console em memória via J-Link | Verificar a RAM externa antes de desenhar na tela | 1 Cortex-M7 |
| [P4 Function EV](../../../esp32p4_ev_function/README.pt-BR.md) | Mensagens periódicas na serial, mesmo sem o jumper da luz de fundo | Comparar dois controladores SPI e depois experimentar a tela | 1 ou 2 RISC-V |

## Do reset à aplicação

Três repositórios lado a lado contribuem para um único executável. `ulmk`
contém o kernel, o código de partida da arquitetura e a ferramenta de build.
`ulmk_boards` fornece o pacote de suporte da placa (BSP), inclusive as demos
específicas do hardware. `ulmk_apps` traz componentes portáveis, classes de
dispositivo e casos para execução em silício. O firmware roda no kit; nos
dois alvos que usam a toolchain do contêiner, o contêiner só faz a compilação.

Após o reset, o código privilegiado prepara a memória e os clocks antes que
o ambiente C esteja pronto. Compare a [partida do hardware](../../../witte_linum/board_init.c)
com os [serviços da placa](../../../witte_linum/board_services.c): estes
partem de `ulmk_root_thread(info)`, a primeira thread em espaço de usuário.
O componente escolhido fornece esse ponto de entrada, sem `main()` nem um
segundo kernel.

## Mapa do sistema

Exemplo de organização. A lista de serviços e as regiões de memória dependem da configuração.

![Que partes do serviço da placa executam em espaço de usuário](../../assets/diagrams/bsp_architecture.pt-BR.png)

[Fonte Draw.io](../../assets/diagrams/bsp_architecture.pt-BR.drawio)

## Onde roda o driver?

Um único executável não significa uma única pilha de chamadas. O cliente
envia uma mensagem à thread servidora que controla o periférico. O kernel
entrega mensagens e notificações de interrupção; o servidor trata a
transferência e responde. Um cliente portável também pode abrir um nome
como `/dev/disp0`. A placa [registra um adaptador](../../../esp32p4_ev_function/board_devices.c)
para esse nome, e o cliente não precisa saber como os pixels chegam à tela.

Comece com um núcleo, uma thread raiz e um sinal visível. Assim você tem
uma imagem de referência para recuperar a placa se o próximo periférico
não responder.

A seguir: [Compile, grave e acompanhe o primeiro boot](../getting-started/index.md).
