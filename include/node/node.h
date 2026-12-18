/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Node lifecycle and the Application hooks. An Application's main():
 *	node_init(); <Application inits>; node_start();
 */

#ifndef NODE_NODE_H_
#define NODE_NODE_H_

#include <stdbool.h>
#include <stddef.h>
#include <zephyr/toolchain.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Device ID, settings (subsystem + load), diagnostics, health. Application inits run after. */
int node_init(void);

/* Clock, button, Wi-Fi, Configuration page (later: MQTT). */
int node_start(void);

/* node_reboot_prepare_ex(why, true), flush the log, cold reboot. */
FUNC_NORETURN void node_reboot(const char *why);

/*
 * The part of node_reboot() before the reset, in this order: node_app_pre_reboot(), the MQTT
 * "going down" notice, then the reason is stored (survives the reboot in no-init RAM).
 */
void node_reboot_prepare(const char *why);

/*
 * As node_reboot_prepare(); app_hook false skips node_app_pre_reboot() (Factory reset: the
 * settings were erased raw and the Application must not write them again).
 */
void node_reboot_prepare_ex(const char *why, bool app_hook);

/* Reason given to the last node_reboot_prepare[_ex]() (stored after the hooks; prepare clears
 * the previous one first, so a hook that hangs loses it), or NULL if none is stored. */
const char *node_last_reboot_reason(void);

/*
 * Application hooks: weak no-op defaults in the module; an Application defines the ones it
 * needs (one consumer each).
 */
void node_app_pre_reboot(void);    /* first thing in node_reboot() (water-meter: save meter) */
void node_app_button_short(void);  /* BOOT button short press (40..1000 ms) */
void node_app_factory_armed(void); /* right before the Factory reset erase (zled: red light) */
/* Appends Application keys to the diagnostics, e.g. ,"temperature":-1.5 ; chars written or <0. */
int node_app_diag_extra(char *buf, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NODE_NODE_H_ */
