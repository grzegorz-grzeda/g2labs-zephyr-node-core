/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Setup mode SSID and mDNS host name, as zled names them (ADR-0003): SSID "zled-57c89c"
 * (prefix + last 6 Device ID chars, provision.c), host "zled-404cca57c89c" (what
 * CONFIG_NET_HOSTNAME="zled-" with NET_HOSTNAME_UNIQUE gave: prefix + Wi-Fi MAC hex).
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <node/id.h>
#include <node/wifi.h>

static int finish(char *buf, size_t len, int n)
{
	if (n < 0) {
		return -EINVAL;
	}
	if ((size_t)n >= len) {
		if (len > 0) {
			buf[0] = '\0'; /* never a cut name */
		}
		return -ENOSPC;
	}
	return n;
}

int node_ap_ssid_fmt(char *buf, size_t len, const char *prefix, const char *id)
{
	size_t n;

	if (buf == NULL || prefix == NULL || id == NULL) {
		return -EINVAL;
	}
	n = strlen(id);
	return finish(buf, len, snprintf(buf, len, "%s-%s", prefix, id + (n > 6 ? n - 6 : 0)));
}

int node_hostname_fmt(char *buf, size_t len, const char *prefix, const char *id)
{
	if (buf == NULL || prefix == NULL || id == NULL) {
		return -EINVAL;
	}
	return finish(buf, len, snprintf(buf, len, "%s-%s", prefix, id));
}

int node_ap_ssid(char *buf, size_t len)
{
	return node_ap_ssid_fmt(buf, len, node_host_prefix(), node_device_id());
}

int node_hostname(char *buf, size_t len)
{
	return node_hostname_fmt(buf, len, node_host_prefix(), node_device_id());
}
