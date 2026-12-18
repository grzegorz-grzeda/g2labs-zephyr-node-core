/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Health: task watchdog and image confirmation (zled health.c).
 *
 * Watchdog channels: the system work queue is fed by a work item every second; other threads
 * add their own channel (node_wdt_add). A channel that starves reboots the chip; the hardware
 * watchdog (alias watchdog0) backs up the task watchdog itself. The channel name survives the
 * reboot in no-init RAM and shows up as the reset cause "watchdog: <name>".
 *
 * A new image (after FOTA) is confirmed by node_health_image_ok(), which MQTT calls once it
 * has reached the broker (ISSUE-0005/0007). If nothing confirms it within CONFIRM_TIMEOUT the
 * Node reboots and MCUboot goes back to the previous image.
 */

#include <string.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/task_wdt/task_wdt.h>
#if defined(CONFIG_MCUBOOT_IMG_MANAGER)
#include <zephyr/dfu/mcuboot.h>
#endif
#include <node/health.h>
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

#define WORKQ_PERIOD    K_SECONDS(1)
#define WORKQ_TIMEOUT   10000
#define CONFIRM_TIMEOUT K_MINUTES(5)
#define WDT_MAGIC       0x77647421U
#define WDT_NAME_MAX    16

static __noinit uint32_t wdt_magic;
static __noinit char wdt_task[WDT_NAME_MAX];
static int workq_ch = -1;

static void wdt_expired(int channel, void *name)
{
	ARG_UNUSED(channel);
	wdt_magic = WDT_MAGIC;
	strncpy(wdt_task, name != NULL ? name : "?", sizeof(wdt_task) - 1);
	wdt_task[sizeof(wdt_task) - 1] = '\0';
	sys_reboot(SYS_REBOOT_COLD);
}

const char *node_health_wdt_task(void)
{
	static char task[WDT_NAME_MAX];

	if (wdt_magic != WDT_MAGIC) {
		return NULL;
	}
	wdt_magic = 0;
	memcpy(task, wdt_task, sizeof(task));
	task[sizeof(task) - 1] = '\0';
	return task;
}

static void workq_feed(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(workq_work, workq_feed);

static void workq_feed(struct k_work *work)
{
	ARG_UNUSED(work);
	task_wdt_feed(workq_ch);
	k_work_reschedule(&workq_work, WORKQ_PERIOD);
}

int node_wdt_add(uint32_t timeout_ms, const char *name)
{
	return task_wdt_add(timeout_ms, wdt_expired, (void *)name);
}

#if defined(CONFIG_MCUBOOT_IMG_MANAGER)
static void confirm_timeout(struct k_work *work)
{
	ARG_UNUSED(work);
	LOG_ERR("new image never confirmed; rebooting to the previous one");
	k_sleep(K_SECONDS(1));
	sys_reboot(SYS_REBOOT_COLD);
}
static K_WORK_DELAYABLE_DEFINE(confirm_work, confirm_timeout);

void node_health_image_ok(void)
{
	if (!boot_is_img_confirmed()) {
		k_work_cancel_delayable(&confirm_work);
		boot_write_img_confirmed();
		LOG_INF("image confirmed");
	}
}
#else
void node_health_image_ok(void)
{
}
#endif

int node_health_init(void)
{
	const struct device *hw = DEVICE_DT_GET_OR_NULL(DT_ALIAS(watchdog0));
	int rc = task_wdt_init(hw != NULL && device_is_ready(hw) ? hw : NULL);

	if (rc != 0) {
		LOG_ERR("task wdt: %d", rc);
		return rc;
	}
	workq_ch = node_wdt_add(WORKQ_TIMEOUT, "sysworkq");
	k_work_reschedule(&workq_work, K_NO_WAIT);

#if defined(CONFIG_MCUBOOT_IMG_MANAGER)
	if (!boot_is_img_confirmed()) {
		LOG_INF("new image: confirming after the first MQTT connection");
		k_work_reschedule(&confirm_work, CONFIRM_TIMEOUT);
	}
#endif
	return workq_ch < 0 ? workq_ch : 0;
}
