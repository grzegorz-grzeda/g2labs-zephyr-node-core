/*
 * Smallest Application on the Node core: proves the module builds into an
 * MCUboot image for the ESP32-C6.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/logging/log.h>
#include <node/version.h>

LOG_MODULE_REGISTER(minimal, LOG_LEVEL_INF);

int main(void)
{
	LOG_INF("node core %s", node_version());
	return 0;
}
