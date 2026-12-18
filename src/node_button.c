/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * BOOT button (zled button.c, alias sw0): a short press goes to node_app_button_short();
 * holding it for NODE_BUTTON_FACTORY_HOLD_MS erases the settings partition (Wi-Fi, Fields,
 * state) and reboots: the Factory reset. node_app_factory_armed() runs right before the erase.
 */

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/storage/flash_map.h>
#include <node/button.h>
#include <node/node.h>
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

static const struct gpio_dt_spec btn = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static struct gpio_callback btn_cb;
static int64_t pressed_at; /* written and read only in the ISR */

static void short_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	node_app_button_short();
}
static K_WORK_DEFINE(short_work, short_handler);

static void factory_handler(struct k_work *work)
{
	const struct flash_area *fa;

	ARG_UNUSED(work);
	LOG_WRN("factory reset: erasing settings");
	node_app_factory_armed();
	if (flash_area_open(PARTITION_ID(storage_partition), &fa) == 0) {
		flash_area_erase(fa, 0, fa->fa_size);
		flash_area_close(fa);
	}
	k_sleep(K_MSEC(500));
	/* No Application hook: it could write settings back into the erased partition. */
	node_reboot_ex("factory reset", false);
}
static K_WORK_DELAYABLE_DEFINE(factory_work, factory_handler);

static void btn_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	int64_t now = k_uptime_get();
	int64_t held;

	ARG_UNUSED(dev);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);
	if (gpio_pin_get_dt(&btn) > 0) {
		pressed_at = now;
		k_work_reschedule(&factory_work, K_MSEC(NODE_BUTTON_FACTORY_HOLD_MS));
		return;
	}
	k_work_cancel_delayable(&factory_work);
	held = now - pressed_at;
	if (pressed_at != 0 && held >= 0 && held <= UINT32_MAX &&
	    node_button_classify((uint32_t)held) == NODE_PRESS_SHORT) {
		k_work_submit(&short_work);
	}
	pressed_at = 0;
}

int node_button_init(void)
{
	int rc;

	if (!gpio_is_ready_dt(&btn)) {
		LOG_ERR("button: gpio not ready");
		return -ENODEV;
	}
	rc = gpio_pin_configure_dt(&btn, GPIO_INPUT);
	if (rc == 0) {
		rc = gpio_pin_interrupt_configure_dt(&btn, GPIO_INT_EDGE_BOTH);
	}
	if (rc) {
		LOG_ERR("button: %d", rc);
		return rc;
	}
	gpio_init_callback(&btn_cb, btn_isr, BIT(btn.pin));
	return gpio_add_callback_dt(&btn, &btn_cb);
}
