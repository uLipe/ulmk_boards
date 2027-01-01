# TC275 Lite dependencies: Infineon iLLD for TC27D

[![Leia esta documentação em Português (Brasil)](../../docs/assets/icons/pt-BR.svg)](README.pt-BR.md)

[All boards](../../README.md) · [First project](../README.md) · [Driver tutorial](../drivers/README.md)

The BSP needs Infineon's register definitions even for a console-only build.
Install them in this checkout before configuring the firmware. No kit, TAS
session or host compiler is needed for this step.

## Install the pinned release

From the `ulmk_boards` root, with Git and an empty destination:

```bash
cd tc275_lite/deps
git clone --depth 1 --branch V1.22.0 --sparse \
  https://github.com/Infineon/illd_release_tc2x.git illd_tc2x
git -C illd_tc2x sparse-checkout set --cone \
  src/TC27D \
  examples/BaseFramework_TC27D/0_Src/AppSw/CpuGeneric/Config
```

Cone mode keeps top-level files, including `README.md` and the license
`IFASLL202501.pdf`. Pass directories only. If the clone already exists,
check its tag and sparse selection instead of cloning over it:

```bash
git -C illd_tc2x describe --tags --exact-match
git -C illd_tc2x sparse-checkout list
```

Expect `V1.22.0` and `src/TC27D` for the SAK-TC275TP. A full checkout
also works. If CMake reports `iLLD TC27D missing`, look for
`illd_tc2x/src/TC27D/BaseSw/iLLD/TC27D/Tricore/Scu/Std/IfxScuWdt.h`
relative to this directory. Check the case and avoid a nested clone.
The [upstream sources](https://github.com/Infineon/illd_release_tc2x)
remain under IFASLL in the ignored directory, separate from the MIT BSP.

## Know which code can run at boot

`Ifx_Cfg.h` selects the 20 MHz crystal and 200 MHz PLL and
leaves linker symbols to ulmk. Keep these settings consistent with
`board_config.h`.

- Before `.data` relocation, `board_init.c` uses
  `IfxScuWdt_*Inline` password/EndInit helpers and `IfxScu_cfg.h` PLL and
  flash timing constants. It enables module clocks under EndInit; it
  does not run the full `IfxScuCcu.c` initialization.
- In userspace, servers map their registers before using SFR types and
  `IFX_INLINE` helpers. Full `IfxPort.c`, `IfxAsclin.c` and `IfxI2c.c`
  paths can reach `mfcr` through watchdog helpers and trap at
  `ULMK_PRIV_DRIVER`.
- `illd.cmake` requires `IfxScuEru.c` for ERU routing. The
  BSP supplies the pin assignments; installing extra iLLD pin tables does
  not change the set of sources. Check the privilege
  requirements of any new dependency when updating iLLD. Then repeat
  the [board checks](../scripts/README.md), including unrelated peripherals
  that share the clock setup.

## Reference

- [`Ifx_Cfg.h`](Ifx_Cfg.h)
- [`board_config.h`](../board_config.h)
- [`board_init.c`](../board_init.c)
- [`illd.cmake`](illd.cmake)
