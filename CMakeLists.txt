# SPDX-License-Identifier: Apache-2.0

if(CONFIG_NODE)
	# Module version from VERSION (Zephyr format), e.g. "0.1.0" or "0.1.0-rc1".
	set(NODE_VERSION_FILE ${CMAKE_CURRENT_LIST_DIR}/VERSION)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NODE_VERSION_FILE})
	file(STRINGS ${NODE_VERSION_FILE} node_version_lines)
	foreach(key VERSION_MAJOR VERSION_MINOR PATCHLEVEL EXTRAVERSION)
		set(node_${key} "")
		foreach(line ${node_version_lines})
			if(line MATCHES "^${key}[ \t]*=[ \t]*([^ \t]*)[ \t]*$")
				set(node_${key} ${CMAKE_MATCH_1})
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
		src/node_button_classify.c
		src/node_reboot.c
		src/node_html.c
		src/node.c
	)
	zephyr_library_sources_ifdef(CONFIG_NODE_WEB_PAGE src/node_web_page.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_WIFI src/node_wifi.c src/node_provision.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_BUTTON src/node_button.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_CLOCK src/node_clock.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_HEALTH src/node_health.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_DIAG src/node_diag.c)
	zephyr_library_sources_ifdef(CONFIG_NODE_SHELL src/node_shell.c)
	zephyr_linker_sources(SECTIONS src/node_fields.ld)
	if(CONFIG_NODE_WEB)
		zephyr_library_sources(src/node_web.c)
		# The HTTP service's resources live in an iterable section named after it.
		zephyr_linker_sources(SECTIONS src/node_http.ld)
		zephyr_linker_section(NAME http_resource_desc_node_http
			KVMA RAM_REGION GROUP RODATA_REGION)
	endif()
	zephyr_library_compile_definitions(NODE_VERSION_STRING="${NODE_VERSION}")
endif()
