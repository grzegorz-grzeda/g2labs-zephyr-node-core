/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Reboot preparation (pure part of node_reboot()) and the weak default hooks. The reason is
 * kept in no-init RAM so it survives the warm reset; a magic word tells it from garbage after
 * power-on.
 */

#include <stdint.h>
#include <string.h>
#include <zephyr/linker/section_tags.h>
#include <zephyr/toolchain.h>
#include <node/node.h>
#include "node_internal.h"

#define REASON_MAGIC 0x72656173U /* "reas" */

static __noinit struct {
	uint32_t magic;
	char why[48];
} last;

void node_reboot_prepare(const char *why)
{
	node_reboot_prepare_ex(why, true);
}

void node_reboot_prepare_ex(const char *why, bool app_hook)
{
	/* The new reason exists only once the hooks are done; until then none is stored. */
	last.magic = 0;
	if (app_hook) {
		node_app_pre_reboot();
	}
	node_mqtt_going_down();
	strncpy(last.why, why != NULL ? why : "", sizeof(last.why) - 1);
	last.why[sizeof(last.why) - 1] = '\0';
	last.magic = REASON_MAGIC;
}

const char *node_last_reboot_reason(void)
{
	if (last.magic != REASON_MAGIC) {
		return NULL;
	}
	last.why[sizeof(last.why) - 1] = '\0';
	return last.why;
}

void node_reboot_reason_clear(void)
{
	last.magic = 0;
}

__weak void node_app_pre_reboot(void)
{
}

__weak void node_app_button_short(void)
{
}

__weak void node_app_factory_armed(void)
{
}

__weak int node_app_diag_extra(char *buf, size_t len)
{
	ARG_UNUSED(buf);
	ARG_UNUSED(len);
	return 0;
}

/*
 * MQTT seams: no-ops until CONFIG_NODE_MQTT brings the real ones (ISSUE-0007). Weak, so the
 * MQTT code (and the unit tests) override them.
 */
__weak void node_mqtt_going_down(void)
{
}

__weak void node_mqtt_clock_changed(void)
{
}

__weak void node_mqtt_fota_progress(int pct)
{
	ARG_UNUSED(pct);
}
