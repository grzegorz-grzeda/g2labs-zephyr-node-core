/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Diagnostics of the running Node: Wi-Fi link, address, uptime, reset cause, clock, versions. */

#include <stdio.h>
#include <string.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/shell/shell.h>
#include <node/clock.h>
#include <node/diag.h>
#include <node/node.h>
#include <node/version.h>
#include "node_internal.h"

/* The Application's version, from its VERSION file, when it has one. */
#if __has_include(<zephyr/app_version.h>)
#include <zephyr/app_version.h>
#define APP_VERSION_TEXT APP_VERSION_STRING
#else
#define APP_VERSION_TEXT ""
#endif

/* CMake: signed with MCUboot's default (development) key. */
#if defined(NODE_FOTA_DEV_KEY)
#define DEV_KEY true
#else
#define DEV_KEY false
#endif

#define EXTRA_MAX 96

static const char *reset_cause = "unknown";

int node_diag_init(void)
{
	static char wdt[32];
	const char *task = NULL;
	uint32_t cause;

#if defined(CONFIG_NODE_HEALTH)
	task = node_health_wdt_task();
#endif
	if (hwinfo_get_reset_cause(&cause) == 0) {
		reset_cause = node_reset_cause_name(cause);
		hwinfo_clear_reset_cause();
	}
	if (task != NULL) {
		/* Our task watchdog reboots in software; name the starving task. */
		snprintf(wdt, sizeof(wdt), "watchdog: %s", task);
		reset_cause = wdt;
	}
	return 0;
}

const char *node_diag_reset_cause(void)
{
	return reset_cause;
}

int node_diag_json(char *buf, size_t len)
{
	struct net_if *iface = net_if_get_wifi_sta();
	struct wifi_iface_status st = {0};
	char ip[NET_IPV4_ADDR_LEN] = "";
	char extra[EXTRA_MAX] = "";
	struct net_in_addr *addr =
		iface != NULL ? net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED) : NULL;
	struct node_diag_values v = {
		.reset = reset_cause,
		.app_version = APP_VERSION_TEXT,
		.node_version = node_version(),
		.devkey = DEV_KEY,
		.uptime_s = (uint32_t)(k_uptime_get() / 1000),
	};
#if defined(CONFIG_NODE_CLOCK)
	char t[40], s[32];
	int64_t now, at;
#endif
	int n;

	if (iface != NULL) {
		net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, iface, &st, sizeof(st));
	}
	if (addr != NULL) {
		net_addr_ntop(NET_AF_INET, addr, ip, sizeof(ip));
	}
	st.ssid[sizeof(st.ssid) - 1] = '\0';
#if defined(CONFIG_NODE_WIFI)
	char bssid[sizeof("aa:bb:cc:dd:ee:ff")];

	snprintf(bssid, sizeof(bssid), "%02x:%02x:%02x:%02x:%02x:%02x", st.bssid[0], st.bssid[1],
		 st.bssid[2], st.bssid[3], st.bssid[4], st.bssid[5]);
	v.bssid = bssid;
	v.networks = (unsigned int)MAX(node_wifi_stored_count(), 0);
#endif
	v.rssi = st.rssi;
	v.ssid = st.ssid;
	v.channel = st.channel;
	v.ip = ip;

	/* Application keys, e.g. ,"temperature":-1.5 ; dropped whole if they do not fit. */
	n = node_app_diag_extra(extra, sizeof(extra));
	if (n > 0 && (size_t)n < sizeof(extra)) {
		extra[n] = '\0';
		v.extra = extra;
	}

#if defined(CONFIG_NODE_CLOCK)
	/* "time": local, for people; "synced": ISO 8601 for HA's timestamp sensor */
	if (node_clock_now(&now) == 0 && node_clock_synced_at(&at) == 0) {
		node_clock_format(t, sizeof(t), now);
		node_clock_iso(s, sizeof(s), at);
		v.time = t;
		v.synced = s;
	}
#endif
	return node_diag_format(buf, len, &v);
}

#if defined(CONFIG_NODE_SHELL)
static void hang_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	for (;;) {
		k_busy_wait(USEC_PER_SEC);
	}
}
static K_WORK_DEFINE(hang_work, hang_handler);

static int cmd_diag(const struct shell *sh, size_t argc, char **argv)
{
	static char buf[NODE_DIAG_JSON_MAX]; /* shell thread only */
	int rc;

	if (argc == 2 && strcmp(argv[1], "hang") == 0) {
		shell_warn(sh, "blocking the system work queue; the watchdog reboots in ~10 s");
		k_work_submit(&hang_work);
		return 0;
	}
	if (argc == 2) {
		shell_error(sh, "usage: node diag [hang]");
		return -EINVAL;
	}
	rc = node_diag_json(buf, sizeof(buf));
	if (rc < 0) {
		shell_error(sh, "diag: %d", rc);
		return rc;
	}
	shell_print(sh, "%s", buf);
	return 0;
}

SHELL_SUBCMD_ADD((node), diag, NULL,
		 "Diagnostics as published to HA; `node diag hang` tests the watchdog", cmd_diag,
		 1, 1);
#endif
