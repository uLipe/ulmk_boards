# AURIX TC275 Lite Kit: seu primeiro loopback CAN

[![Read this documentation in English](../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../README.pt-BR.md) · [Projetos de exemplo](components/README.pt-BR.md) · [Tutorial de drivers](drivers/README.pt-BR.md) · [Verificações em hardware](scripts/README.pt-BR.md)

Comece com `board_can_loopback` no kit Infineon `KIT_AURIX_TC275_LITE`
(`SAK-TC275TP-64F200W`). Um nó MultiCAN transmite um quadro e outro
o recebe dentro do chip. Basta o kit e um cabo USB de dados. Deixe o
barramento CAN externo desconectado. A cada par de linhas do console
você pode conferir os dados, mesmo se perder a mensagem de abertura.

Neste kit, o serviço de console em espaço de usuário envia o banner pelo
driver ASCLIN antes da primeira mensagem da aplicação. O banner completo
vem ativado por padrão, inclusive nos hosts AMP com `ULMK_CONFIG_DEBUG_PRINTK=0`.
O kernel não escreve na UART. O banner não ocupa espaço no log em RAM
usado nos testes em hardware.

## Compilar uma aplicação

1. Mantenha `ulmk`, `ulmk_boards` e `ulmk_userspace_drivers` lado a lado.
   Use Python 3 e Docker no host. O build desta demo dispensa USB e `ulmk_apps`.
   Acrescente `ulmk_apps` para FreeRTOS e testes de silício.
2. [Instale os headers TC27D](deps/README.pt-BR.md) uma vez neste checkout da placa.
3. Na **raiz de `ulmk`**, no host, execute:

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
python3 tools/dev.py build --board "$BOARD" --clean \
  --no-components --component board_can_loopback
```

A saída é `$ELF`, sem a extensão `.elf`. Se só quiser compilar, pare
aqui. `board.cmake` fornece o BSP, sem definir a entrada da
aplicação. O componente selecionado
fornece a única `ROOT_THREAD`. Por padrão a imagem roda na CPU0 (UP).

## Gravar e conferir o eco

**A gravação substitui a aplicação na PFlash.** Use uma sessão dedicada
no host Linux x86-64. O script recusa uma sessão OpenOCD ativa.
Conecte apenas este kit, [instale as ferramentas e inicie o TAS](scripts/README-openocd.pt-BR.md)
em outro terminal. Feche os depuradores e monitores seriais.

No terminal da compilação, identifique a VCOM USB do kit (interface 01).
Substitua `/dev/ttyUSB1` pela porta correta. Só grave após confirmar o
kit e o sucesso da compilação.

```bash
ls -l /dev/serial/by-id/
udevadm info -q property -n /dev/ttyUSB1
"$BOARD/scripts/flash.sh" "$ELF"
```

Aguarde `flash + start — done`. Abra essa VCOM em **115200 8N1**, por
exemplo com `python3 -m serial.tools.miniterm /dev/ttyUSB1 115200`
se tiver o pySerial instalado. Saia do miniterm com `Ctrl+]`.

![Console serial do TC275 com quadros CAN iguais na transmissão e na recepção](../docs/assets/animations/board-console.gif)

[Transcrição](../docs/assets/animations/board-console.txt) · Trecho real com pausas editadas.

Procure `tx id=0x321` seguido de `rx id=0x321`, ambos com `dlc=8`.
Compare os oito bytes: os quatro primeiros codificam a sequência, com o
byte menos significativo primeiro; os quatro últimos ficam em `CA FE BA BE`.
Espere cerca de cinco pares por segundo a 500 kbit/s. Isso verifica o
loopback interno e a recepção, sem validar a fiação ou a terminação externa.

Se não aparecer nada, confira a VCOM e a taxa serial antes de investigar
o CAN. Uma linha de transmissão sozinha não confirma a recepção. Para
erros como `can_send failed`, siga a chamada da thread raiz
até o backend MultiCAN. O kit usa um `console`
em espaço de usuário; o printk do kernel não produz saída.

## Escolher o próximo passo

Está seguindo os tutoriais comuns às placas? Continue com [primeiro boot e temporização dos LEDs](../docs/pt-BR/getting-started/index.md),
[captura automática de CAN](../docs/pt-BR/user-guide/index.md) ou [implementação de uma chamada de driver por IPC](../docs/pt-BR/developer-guide/index.md).

| Seu objetivo | Por onde começar |
|---|---|
| Alterar o exemplo ou usar outro periférico | [Componentes, pinagem e saídas esperadas](components/README.pt-BR.md) |
| Escrever um cliente ou portar uma aplicação | [Iniciar um driver e acompanhar o IPC](drivers/README.pt-BR.md) · [Perfis de dispositivos](components/README.pt-BR.md#migre-as-quatro-demos-do-device-manager) |
| Manter o BSP | [Memória, clocks e permissões](drivers/README.pt-BR.md#referência-de-hardware) · [Integração da iLLD](deps/README.pt-BR.md) · [Manual do kit](https://www.infineon.com/assets/row/public/documents/10/44/infineon-aurix-tc275-lite-kit-usermanual-en.pdf) |
| Investigar o boot ou a depuração | [Diagnóstico no host](scripts/README-openocd.pt-BR.md) · [Alvos OpenOCD](openocd/README.pt-BR.md) · [Manutenção dos patches](openocd/patches/README.pt-BR.md) |
| Validar uma imagem ou comparar latências | [Suíte UP/SMP em silício, placa e benchmarks](scripts/README.pt-BR.md) |
| Usar vários núcleos | [Um kernel nas CPUs 0/1/2 (SMP)](components/README.pt-BR.md#um-kernel-em-três-núcleos) · [Kernels independentes na CPU0 e na CPU2 (AMP)](amp/README.pt-BR.md) |

## Referência

- [`board.cmake`](board.cmake)
- [`components/board_can_loopback/CMakeLists.txt`](components/board_can_loopback/CMakeLists.txt) — componente selecionado
- [`components/board_can_loopback/src/root_thread.c`](components/board_can_loopback/src/root_thread.c) — thread raiz
- [`drivers/can/src/hardware.c`](drivers/can/src/hardware.c) — backend MultiCAN
- [`board_console.c`](board_console.c) — console
- [`board_printk_stub.c`](board_printk_stub.c) — printk do kernel
