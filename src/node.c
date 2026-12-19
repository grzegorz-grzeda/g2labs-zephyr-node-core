/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Node lifecycle (zled main.c order) and node_reboot() (zled app_reboot()). */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/reboot.h>
#if defined(CONFIG_NET_HOSTNAME_ENABLE)
#include <zephyr/net/hostname.h>
#endif
#include <node/id.h>
#include <node/node.h>
#include <node/version.h>
#include <node/wifi.h>
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

#if defined(CONFIG_WIFI) && !defined(CONFIG_NODE_WIFI)
#warning "Wi-Fi without NODE_WIFI: add the node-core snippet"
#endif
#if defined(CONFIG_NET_HOSTNAME_ENABLE) && !defined(CONFIG_NET_HOSTNAME_DYNAMIC)
#warning "NET_HOSTNAME_ENABLE without NET_HOSTNAME_DYNAMIC: the mDNS name is not <prefix>-<id>"
#endif
#if defined(CONFIG_NET_HOSTNAME_UNIQUE)
#error "CONFIG_NET_HOSTNAME_UNIQUE: the Node core sets <host prefix>-<Device ID> itself"
#endif

static void set_hostname(void)
{
#if defined(CONFIG_NET_HOSTNAME_DYNAMIC)
	char name[CONFIG_NET_HOSTNAME_MAX_LEN + 1];
	int rc = node_hostname(name, sizeof(name));

	if (rc >= 0) {
		rc = net_hostname_set(name, rc);
	}
	if (rc < 0) {
		LOG_ERR("host name: %d", rc);
	}
#endif
}

int node_init(void)
{
	const char *why = node_last_reboot_reason();
	int rc;

	LOG_INF("node core %s, device %s", node_version(), node_device_id());
	if (why != NULL) {
		LOG_INF("last restart: %s", why);
		node_reboot_reason_clear();
	}
	set_hostname();

	rc = settings_subsys_init();
	if (rc == 0) {
		rc = settings_load();
	}
	if (rc != 0) {
		LOG_ERR("settings: %d", rc);
	}
#if defined(CONFIG_NODE_DIAG)
	node_diag_init();
#endif
#if defined(CONFIG_NODE_HEALTH)
	if (node_health_init() != 0 && rc == 0) {
		rc = -EIO;
	}
#endif
	return rc;
}

int node_start(void)
{
	int rc = 0;

#if defined(CONFIG_NODE_CLOCK)
	node_clock_init();
#endif
#if defined(CONFIG_NODE_BUTTON)
	rc = node_button_init();
#endif
#if defined(CONFIG_NODE_WIFI)
	node_wifi_start();
#endif
#if defined(CONFIG_NODE_MQTT)
	if (node_mqtt_start() != 0 && rc == 0) {
		rc = -EIO;
	}
#endif
#if defined(CONFIG_NODE_WEB)
	if (node_web_start() != 0 && rc == 0) {
		rc = -EIO;
	}
#endif
	return rc;
}

FUNC_NORETURN void node_reboot(const char *why)
{
	node_reboot_ex(why, true);
}

FUNC_NORETURN void node_reboot_ex(const char *why, bool app_hook)
{
	LOG_WRN("restart: %s", why != NULL ? why : "");
	node_reboot_prepare_ex(why, app_hook);
	k_sleep(K_MSEC(200)); /* let TCP send the "going down" notice */
	log_panic(); /* flush the log: deferred lines would be lost */
	sys_reboot(SYS_REBOOT_COLD);
}
