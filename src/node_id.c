/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Device ID and name prefixes. The Device ID is what zled's app_device_id() gives on the
 * ESP32-C6: hwinfo's device ID, the 6-byte Wi-Fi MAC, as lowercase hex (ADR-0003: topics,
 * unique_id and mDNS names stay the same).
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>
#include <node/id.h>

#if defined(CONFIG_HWINFO)
#include <zephyr/drivers/hwinfo.h>
#endif
#if defined(CONFIG_NETWORKING)
#include <zephyr/net/net_if.h>
#endif

/* Setup AP SSID buffer is 16 bytes: prefix + '-' + 6 Device ID chars + NUL. */
BUILD_ASSERT(sizeof(CONFIG_NODE_HOST_PREFIX) - 1 <= 9, "NODE_HOST_PREFIX longer than 9 chars");
BUILD_ASSERT(sizeof(CONFIG_NODE_HOST_PREFIX) > 1, "NODE_HOST_PREFIX is empty");
BUILD_ASSERT(sizeof(CONFIG_NODE_UID_PREFIX) > 1, "NODE_UID_PREFIX is empty");

int node_id_format(const uint8_t mac[6], char out[13])
{
	static const char hex[] = "0123456789abcdef";

	for (size_t i = 0; i < 6; i++) {
		out[2 * i] = hex[mac[i] >> 4];
		out[2 * i + 1] = hex[mac[i] & 0x0f];
	}
	out[12] = '\0';
	return 0;
}

/* The MAC: hwinfo first (ESP32-C6: the Wi-Fi MAC), else the default interface's address. */
static void read_mac(uint8_t mac[6])
{
	memset(mac, 0, 6);
#if defined(CONFIG_HWINFO)
	uint8_t id[8];
	ssize_t n = hwinfo_get_device_id(id, sizeof(id));

	if (n > 0) {
		memcpy(mac, id, MIN((size_t)n, 6));
		return;
	}
#endif
#if defined(CONFIG_NETWORKING)
	struct net_if *iface = net_if_get_default();
	struct net_linkaddr *ll = iface ? net_if_get_link_addr(iface) : NULL;

	if (ll != NULL && ll->len > 0) {
		memcpy(mac, ll->addr, MIN((size_t)ll->len, 6));
	}
#endif
}

const char *node_device_id(void)
{
	static char id[13];

	/*
	 * Idempotent: racing first callers write the same bytes; id[0] goes last, so a reader
	 * never sees a partial ID.
	 */
	if (id[0] == '\0') {
		uint8_t mac[6];
		char tmp[13];

		read_mac(mac);
		node_id_format(mac, tmp);
		memcpy(&id[1], &tmp[1], sizeof(id) - 1);
		compiler_barrier();
		id[0] = tmp[0];
	}
	return id;
}

const char *node_host_prefix(void)
{
	return CONFIG_NODE_HOST_PREFIX;
}

const char *node_uid_prefix(void)
{
	return CONFIG_NODE_UID_PREFIX;
}
