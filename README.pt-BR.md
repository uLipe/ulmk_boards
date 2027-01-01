# ulmk em placas reais

[![Read this documentation in English](docs/assets/icons/en.svg)](README.md)

Comece fazendo uma luz piscar. Depois, envie um quadro e veja o que volta.
Este repositório reúne as definições de pinagem, os drivers e os exemplos
que permitem rodar o mesmo microkernel em dois kits.

## Escolha o kit

| Se você quer… | Abra o guia da placa |
|---|---|
| Acompanhar o experimento com quadros ou usar três núcleos | [Infineon AURIX TC275 Lite Kit](tc275_lite/README.pt-BR.md) |
| Controlar uma tela paralela e ler o toque com um único núcleo | [Witte Technology Linum](witte_linum/README.pt-BR.md) |

## Envie um quadro CAN

Mantenha `ulmk`, `ulmk_boards` e `ulmk_userspace_drivers` lado a lado.
Com Python 3, Docker e as [dependências do TC27D](tc275_lite/deps/README.pt-BR.md),
execute em **`ulmk/`** para compilar uma aplicação sem gravar a placa:

```bash
python3 tools/dev.py build --board ../ulmk_boards/tc275_lite \
    --clean --no-components --component board_can_loopback
```

Essa demo envia oito bytes em loopback interno. Depois de
[preparar a bancada](docs/pt-BR/getting-started/index.md), compare `tx id=0x321`
e `rx id=0x321` na UART do kit. A demo da **Linum** exige um barramento
físico entre dois controladores e usa `0x123`.

Para criar sua aplicação, comece com um byte. Esta é a função de troca
de `my_can`, um componente separado. A thread raiz inicia o gerenciador
de dispositivos, abre as duas referências e ajusta o filtro de recepção
para `FRAME_ID` (`0x321`) antes de chamar a função em userspace.

<!-- example: examples/my_can/root_thread.c#exchange -->
```c
static bool exchange(const ulmk_dev_t *sender, const ulmk_dev_t *receiver,
		     uint8_t seq)
{
	ulmk_can_frame_t tx = { .id = FRAME_ID, .dlc = 1u, .data = { seq } };
	ulmk_can_frame_t rx;
	int rc;

	rc = ulmk_can_send(sender, &tx);
	if (rc != ULMK_OK) {
		board_console_printf("send rc=%d\r\n", rc);
		return false;
	}
	board_console_printf("tx seq=%u\r\n", (uint32_t)seq);
	rc = ulmk_can_recv(receiver, &rx);
	if (rc != ULMK_OK) {
		board_console_printf("recv rc=%d\r\n", rc);
		return false;
	}
	if (rx.id != tx.id || rx.dlc != tx.dlc || rx.data[0] != seq) {
		board_console_puts("CAN mismatch\r\n");
		return false;
	}
	board_console_printf("matched seq=%u\r\n", (uint32_t)rx.data[0]);
	return true;
}
```

Só `matched seq=` confirma a comparação. Se aparecer apenas `tx`, o cliente
pode estar bloqueado na recepção. [Compile `my_can` para as duas placas](docs/pt-BR/user-guide/index.md)
sem hardware e depois confira um kit por vez.

## Leia em sequência

1. [O que a placa fornece](docs/pt-BR/overview/index.md)
2. [Compile, grave e acompanhe o primeiro boot](docs/pt-BR/getting-started/index.md)
3. [Escreva sua aplicação CAN](docs/pt-BR/user-guide/index.md)
4. [Acompanhe uma chamada de driver até a interrupção](docs/pt-BR/developer-guide/index.md)
5. [Porte o sistema para outra placa](docs/pt-BR/porting/index.md)

Já está na bancada? Deixe a [referência de comandos e código](docs/pt-BR/reference/index.md) à mão.
