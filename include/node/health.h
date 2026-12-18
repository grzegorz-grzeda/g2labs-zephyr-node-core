/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Task watchdog channels (CONFIG_NODE_HEALTH). */

#ifndef NODE_HEALTH_H_
#define NODE_HEALTH_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Adds a task watchdog channel; feed it with task_wdt_feed(). A channel that starves reboots
 * the Node and the next boot reports "watchdog: <name>" as the reset cause. `name` must stay
 * valid (a string literal). Returns the channel id or a negative errno.
 */
int node_wdt_add(uint32_t timeout_ms, const char *name);

#ifdef __cplusplus
}
#endif

#endif /* NODE_HEALTH_H_ */
