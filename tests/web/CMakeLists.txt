# SPDX-License-Identifier: Apache-2.0
# Configuration page seams on native_sim (ISSUE-0004): one Application tab, zled's names.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(node_web_unit)

# node_web.h and form.h are private to the module (src/).
target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
target_sources(app PRIVATE
	src/web_fields.c
	src/test_html.c
	src/test_render.c
	src/test_validate.c
	src/test_access.c
	src/test_api_feed.c
	src/test_smp_access.c
	src/test_wifi_rows.c
)
