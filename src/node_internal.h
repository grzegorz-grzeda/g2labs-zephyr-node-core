/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Module-internal seams between the core parts. Not for Applications. */

#ifndef NODE_INTERNAL_H_
#define NODE_INTERNAL_H_

#include <stdbool.h>
#include <zephyr/toolchain.h>

/* MQTT (no-ops without CONFIG_NODE_MQTT; real code in ISSUE-0007). */
void node_mqtt_going_down(void);
void node_mqtt_clock_changed(void); /* first sync or new zone: republish diagnostics */
void node_mqtt_fota_progress(int pct);

/* node_reboot() with node_reboot_prepare_ex(why, app_hook). */
FUNC_NORETURN void node_reboot_ex(const char *why, bool app_hook);

/* Forgets the stored reboot reason (node_init, after logging it). */
void node_reboot_reason_clear(void);

/* Kernel-bound parts started by node_init()/node_start(). */
int node_diag_init(void);
const char *node_diag_reset_cause(void);
int node_health_init(void);
/* Name of the task watchdog channel that caused the last reset (once), or NULL. */
const char *node_health_wdt_task(void);
/* The running image works: confirm it (MQTT calls this after its first connection). */
void node_health_image_ok(void);
int node_clock_init(void);
/* on_change of the core "tz" and "ntp" Fields: apply the zone / sync again. */
struct node_field;
void node_clock_tz_changed(const struct node_field *f);
void node_clock_ntp_changed(const struct node_field *f);
int node_button_init(void);
void node_wifi_start(void);
int node_provision_start(void);
bool node_provision_active(void);

#endif /* NODE_INTERNAL_H_ */
