/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Setup mode (zled provision.c): with no stored Wi-Fi network (first boot, Factory reset) the
 * Node opens an open access point "<host prefix>-<last 6 Device ID chars>" at 192.168.4.1,
 * hands out addresses (DHCP) and answers every DNS query with its own address, so phones show
 * the Configuration page as a captive portal. After AP_TIMEOUT without a saved configuration
 * it reboots and checks again.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/dhcpv4_server.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/sys/byteorder.h>
#include <node/node.h>
#include <node/wifi.h>
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

#define AP_ADDR        "192.168.4.1"
#define AP_MASK        "255.255.255.0"
#define AP_TIMEOUT_MIN 15
#define DNS_PORT       53
#define DNS_TTL        60
/* Longest wait for the Setup mode pre-scan (a full 2.4 GHz scan takes about 2-4 s). */
#define PRESCAN_S      8

static bool active;
/* prefix + "-" + 6 Device ID chars + NUL */
static char ap_ssid[sizeof(CONFIG_NODE_HOST_PREFIX) + 7];

bool node_provision_active(void)
{
	return active;
}

static void timeout_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	LOG_WRN("setup mode: no configuration after %d min", AP_TIMEOUT_MIN);
	node_reboot("setup mode timed out");
}
static K_WORK_DELAYABLE_DEFINE(timeout_work, timeout_handler);

/* Answer every A query with our address; other types get an empty answer. */
static void dns_thread(void *a, void *b, void *c)
{
	static uint8_t buf[512];
	struct net_sockaddr_in addr = {.sin_family = NET_AF_INET, .sin_port = net_htons(DNS_PORT)};
	struct net_in_addr me;
	int sock = zsock_socket(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);

	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);
	net_addr_pton(NET_AF_INET, AP_ADDR, &me);
	if (sock < 0 || zsock_bind(sock, (struct net_sockaddr *)&addr, sizeof(addr))) {
		LOG_ERR("dns: socket %d", -errno);
		return;
	}
	for (;;) {
		struct net_sockaddr from;
		net_socklen_t from_len = sizeof(from);
		/* 16 bytes stay free for the answer record. */
		ssize_t n = zsock_recvfrom(sock, buf, sizeof(buf) - 16, 0, &from, &from_len);
		size_t q = 12;
		size_t len;
		bool type_a;

		if (n < 12 || (buf[2] & 0x80) || sys_get_be16(&buf[4]) != 1) {
			continue; /* not a query with exactly one question */
		}
		while (q < (size_t)n && buf[q]) {
			q += buf[q] + 1; /* skip the name's labels */
		}
		if (q + 5 > (size_t)n) {
			continue;
		}
		type_a = sys_get_be16(&buf[q + 1]) == 1;
		len = q + 5; /* header + question */

		buf[2] = 0x84 | (buf[2] & 0x01); /* response, authoritative, keep RD */
		buf[3] = 0x00;                   /* no RA, NOERROR */
		sys_put_be16(type_a ? 1 : 0, &buf[6]);
		sys_put_be16(0, &buf[8]);
		sys_put_be16(0, &buf[10]);
		if (type_a) {
			uint8_t ans[16] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, DNS_TTL, 0, 4};

			memcpy(&ans[12], &me, 4);
			memcpy(&buf[len], ans, sizeof(ans));
			len += sizeof(ans);
		}
		zsock_sendto(sock, buf, len, 0, &from, from_len);
	}
}
K_THREAD_STACK_DEFINE(node_dns_stack, 2048);
static struct k_thread dns_tid;

int node_provision_start(void)
{
	struct net_if *iface = net_if_get_wifi_sap();
	struct net_in_addr addr, mask, pool;
	struct wifi_connect_req_params ap = {
		.channel = WIFI_CHANNEL_ANY,
		.band = WIFI_FREQ_BAND_2_4_GHZ,
		.security = WIFI_SECURITY_TYPE_NONE,
	};
	int rc;

	if (active) {
		return 0;
	}
	if (iface == NULL) {
		LOG_ERR("no AP interface");
		return -ENODEV;
	}
	rc = node_ap_ssid(ap_ssid, sizeof(ap_ssid));
	if (rc < 0) {
		LOG_ERR("AP name: %d", rc);
		return rc;
	}
	ap.ssid = (const uint8_t *)ap_ssid;
	ap.ssid_length = strlen(ap_ssid);

	/* Before the AP: nobody is on it yet, so the scan disturbs no one (SPEC-0003 D13). */
	rc = node_wifi_prescan(K_SECONDS(PRESCAN_S));
	if (rc != 0) {
		LOG_WRN("setup scan: %d (the page's Scan button retries)", rc);
	}

	net_addr_pton(NET_AF_INET, AP_ADDR, &addr);
	net_addr_pton(NET_AF_INET, AP_MASK, &mask);
	net_if_ipv4_set_gw(iface, &addr);
	if (!net_if_ipv4_addr_add(iface, &addr, NET_ADDR_MANUAL, 0) ||
	    !net_if_ipv4_set_netmask_by_addr(iface, &addr, &mask)) {
		LOG_ERR("AP address");
		return -EIO;
	}
	rc = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, iface, &ap, sizeof(ap));
	if (rc) {
		LOG_ERR("AP enable: %d", rc);
		return rc;
	}
	pool = addr;
	pool.s4_addr[3] = 10;
	rc = net_dhcpv4_server_start(iface, &pool);
	if (rc) {
		LOG_ERR("DHCP server: %d", rc);
	}
	k_thread_create(&dns_tid, node_dns_stack, K_THREAD_STACK_SIZEOF(node_dns_stack),
			dns_thread, NULL, NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO, 0,
			K_NO_WAIT);
	k_thread_name_set(&dns_tid, "captive_dns");

	active = true;
	k_work_reschedule(&timeout_work, K_MINUTES(AP_TIMEOUT_MIN));
	LOG_WRN("setup mode: join Wi-Fi \"%s\", open http://%s/", ap_ssid, AP_ADDR);
	return 0;
}
