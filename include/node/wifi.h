/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Wi-Fi auto-connect, Setup mode AP name and the mDNS host name. */

#ifndef NODE_WIFI_H_
#define NODE_WIFI_H_

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Delay before the next connect attempt after a failure or a disconnect. */
#define NODE_WIFI_RETRY_MS 10000

enum node_wifi_event {
	NODE_WIFI_EV_ATTEMPT,        /* boot (after 1 s) or the retry timer fired */
	NODE_WIFI_EV_REQUEST_FAILED, /* the connect request itself was refused */
	NODE_WIFI_EV_CONNECT_FAILED, /* connect result with an error status */
	NODE_WIFI_EV_CONNECTED,
	NODE_WIFI_EV_DISCONNECTED,
};

enum node_wifi_action {
	NODE_WIFI_NONE,
	NODE_WIFI_PROVISION,   /* no stored network: Setup mode */
	NODE_WIFI_CONNECT,     /* connect to the stored networks */
	NODE_WIFI_RETRY_LATER, /* attempt again after NODE_WIFI_RETRY_MS */
};

/* One step of zled's auto-connect logic. */
enum node_wifi_action node_wifi_next(bool has_stored_creds, enum node_wifi_event ev);

/*
 * "<prefix>-<last 6 chars of id>" (whole id if shorter), e.g. "zled-57c89c".
 * Returns the length written, -ENOSPC if it does not fit in len, -EINVAL on NULL input.
 */
int node_ap_ssid_fmt(char *buf, size_t len, const char *prefix, const char *id);

/* "<prefix>-<id>", e.g. "zled-404cca57c89c". Same return as node_ap_ssid_fmt(). */
int node_hostname_fmt(char *buf, size_t len, const char *prefix, const char *id);

/* The above with CONFIG_NODE_HOST_PREFIX and node_device_id(). */
int node_ap_ssid(char *buf, size_t len);
int node_hostname(char *buf, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NODE_WIFI_H_ */
