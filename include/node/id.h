/*
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef NODE_ID_H_
#define NODE_ID_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Device ID: 12 lowercase hex chars of the Wi-Fi MAC, e.g. "404cca57c89c". */
const char *node_device_id(void);

/* Formats a MAC as the Device ID into out (13 bytes with the NUL). Returns 0. */
int node_id_format(const uint8_t mac[6], char out[13]);

/* CONFIG_NODE_HOST_PREFIX (mDNS host name, setup AP SSID) and CONFIG_NODE_UID_PREFIX. */
const char *node_host_prefix(void);
const char *node_uid_prefix(void);

#ifdef __cplusplus
}
#endif

#endif /* NODE_ID_H_ */
