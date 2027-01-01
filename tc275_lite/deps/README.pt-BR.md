# Dependências do TC275 Lite: iLLD da Infineon para TC27D

[![Read this documentation in English](../../docs/assets/icons/en.svg)](README.md)

[Todas as placas](../../README.pt-BR.md) · [Primeiro projeto](../README.pt-BR.md) · [Tutorial de drivers](../drivers/README.pt-BR.md)

O BSP precisa das definições de registradores da Infineon até para uma
imagem que só use o console. Instale-as neste checkout antes de configurar
o firmware. Esta etapa dispensa placa, sessão TAS e compilador no host.

## Instalar a versão de referência

Na raiz de `ulmk_boards`, com Git e um diretório de destino vazio:

```bash
cd tc275_lite/deps
git clone --depth 1 --branch V1.22.0 --sparse \
  https://github.com/Infineon/illd_release_tc2x.git illd_tc2x
git -C illd_tc2x sparse-checkout set --cone \
  src/TC27D \
  examples/BaseFramework_TC27D/0_Src/AppSw/CpuGeneric/Config
```

O modo `cone` mantém os arquivos da raiz, inclusive `README.md` e a licença
`IFASLL202501.pdf`. Passe apenas diretórios. Se o clone já existir,
confira a tag e a seleção de diretórios em vez de clonar por cima:

```bash
git -C illd_tc2x describe --tags --exact-match
git -C illd_tc2x sparse-checkout list
```

Para o SAK-TC275TP, espere `V1.22.0` e `src/TC27D`. O checkout completo
também funciona. Se o CMake indicar `iLLD TC27D missing`, procure
`illd_tc2x/src/TC27D/BaseSw/iLLD/TC27D/Tricore/Scu/Std/IfxScuWdt.h`
a partir deste diretório. Confira maiúsculas e minúsculas e evite um
clone aninhado. O [código da Infineon](https://github.com/Infineon/illd_release_tc2x)
fica sob IFASLL no diretório ignorado pelo Git, separado do BSP sob MIT.

## Entender o que pode executar no boot

`Ifx_Cfg.h` seleciona o cristal de 20 MHz e a PLL de 200 MHz
e deixa os símbolos do linker a cargo do ulmk. Mantenha os valores
coerentes com `board_config.h`.

- Antes da relocação de `.data`, `board_init.c` usa
  `IfxScuWdt_*Inline` para senha e EndInit e as constantes de PLL e
  temporização da flash de `IfxScu_cfg.h`. Habilita os clocks dos módulos
  sob EndInit sem executar a inicialização completa de `IfxScuCcu.c`.
- Em espaço de usuário, os servidores mapeiam os registradores antes de
  usar tipos SFR e funções `IFX_INLINE`. Rotinas completas de `IfxPort.c`,
  `IfxAsclin.c` e `IfxI2c.c` podem executar `mfcr` via funções do watchdog
  e provocar trap em `ULMK_PRIV_DRIVER`.
- `illd.cmake` exige `IfxScuEru.c` para rotear a ERU. O BSP
  fornece os pinos; instalar tabelas extras da iLLD não altera os fontes
  compilados. Ao atualizar a iLLD, confira os privilégios de cada nova dependência. Repita
  as [verificações da placa](../scripts/README.pt-BR.md), inclusive nos
  demais periféricos que compartilham a configuração dos clocks.

## Referência

- [`Ifx_Cfg.h`](Ifx_Cfg.h)
- [`board_config.h`](../board_config.h)
- [`board_init.c`](../board_init.c)
- [`illd.cmake`](illd.cmake)
