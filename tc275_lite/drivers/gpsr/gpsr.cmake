# SPDX-License-Identifier: MIT
# Opt in only for profiles reserving physical CPU2 and the GPSR01/21 pair.
list(APPEND ULMK_BOARD_CFLAGS "-include${CMAKE_CURRENT_LIST_DIR}/src/_route.h")
list(APPEND ULMK_BOARD_INCLUDES "${CMAKE_CURRENT_LIST_DIR}/include")
set(gpsr_sources
	"${CMAKE_CURRENT_LIST_DIR}/src/route.c"
	"${CMAKE_CURRENT_LIST_DIR}/src/server.c"
	"${CMAKE_CURRENT_LIST_DIR}/src/client.c")
set_source_files_properties(${gpsr_sources} PROPERTIES COMPILE_OPTIONS "-Os")
list(APPEND ULMK_BOARD_SOURCES ${gpsr_sources})
