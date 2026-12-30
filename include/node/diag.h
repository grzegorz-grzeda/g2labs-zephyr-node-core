/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Diagnostics as published to Home Assistant and shown on the Configuration page. */

#ifndef NODE_DIAG_H_
#define NODE_DIAG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Buffer that holds the worst-case diagnostics JSON (682 bytes: 32-char SSID of control
 * characters escaped to 6 bytes each, the longest of every other value incl. "bssid" and
 * "networks", 95-byte extra, "devkey":true).
 */
#define NODE_DIAG_JSON_MAX 704

/* Inputs of the diagnostics JSON. NULL strings print as "" (time/synced: see below). */
struct node_diag_values {
	int rssi;
	const char *ssid;     /* untrusted (any network name): JSON-escaped */
	unsigned int channel;
	/* "aa:bb:cc:dd:ee:ff" of the AP; NULL: "bssid" and "networks" are left out */
	const char *bssid;
	unsigned int networks; /* Stored networks (SPEC-0003 R5) */
	const char *ip;
	uint32_t uptime_s;
	const char *reset;    /* reset cause text, e.g. "power-on", "watchdog: sysworkq" */
	const char *extra;    /* Application JSON fragment from node_app_diag_extra(), or NULL */
	const char *time;     /* local time text; NULL (or synced NULL): clock not synced */
	const char *synced;   /* ISO 8601 time of the last sync; NULL: not synced */
	const char *app_version;  /* APP_VERSION_STRING or "" */
	const char *node_version; /* node_version() */
	bool devkey; /* signed with MCUboot's default key: "devkey":true after the versions */
};

/*
 * Formats zled's diagnostics JSON, with the versions appended last:
 * {"rssi":..,"ssid":"..","channel":..[,"bssid":"..","networks":..],"ip":"..","uptime":..,
 *  "reset":".."<extra>,
 *  "time":..,"synced":..,"app":"..","node":".."}
 * Returns the length written (without the NUL), or -ENOSPC if it does not fit in len.
 */
int node_diag_format(char *buf, size_t len, const struct node_diag_values *v);

/* hwinfo RESET_* flags -> the name shown as "reset" (zled's names and priority). */
const char *node_reset_cause_name(uint32_t hwinfo_flags);

/* The running Node's diagnostics (kernel-bound). Same return as node_diag_format(). */
int node_diag_json(char *buf, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NODE_DIAG_H_ */
