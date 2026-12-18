# SPDX-License-Identifier: Apache-2.0
# Compile-fail checks (ISSUE-0006): Field descriptors the module must refuse at build time.
# Twister cannot expect a failed build, so this app builds only when every negative source
# fails to compile (and its positive control compiles) with the app's own compiler and flags.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(node_build_fail)

target_sources(app PRIVATE src/main.c)

zephyr_get_include_directories_for_lang(C node_inc)
zephyr_get_system_include_directories_for_lang(C node_sys)
zephyr_get_compile_definitions_for_lang(C node_defs)
zephyr_get_compile_options_for_lang(C node_opts)

set(node_neg_src ${CMAKE_CURRENT_SOURCE_DIR}/src/secret_smp.c)
set(node_neg_stamp ${CMAKE_CURRENT_BINARY_DIR}/secret_smp.stamp)
add_custom_command(
	OUTPUT ${node_neg_stamp}
	COMMAND ${CMAKE_COMMAND} -DSTAMP=${node_neg_stamp}
		-DCASES=NODE_TEST_SMP_ONLY,NODE_TEST_SMP_AND_OTHERS
		-P ${CMAKE_CURRENT_SOURCE_DIR}/expect_compile_error.cmake --
		${CMAKE_C_COMPILER} ${node_opts} ${node_defs} ${node_inc} ${node_sys}
		-fsyntax-only ${node_neg_src}
	DEPENDS ${node_neg_src} ${CMAKE_CURRENT_SOURCE_DIR}/expect_compile_error.cmake
		${CMAKE_CURRENT_SOURCE_DIR}/../../include/node/config.h
	COMMAND_EXPAND_LISTS
	VERBATIM
	COMMENT "Expecting NODE_FIELD_SECRET with NODE_FF_SMP_WRITABLE to fail the build")
add_custom_target(node_secret_smp_must_fail DEPENDS ${node_neg_stamp})
add_dependencies(app node_secret_smp_must_fail)
