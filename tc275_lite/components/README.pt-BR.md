# Projetos no TC275 Lite: de um comando serial a três núcleos

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto CAN](../README.pt-BR.md) · [Tutorial de drivers](../drivers/README.pt-BR.md) · [Procedimentos HIL](../scripts/README.pt-BR.md)

## Alterar o exemplo em execução

Depois do primeiro loopback, experimente mudar `PERIOD_US` na
[thread raiz do CAN](board_can_loopback/src/root_thread.c) de `200000u`
para `500000u`. Recompile e grave `board_can_loopback`. A sequência deve
avançar cerca de duas vezes por segundo; a taxa do barramento continua
em 500 kbit/s. Assim fica clara a diferença entre o ritmo da aplicação
e a configuração do controlador.

Para trocar de projeto, atribua a `APP` **um** dos nomes abaixo. Execute
no host, a partir de `ulmk`, com as [dependências](../deps/README.pt-BR.md)
instaladas. O caminho de saída é o mesmo. Só grave com o kit dedicado e
o [TAS ativo](../scripts/README-openocd.pt-BR.md): a gravação substitui
a aplicação na PFlash e pode encerrar outras sessões OpenOCD.

```bash
BOARD=../ulmk_boards/tc275_lite
ELF=../build/ulipe-tricore-tc275_lite/ulmk
APP=board_blinky
python3 tools/dev.py build --board "$BOARD" --clean \
  --no-components --component "$APP" &&
  "$BOARD/scripts/flash.sh" "$ELF"
```

Abra a VCOM em 115200 8N1 após a liberação da CPU. A mesma seleção vale
para `hello_world` (incluído no kernel) e `ping_pong` (no repositório
vizinho `ulmk_apps`). Cada um fornece sua thread raiz. Para um novo projeto
do kit, siga o [exemplo de registro](board_can_loopback/CMakeLists.txt)
com um `NAME` exclusivo, `src/root_thread.c` e `ROOT_THREAD`. A descoberta
dos componentes usa `ULMK_CHIP_DIR`. Reserve [amp](../amp/dual_ulmk/README.pt-BR.md)
para perfis com várias imagens.

## Interpretar os resultados na placa

| Componente e código | O que fazer e observar |
|---|---|
| [board_blinky](board_blinky/src/root_thread.c) | LED1/2 alternam a cada 100 ms. Envie `help`, `status`, `led1 on`, `led1 off`, `led2 on` ou `led2 off`. Procure `led1=` no estado. |
| [gpio_led_notify](gpio_led_notify/src/root_thread.c) | Pressione Button1 em P00.7 para inverter os LEDs. Apesar do nome, a aplicação amostra `gpio_get()` a cada 20 ms e dorme entre chamadas. P00.7 não tem entrada ERU. |
| [board_adc_pot](board_adc_pot/src/root_thread.c) | Gire o potenciômetro em AN0, VADC G0CH0. `pot raw=` varia a cerca de 5 Hz; o fundo de escala é 4095 e a estimativa de tensão usa 3300 mV. |
| [board_pwm_led](board_pwm_led/src/root_thread.c) | Observe rampas opostas de brilho de cerca de 4 s. GTM TOM0 CH12/13 controla P00.5/P00.6 em nível baixo ativo a 1 kHz, com ciclo de trabalho em milésimos. |
| [board_can_loopback](board_can_loopback/src/root_thread.c) | O nó 0 transmite ao nó 1, ambos em LBM. TX P20.8, RX P20.7 e `#NEN` do TLE9251 em P20.6 baixo continuam configurados. `loopback=0` seleciona a via externa e requer um barramento real. |
| [board_i2c_scanner](board_i2c_scanner/src/root_thread.c) | Use I2C0 a 100 kbit/s: SCL P15.4, SDA P15.5. Providencie pull-ups externos; o módulo do sensor pode já incluí-los. |
| [board_irq_attach_blinky](board_irq_attach_blinky/src/root_thread.c) | Somente UP. Procure `attach ok` e `heartbeat hits=` crescente. STM1 CMP0 é rearmado a cerca de 5 Hz; a thread acordada altera os LEDs. |
| [freertos_blinky](freertos_blinky/src/root_thread.c) e [freertos_sem_demo](freertos_sem_demo/src/root_thread.c) | A camada de compatibilidade `freertos` executa tarefas sobre o ulmk em espaço de usuário, sem outro RTOS. Confira os LEDs alternados ou `Task A` e `Task B got sem`. |

