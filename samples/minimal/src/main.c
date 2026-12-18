/*
 * Smallest Application on the Node core: joins Wi-Fi (or opens Setup mode), keeps time,
 * watches its health and reports diagnostics. Builds into an MCUboot image for the ESP32-C6.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <node/node.h>

int main(void)
{
	node_init();
	/* Application inits go here: settings are loaded, Wi-Fi is not up yet. */
	node_start();
	return 0;
}
