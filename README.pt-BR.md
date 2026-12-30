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

Para as demos de dispositivos, mantenha `ulmk_userspace_drivers` ao lado de
`ulmk` e `ulmk_boards`. A raiz inicia os serviços selecionados. Clientes PURE
abrem caminhos localmente e chamam os servidores de hardware diretamente por IPC.
Consulte [migração e histórico das placas](docs/pt-BR/reference/index.md).

## Leia em sequência

1. [O que a placa fornece](docs/pt-BR/overview/index.md)
2. [Compile, grave e acompanhe o primeiro boot](docs/pt-BR/getting-started/index.md)
3. [Inclua um periférico no experimento](docs/pt-BR/user-guide/index.md)
4. [Acompanhe uma chamada de driver até a interrupção](docs/pt-BR/developer-guide/index.md)
5. [Porte o sistema para outra placa](docs/pt-BR/porting/index.md)

Já está na bancada? Deixe a [referência de comandos e código](docs/pt-BR/reference/index.md) à mão.
