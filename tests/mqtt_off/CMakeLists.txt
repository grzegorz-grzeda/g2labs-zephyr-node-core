# SPDX-License-Identifier: Apache-2.0
# ISSUE-0007: an Application using <node/mqtt.h> builds and links with CONFIG_NODE_MQTT=n.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(node_mqtt_off)

target_sources(app PRIVATE src/main.c)
