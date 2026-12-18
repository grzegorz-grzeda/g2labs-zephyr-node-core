# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)
# The module's Zephyr configuration (snippets/node-core).
list(APPEND SNIPPET node-core)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(node_minimal)

target_sources(app PRIVATE src/main.c)
