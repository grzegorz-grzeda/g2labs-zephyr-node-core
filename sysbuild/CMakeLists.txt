# SPDX-License-Identifier: Apache-2.0
# Sysbuild part of the G2Labs Node core (module.yml: sysbuild-cmake): the MCUboot image gets the
# module's mcuboot.conf after the Application's own sysbuild/mcuboot.conf, if any.

if(SB_CONFIG_NODE_MCUBOOT_DEFAULTS AND SB_CONFIG_BOOTLOADER_MCUBOOT)
	sysbuild_cache_set(VAR mcuboot_EXTRA_CONF_FILE APPEND REMOVE_DUPLICATES
		${CMAKE_CURRENT_LIST_DIR}/mcuboot.conf)
endif()