**Leitura da grade I2C:** o endereço zero fica em branco. De `0x01` a
`0x7f`, um endereço hexadecimal indica ACK e `--` indica falha na consulta,
como NACK. Após o primeiro timeout, as células restantes recebem `TO` sem
novas consultas. `found 0 device(s)` pode ser válido no barramento vazio;
uma linha de `TO` não prova que não há dispositivos.

**Escolha da interrupção:** para bordas, use `gpio_subscribe()` em um pino
da [tabela ERU](../drivers/gpio/src/server.c), como P00.4 (canal 2, seleção 2).
O GPIO trata EIFR e `SRC_SCUERU0`. Já o exemplo de attach usa um callback
confiável em modo supervisor. Ele só atende o timer e retorna `true` para
o kernel reconhecer a IRQ e sinalizar a notificação. Nunca chame o IPC dos
LEDs nesse callback. [board.cmake](../board.cmake) habilita
`ULMK_CONFIG_IRQ_ATTACH` por padrão; desabilitá-lo resulta em `ENOTSUP`.

## Comparar o mesmo periférico pelo caminho de dispositivo

Mantenha o kit e a entrada do teste. Compile o componente `_dm` equivalente
em uma imagem **separada**. A thread raiz registra um adaptador por meio
de [board_devices.c](../board_devices.c); clientes portáveis usam `ulmk_open`
e as APIs de classe sobre `ulmk_read`, `ulmk_write` ou `ulmk_ioctl`.
Os headers das classes vêm de `ulmk_apps/ulmk_device_classes`.

| Componente | Caminho | Comparação |
|---|---|---|
| [board_adc_pot_dm](board_adc_pot_dm/src/root_thread.c) | `/dev/adc0` | Compare `ulmk_adc_read()` com `adc_read()` para o canal 0. |
| [board_pwm_led_dm](board_pwm_led_dm/src/root_thread.c) | `/dev/pwm0` | A raiz chama `pwm_dm_bind_hw()` após a abertura, antes de configurar os dois canais. |
| [board_can_loopback_dm](board_can_loopback_dm/src/root_thread.c) | `/dev/can0` | Compare o quadro recebido com o enviado. |
| [gpio_led_notify_dm](gpio_led_notify_dm/src/root_thread.c) | `/dev/gpio0` | Ainda é preciso apertar o botão; a API dos LEDs continua específica da placa. |

## Um kernel em três núcleos

No mesmo terminal, substitua o passo de compilação por:

```bash
APP=smp_console_3cpu
python3 tools/dev.py build --board "$BOARD" --clean --enable-smp \
  --no-components --component "$APP" &&
  "$BOARD/scripts/flash.sh" "$ELF"
```

- [smp_console_3cpu](smp_console_3cpu/src/root_thread.c): procure mensagens
  periódicas nas **três CPUs** a cada 500 ms e nenhum alerta de afinidade.
- [smp_can_demo](smp_can_demo/src/root_thread.c): compare `CPU0 TX` com
  `CPU1 decoded seq` e confira os dois LEDs.
- [smp_tps_pwm](smp_tps_pwm/src/root_thread.c): gire o potenciômetro. CPU0
  e CPU1 pedem amostras a 10 Hz ao servidor da CPU2 e controlam saídas
  PWM complementares.

Em SMP, a CPU1 usa STM1 para seu tick. Não combine esse modo com o exemplo
de attach UP. Para capturas automáticas, use o [guia HIL](../scripts/README.pt-BR.md).
