# SPDX-License-Identifier: Apache-2.0
# MQTT / Home Assistant seams on native_sim (ISSUE-0007): pure formatters, no broker, no client.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(node_mqtt_unit)

# node_mqtt_fmt.h is private to the module (src/).
target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
target_sources(app PRIVATE
	src/test_topics.c
	src/test_discovery.c
	src/test_entity.c
	src/test_inputs.c
	src/test_session.c
	src/test_route.c
	src/test_plan.c
	src/test_conn.c
)
