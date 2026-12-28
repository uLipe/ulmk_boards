# SPDX-License-Identifier: MIT
# Invoked by the TC275 port after the UP host SDK and topology are ready.
OUT := /amp/ports/tc275/build-dual
ifneq ($(OUT),/amp/ports/tc275/build-dual)
$(error unexpected dual build directory)
endif
SDK := $(OUT)/cpu2-sdk
CC := tricore-elf-gcc
FLAGS := -mcpu=tc27xx -Os -g -ffreestanding -ffunction-sections \
	-fno-data-sections -Wall -Wextra -Werror \
	-DULMK_TRICORE_BOOT_CPU=2 -DULMK_ARCH_NUM_CPU=1 \
	-I/amp/include -I$(OUT) -I/workspace/include \
	-I/workspace/arch/tricore/include -I$(SDK)/generated

.PHONY: all run gen_config clean
run: all

all: gen_config
	# Use the BSP's actual per-core EndInit and watchdog routines, not
	# its startup, vectors, root inventory or any other host archive member.
	cd $(OUT) && tricore-elf-ar x sdk/libulmk_board.a board_init.c.obj
	# Two identity-mapped PT_LOADs. CPU0 already loads initialized data
	# directly into DSPR2; no writable segment may target the PSPR2 window.
	sed -e '/^SECTIONS {/i PHDRS { code PT_LOAD FLAGS(5); ram PT_LOAD FLAGS(6); }' \
		-e 's/> KERNEL_RAM AT > KERNEL_FLASH/> KERNEL_RAM/' \
		-e 's/> KERNEL_RAM$$/> KERNEL_RAM :ram/' \
		-e 's/> KERNEL_FLASH$$/> KERNEL_FLASH :code/' \
		-e '/_ulmk_kernel_text_start = /a\        *board_init.c.obj(.text .text.*) \
		*libulmk_board.a:local_init.c.obj(.text .text.*) \
		*libulmk_board.a:board_printk_stub.c.obj(.text .text.*)' \
		$(SDK)/generated/ulmk.ld > $(OUT)/cpu2.ld
	$(CC) $(FLAGS) -nostartfiles -Wl,--gc-sections,-Map=$(OUT)/cpu2.map \
		-Wl,--wrap=ulmk_board_init -T$(OUT)/cpu2.ld $(OUT)/board_init.c.obj \
		remote.c /amp/transport/virtqueue.c \
		-Wl,--start-group $(SDK)/libulmk_board.a $(SDK)/libulmk_kernel.a \
		-Wl,--end-group -o $(OUT)/cpu2.elf

gen_config:
	cmake -S /workspace -B $(SDK) -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE=/workspace/cmake/toolchain-tricore-gcc.cmake \
		-DULMK_CHIP_DIR=$(CURDIR) -DULMK_SDK=ON -DULMK_OPTIMIZE_SIZE=ON \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DULMK_CONFIG_ENABLE_SMP=0 \
		-DULMK_CONFIG_IRQ_ATTACH=0 -DULMK_CONFIG_DEBUG_PRINTK=0 \
		-DULMK_CONFIG_TICK_HZ=1000
	cmake --build $(SDK) --target ulmk_kernel ulmk_board ulmk_linker_script

clean:
	rm -rf $(SDK) $(OUT)/cpu2.elf $(OUT)/cpu2.map \
		$(OUT)/cpu2.ld $(OUT)/board_init.c.obj
