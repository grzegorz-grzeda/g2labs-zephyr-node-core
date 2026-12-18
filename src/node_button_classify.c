/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* BOOT button press classes (zled button.c timings). */

#include <node/button.h>

#define DEBOUNCE_MS  40
#define SHORT_MAX_MS 1000

enum node_press node_button_classify(uint32_t held_ms)
{
	if (held_ms < DEBOUNCE_MS) {
		return NODE_PRESS_NONE;
	}
	return held_ms <= SHORT_MAX_MS ? NODE_PRESS_SHORT : NODE_PRESS_LONG;
}
