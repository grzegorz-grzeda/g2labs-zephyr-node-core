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
 * A new image (after FOTA) is confirmed once it works (node_confirm_due): with CONFIG_NODE_MQTT
 * MQTT calls node_health_image_ok() on its first broker connection (zled ADR-0004, ISSUE-0007);
 * without MQTT the first L4 connection of the Wi-Fi station confirms it. If nothing confirms it
 * within CONFIRM_TIMEOUT the Node reboots and MCUboot goes back to the previous image.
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
#if defined(CONFIG_MCUBOOT_IMG_MANAGER) && !defined(CONFIG_NODE_MQTT)
#if !defined(CONFIG_NET_CONNECTION_MANAGER) || !defined(CONFIG_WIFI)
#error "No MQTT: a new image is confirmed on Wi-Fi L4 up, which needs NET_CONNECTION_MANAGER"
#endif
#include <zephyr/net/net_event.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#define CONFIRM_ON_L4 1
#endif
#include <node/health.h>
#include "node_fota_state.h"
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
static K_MUTEX_DEFINE(confirm_lock);
/* Set once the image is confirmed: later calls and L4 events return at once. */
static atomic_t confirmed;

void node_health_image_ok(void)
{
	int rc;

	if (atomic_get(&confirmed)) {
		return;
	}
	k_mutex_lock(&confirm_lock, K_FOREVER);
	if (node_confirm_action(boot_is_img_confirmed(), true) != NODE_CONFIRM_WRITE) {
		k_mutex_unlock(&confirm_lock);
		return;
	}
	rc = boot_write_img_confirmed();
	if (node_confirm_keep_timer(rc)) {
		/* The revert timer stays armed: a later confirm may still work. */
		LOG_ERR("confirming the image failed: %d", rc);
		k_mutex_unlock(&confirm_lock);
		return;
	}
	k_work_cancel_delayable(&confirm_work);
	atomic_set(&confirmed, 1);
	k_mutex_unlock(&confirm_lock);
	LOG_INF("image confirmed");
}
#else
void node_health_image_ok(void)
{
}
#endif

#if defined(CONFIRM_ON_L4)
static struct net_mgmt_event_callback l4_cb;

/* Without MQTT: the station's first L4 connection is the image's proof of life. */
static void l4_event(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface)
{
	ARG_UNUSED(cb);
	if (atomic_get(&confirmed)) {
		return; /* stays registered: no removal from inside the handler */
	}
	if (event == NET_EVENT_L4_CONNECTED && iface == net_if_get_wifi_sta() &&
	    node_confirm_due(IS_ENABLED(CONFIG_NODE_MQTT), true, false)) {
		node_health_image_ok();
	}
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
		LOG_INF("new image: confirming after the first %s connection",
			IS_ENABLED(CONFIG_NODE_MQTT) ? "MQTT" : "Wi-Fi");
		k_work_reschedule(&confirm_work, CONFIRM_TIMEOUT);
#if defined(CONFIRM_ON_L4)
		net_mgmt_init_event_callback(&l4_cb, l4_event, NET_EVENT_L4_CONNECTED);
		net_mgmt_add_event_callback(&l4_cb);
#endif
	}
#endif
	return workq_ch < 0 ? workq_ch : 0;
}
