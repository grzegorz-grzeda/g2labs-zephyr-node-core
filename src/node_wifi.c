/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Auto-connect (zled wifi.c): on boot, and after any disconnect or failed attempt, ask
 * Zephyr's Wi-Fi management to connect to the stored networks (`wifi cred add ...`); with none
 * stored, open Setup mode. DHCP starts by itself once associated. Decisions: node_wifi_next().
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_credentials.h>
#include <zephyr/net/wifi_mgmt.h>
#include <node/wifi.h>
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

static struct net_mgmt_event_callback wifi_cb;
static void connect_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(connect_work, connect_handler);

static void act(enum node_wifi_action a)
{
	switch (a) {
	case NODE_WIFI_PROVISION:
		LOG_INF("no stored network: setup mode (or shell: wifi cred add ...)");
		node_provision_start();
		break;
	case NODE_WIFI_CONNECT:
		if (net_mgmt(NET_REQUEST_WIFI_CONNECT_STORED, net_if_get_wifi_sta(), NULL, 0)) {
			LOG_WRN("connect request failed, retrying");
			act(node_wifi_next(true, NODE_WIFI_EV_REQUEST_FAILED));
		}
		break;
	case NODE_WIFI_RETRY_LATER:
		k_work_reschedule(&connect_work, K_MSEC(NODE_WIFI_RETRY_MS));
		break;
	default:
		break;
	}
}

static void connect_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	act(node_wifi_next(!wifi_credentials_is_empty(), NODE_WIFI_EV_ATTEMPT));
}

static void wifi_event(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface)
{
	const struct wifi_status *status = cb->info;
	enum node_wifi_event ev;

	ARG_UNUSED(iface);
	switch (event) {
	case NET_EVENT_WIFI_CONNECT_RESULT:
		if (status != NULL && status->status != 0) {
			LOG_WRN("connect failed (%d), retrying", status->status);
			ev = NODE_WIFI_EV_CONNECT_FAILED;
		} else {
			LOG_INF("connected");
			ev = NODE_WIFI_EV_CONNECTED;
		}
		break;
	case NET_EVENT_WIFI_DISCONNECT_RESULT:
		LOG_INF("disconnected, reconnecting");
		ev = NODE_WIFI_EV_DISCONNECTED;
		break;
	default:
		return;
	}
	/* Credentials only matter for an attempt; the retry timer re-checks them. */
	act(node_wifi_next(true, ev));
}

void node_wifi_start(void)
{
	net_mgmt_init_event_callback(&wifi_cb, wifi_event,
				     NET_EVENT_WIFI_CONNECT_RESULT |
					     NET_EVENT_WIFI_DISCONNECT_RESULT);
	net_mgmt_add_event_callback(&wifi_cb);
	k_work_reschedule(&connect_work, K_SECONDS(1));
}
