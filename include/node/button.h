/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* BOOT button: short press to the Application, 10 s hold = Factory reset. */

#ifndef NODE_BUTTON_H_
#define NODE_BUTTON_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NODE_BUTTON_FACTORY_HOLD_MS 10000

enum node_press {
	NODE_PRESS_NONE,  /* bounce: shorter than 40 ms */
	NODE_PRESS_SHORT, /* 40..1000 ms: node_app_button_short() */
	NODE_PRESS_LONG,  /* over 1000 ms: no action (Factory reset only by the hold timer) */
};

/* Classifies a release after held_ms. */
enum node_press node_button_classify(uint32_t held_ms);

#ifdef __cplusplus
}
#endif

#endif /* NODE_BUTTON_H_ */
