# SPDX-License-Identifier: Apache-2.0
# Unit tests of the module on native_sim: west twister -T tests -p native_sim/native/64
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(node_unit)

# Expected module version, read from VERSION here on its own (not by the module's parser),
# so a broken parse or a stale compile definition in the module fails the test.
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION version_text)
string(REGEX MATCH "VERSION_MAJOR = ([0-9]+)" _ "${version_text}")
set(major ${CMAKE_MATCH_1})
string(REGEX MATCH "VERSION_MINOR = ([0-9]+)" _ "${version_text}")
set(minor ${CMAKE_MATCH_1})
string(REGEX MATCH "PATCHLEVEL = ([0-9]+)" _ "${version_text}")
set(patch ${CMAKE_MATCH_1})
string(REGEX MATCH "EXTRAVERSION = ([0-9A-Za-z.-]+)" _ "${version_text}")
set(expected "${major}.${minor}.${patch}")
if(CMAKE_MATCH_1)
	string(APPEND expected "-${CMAKE_MATCH_1}")
endif()

target_compile_definitions(app PRIVATE EXPECTED_NODE_VERSION="${expected}")
# form.c and tz.c are private to the module (src/); their tests reach the headers there.
target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
target_sources(app PRIVATE
	src/test_version.c
	src/test_form.c
	src/test_tz.c
	src/app_fields.c
	src/test_field.c
	src/test_config_store.c
	src/test_config_shell.c
	src/test_id.c
	src/test_diag.c
	src/test_names.c
	src/test_button.c
	src/test_wifi_step.c
	src/test_wifi_roam.c
	src/test_reboot.c
	src/test_fota.c
	src/test_fota_state.c
	src/test_smp_settings.c
)
