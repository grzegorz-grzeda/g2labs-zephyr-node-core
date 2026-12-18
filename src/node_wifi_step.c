/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Auto-connect decisions, as zled's wifi.c takes them. */

#include <node/wifi.h>

enum node_wifi_action node_wifi_next(bool has_stored_creds, enum node_wifi_event ev)
{
	switch (ev) {
	case NODE_WIFI_EV_ATTEMPT:
		return has_stored_creds ? NODE_WIFI_CONNECT : NODE_WIFI_PROVISION;
	case NODE_WIFI_EV_REQUEST_FAILED:
	case NODE_WIFI_EV_CONNECT_FAILED:
	case NODE_WIFI_EV_DISCONNECTED:
		/* Even without stored networks: the next attempt then opens Setup mode. */
		return NODE_WIFI_RETRY_LATER;
	case NODE_WIFI_EV_CONNECTED:
	default:
		return NODE_WIFI_NONE;
	}
}
