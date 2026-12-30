# SPDX-License-Identifier: MIT
include(ExternalProject)

function(board_sdk name board sdk enable_smp)
	set(script "${sdk}/generated/ulmk.ld")
	ExternalProject_Add(${name}_build
		SOURCE_DIR "${ULMK}" BINARY_DIR "${sdk}"
		CMAKE_ARGS "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
			"-DULMK_CHIP_DIR=${board}" -DULMK_BOARD_NAME=tc275_lite
			-DULMK_SDK=ON -DULMK_OPTIMIZE_SIZE=ON
			-DCMAKE_EXPORT_COMPILE_COMMANDS=ON "-DULMK_CONFIG_ENABLE_SMP=${enable_smp}"
			-DULMK_CONFIG_IRQ_ATTACH=0 -DULMK_CONFIG_DEBUG_PRINTK=0
			-DULMK_CONFIG_TICK_HZ=1000
		BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --parallel 6
			--target ulmk_kernel ulmk_board ulmk_linker_script
		BUILD_ALWAYS TRUE
		BUILD_BYPRODUCTS "${sdk}/libulmk_kernel.a" "${sdk}/libulmk_board.a" "${script}"
		INSTALL_COMMAND "")
	add_library(${name}_sdk INTERFACE)
	add_dependencies(${name}_sdk ${name}_build)
	target_include_directories(${name}_sdk INTERFACE "${sdk}/generated")
	target_link_options(${name}_sdk INTERFACE "-T${script}")
	set_property(TARGET ${name}_sdk PROPERTY INTERFACE_LINK_DEPENDS "${script}")
	target_link_libraries(${name}_sdk INTERFACE -Wl,--start-group
		"${sdk}/libulmk_board.a" "${sdk}/libulmk_kernel.a" -Wl,--end-group)
endfunction()
