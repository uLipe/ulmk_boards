# SPDX-License-Identifier: MIT
# Opt in only for profiles reserving physical CPU2 and the GPSR01/21 pair.
list(APPEND ULMK_BOARD_CFLAGS "-include${CMAKE_CURRENT_LIST_DIR}/include/gpsr_route.h")
list(APPEND ULMK_BOARD_INCLUDES "${CMAKE_CURRENT_LIST_DIR}/include")
if(NOT DEFINED ULMK_BOARD_ILLD_INCLUDES)
	include("${CMAKE_CURRENT_LIST_DIR}/../../deps/illd.cmake")
endif()
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/src/route.c"
	APPEND PROPERTY INCLUDE_DIRECTORIES ${ULMK_BOARD_ILLD_INCLUDES})
set(_services "${_ULMK_REPO_ROOT}/../ulmk_userspace_drivers/services")
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/src/server.c"
	APPEND PROPERTY INCLUDE_DIRECTORIES "${_services}")
set_property(SOURCE "${_services}/gpsr/server.c"
	APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_LIST_DIR}/src")
set(gpsr_sources
	"${CMAKE_CURRENT_LIST_DIR}/src/route.c"
	"${CMAKE_CURRENT_LIST_DIR}/src/server.c"
	"${_services}/gpsr/client.c"
	"${_services}/gpsr/server.c")
set_source_files_properties(${gpsr_sources} PROPERTIES COMPILE_OPTIONS "-Os")
list(APPEND ULMK_BOARD_SOURCES ${gpsr_sources})
