/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * SMP (MCUmgr over UDP 1337, img and os groups) hooks (zled smp_hooks.c):
 * - `os reset` tells Home Assistant the Node goes offline and flushes the log, then MCUmgr
 *   resets.
 * - An image upload is refused (MGMT_ERR_EBUSY) while an HTTP pull writes slot 1; a running
 *   upload blocks the HTTP pull and shows on the Firmware tab until it stops, completes or is
 *   idle for UPLOAD_IDLE.
 *
 * SMP is unauthenticated (D16, SPEC-0002): any client on the LAN that reaches UDP 1337 can
 * upload, test, confirm and erase images and reset the Node. MCUboot's signature check and
 * downgrade prevention limit what a new image can be; network segmentation limits who can try.
 */

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
#include <zephyr/mgmt/mcumgr/mgmt/callbacks.h>
#include <zephyr/mgmt/mcumgr/mgmt/mgmt_defines.h>
#include <zephyr/mgmt/mcumgr/grp/os_mgmt/os_mgmt_callbacks.h>

#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

static enum mgmt_cb_return reset_cb(uint32_t event, enum mgmt_cb_return prev_status, int32_t *rc,
				    uint16_t *group, bool *abort_more, void *data,
				    size_t data_size)
{
	ARG_UNUSED(event);
	ARG_UNUSED(prev_status);
	ARG_UNUSED(rc);
	ARG_UNUSED(group);
	ARG_UNUSED(abort_more);
	ARG_UNUSED(data);
	ARG_UNUSED(data_size);
	LOG_WRN("restart: requested over SMP");
	node_mqtt_going_down(); /* MCUmgr resets 250 ms later */
	log_panic();            /* flush the log before that */
	return MGMT_CB_OK;
}

static struct mgmt_callback reset_hook = {
	.callback = reset_cb,
	.event_id = MGMT_EVT_OP_OS_MGMT_RESET,
};

#if defined(CONFIG_NODE_FOTA_HTTP)
#define UPLOAD_IDLE K_SECONDS(60)

static void upload_idle(struct k_work *work)
{
	ARG_UNUSED(work);
	LOG_WRN("SMP upload idle: HTTP pull allowed again");
	node_fota_smp_end();
}
static K_WORK_DELAYABLE_DEFINE(idle_work, upload_idle);

/* Every upload chunk, before it is written. */
static enum mgmt_cb_return chunk_cb(uint32_t event, enum mgmt_cb_return prev_status, int32_t *rc,
				    uint16_t *group, bool *abort_more, void *data,
				    size_t data_size)
{
	ARG_UNUSED(event);
	ARG_UNUSED(prev_status);
	ARG_UNUSED(group);
	ARG_UNUSED(abort_more);
	ARG_UNUSED(data);
	ARG_UNUSED(data_size);
	if (!node_fota_smp_begin()) {
		LOG_WRN("SMP upload refused: an HTTP update is running");
		*rc = MGMT_ERR_EBUSY;
		return MGMT_CB_ERROR_RC;
	}
	k_work_reschedule(&idle_work, UPLOAD_IDLE);
	return MGMT_CB_OK;
}

/* Upload stopped (error) or complete (pending test). */
static enum mgmt_cb_return end_cb(uint32_t event, enum mgmt_cb_return prev_status, int32_t *rc,
				  uint16_t *group, bool *abort_more, void *data, size_t data_size)
{
	ARG_UNUSED(event);
	ARG_UNUSED(prev_status);
	ARG_UNUSED(rc);
	ARG_UNUSED(group);
	ARG_UNUSED(abort_more);
	ARG_UNUSED(data);
	ARG_UNUSED(data_size);
	k_work_cancel_delayable(&idle_work);
	node_fota_smp_end();
	return MGMT_CB_OK;
}

static struct mgmt_callback chunk_hook = {
	.callback = chunk_cb,
	.event_id = MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK,
};
static struct mgmt_callback end_hook = {
	.callback = end_cb,
	.event_id = MGMT_EVT_OP_IMG_MGMT_DFU_STOPPED | MGMT_EVT_OP_IMG_MGMT_DFU_PENDING,
};
#endif

static int node_smp_init(void)
{
	mgmt_callback_register(&reset_hook);
#if defined(CONFIG_NODE_FOTA_HTTP)
	mgmt_callback_register(&chunk_hook);
	mgmt_callback_register(&end_hook);
#endif
	return 0;
}

SYS_INIT(node_smp_init, APPLICATION, 99);
