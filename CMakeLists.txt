# SPDX-License-Identifier: Apache-2.0

if(CONFIG_NODE)
	# Module version from VERSION (Zephyr format), e.g. "0.1.0" or "0.1.0-rc1".
	set(NODE_VERSION_FILE ${CMAKE_CURRENT_LIST_DIR}/VERSION)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NODE_VERSION_FILE})
	file(STRINGS ${NODE_VERSION_FILE} node_version_lines)
	# Same rules as scripts/release_check.py: a line naming a key must be "KEY = value".
	foreach(key VERSION_MAJOR VERSION_MINOR PATCHLEVEL VERSION_TWEAK EXTRAVERSION)
		set(node_${key} "")
		foreach(line ${node_version_lines})
			if(line MATCHES "^[ \t]*${key}[ \t]*=[ \t]*([^ \t=]*)[ \t]*$")
				set(node_${key} ${CMAKE_MATCH_1})
			elseif(line MATCHES "^[ \t]*${key}([^A-Z0-9_]|$)")
				message(FATAL_ERROR "${NODE_VERSION_FILE}: malformed line '${line}' "
					"(expected '${key} = <value>')")
			endif()
		endforeach()
	endforeach()
	foreach(key VERSION_MAJOR VERSION_MINOR PATCHLEVEL)
		if(NOT node_${key} MATCHES "^[0-9]+$")
			message(FATAL_ERROR "${NODE_VERSION_FILE}: ${key} missing or not a number")
		endif()
	endforeach()
	set(NODE_VERSION "${node_VERSION_MAJOR}.${node_VERSION_MINOR}.${node_PATCHLEVEL}")
	if(node_EXTRAVERSION AND NOT node_EXTRAVERSION MATCHES "^[0-9A-Za-z.-]+$")
		message(FATAL_ERROR "${NODE_VERSION_FILE}: EXTRAVERSION must match [0-9A-Za-z.-]+")
	endif()
	if(node_EXTRAVERSION)
		string(APPEND NODE_VERSION "-${node_EXTRAVERSION}")
	endif()

	zephyr_include_directories(include)
	zephyr_library_named(node_core)
	zephyr_library_sources(
		src/node_version.c
		src/node_config.c
		src/node_id.c
		src/form.c
		src/tz.c
		src/node_diag_format.c
		src/node_names.c
		src/node_wifi_step.c
		src/node_wifi_roam.c
		src/node_button_classify.c
		src/node_reboot.c
		src/node_html.c
		src/node_fota_state.c
		src/node_smp_settings.c
		src/fota_image.c
		src/node.c
	)
	zephyr_library_sources_ifdef(CONFIG_NODE_WEB_PAGE src/node_web_page.c)
	# Pure MQTT seams (no kernel), always: unit tested in tests/mqtt without the client, and
	# <node/mqtt.h> links with CONFIG_NODE_MQTT=n (tests/mqtt_off); unused code is dropped.
	zephyr_library_sources(src/node_mqtt_fmt.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_MQTT src/node_mqtt.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_WIFI src/node_wifi.c src/node_provision.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_BUTTON src/node_button.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_CLOCK src/node_clock.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_HEALTH src/node_health.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_DIAG src/node_diag.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_SHELL src/node_shell.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_FOTA_HTTP src/node_fota.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_FOTA_SMP src/node_smp.c)
	zephyr_linker_sources(SECTIONS src/node_fields.ld)
	# Always: the <node/mqtt.h> macros emit their entries with or without CONFIG_NODE_MQTT.
	zephyr_linker_sources(SECTIONS src/node_mqtt.ld)
	if(CONFIG_NODE_WEB)
		zephyr_library_sources(src/node_web.c)
		# The HTTP service's resources live in an iterable section named after it.
		zephyr_linker_sources(SECTIONS src/node_http.ld)
		zephyr_linker_section(NAME http_resource_desc_node_http
			KVMA RAM_REGION GROUP RODATA_REGION)
	endif()
	zephyr_library_compile_definitions(NODE_VERSION_STRING="${NODE_VERSION}")

	# Signed with one of MCUboot's own keys (same SHA-256 as a root-*.pem in the MCUboot module,
	# or no key given): anyone can sign images for it. Diagnostics then say "devkey":true.
	if(CONFIG_BOOTLOADER_MCUBOOT AND CONFIG_MCUBOOT_GENERATE_UNSIGNED_IMAGE)
		message(WARNING "MCUboot signature type NONE: images are not signed, "
			"any image boots. Never ship this build.")
	elseif(CONFIG_BOOTLOADER_MCUBOOT)
		set(node_key "${CONFIG_MCUBOOT_SIGNATURE_KEY_FILE}")
		set(node_dev_key FALSE)
		# A relative path as mcuboot.cmake resolves it: the app config dir, then the west top dir.
		if(NOT node_key STREQUAL "" AND NOT IS_ABSOLUTE "${node_key}")
			if(EXISTS "${APPLICATION_CONFIG_DIR}/${node_key}")
				set(node_key "${APPLICATION_CONFIG_DIR}/${node_key}")
			elseif(WEST_TOPDIR)
				set(node_key "${WEST_TOPDIR}/${node_key}")
			endif()
		endif()
		if(node_key STREQUAL "")
			set(node_dev_key TRUE)
		elseif(NOT EXISTS "${node_key}")
			message(WARNING "MCUboot signing key ${node_key} not found: dev-key check skipped")
		elseif(DEFINED ZEPHYR_MCUBOOT_MODULE_DIR)
			file(SHA256 "${node_key}" node_key_sha)
			file(GLOB node_dev_keys "${ZEPHYR_MCUBOOT_MODULE_DIR}/root-*.pem")
			foreach(k ${node_dev_keys})
				file(SHA256 "${k}" k_sha)
				if(k_sha STREQUAL node_key_sha)
					set(node_dev_key TRUE)
				endif()
			endforeach()
		endif()
		if(node_dev_key)
			message(WARNING "Signed with MCUboot's default (development) key: "
				"never ship this image. Set SB_CONFIG_BOOT_SIGNATURE_KEY_FILE.")
			zephyr_library_compile_definitions(NODE_FOTA_DEV_KEY=1)
		endif()
	endif()
endif()
