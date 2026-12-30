/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * SMP (MCUmgr over UDP 1337: img, os and settings groups) hooks (zled smp_hooks.c):
 * - `os reset` tells Home Assistant the Node goes offline and flushes the log, then MCUmgr
 *   resets.
 * - An image upload is refused (MGMT_ERR_EBUSY) while an HTTP pull writes slot 1; a running
 *   upload blocks the HTTP pull and shows on the Firmware tab until it stops, completes or is
 *   idle for UPLOAD_IDLE.
 *
 * - Settings over SMP (CONFIG_NODE_SMP_SETTINGS, ISSUE-0006): only a write of "<tree>/<key>"
 *   ("app/" or "node/", node_field_tree()) of a Field flagged NODE_FF_SMP_WRITABLE (never a
 *   SECRET). The hook itself sets the Field through node_config_set() (its own validation,
 *   stored, applied at once, on_change), then answers for MCUmgr so MCUmgr does no
 *   settings_runtime_set() of its own. Reads, deletes, loads,
 *   saves and commits are refused, so no stored secret can be read back over SMP. A client
 *   can still point host/user at its own broker, which then gets the stored MQTT password
 *   (SPEC-0002).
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

#if defined(CONFIG_NODE_SMP_SETTINGS)
#include <errno.h>
#include <string.h>
#include <zephyr/mgmt/mcumgr/grp/settings_mgmt/settings_mgmt_callbacks.h>

#include "node_smp_settings.h"
#endif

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

#if defined(CONFIG_NODE_SMP_SETTINGS)
BUILD_ASSERT(NODE_SMP_OP_WRITE == (int)SETTINGS_ACCESS_WRITE &&
		     NODE_SMP_OP_SAVE == (int)SETTINGS_ACCESS_SAVE,
	     "enum node_smp_op must follow enum settings_mgmt_access_types");

/* The client's setting name for the log: as is when printable, else a hex dump and "<binary>". */
static const char *log_name(const char *name)
{
	size_t n;

	if (name == NULL) {
		return "-";
	}
	n = strlen(name);
	for (size_t i = 0; i < n; i++) {
		if (name[i] < 0x20 || name[i] > 0x7e) {
			LOG_HEXDUMP_WRN(name, n, "SMP settings name, not printable:");
			return "<binary>";
		}
	}
	return name;
}

/*
 * Every settings access; node_smp_settings_write() does the work, this maps its result.
 * A refusal is MGMT_ERR_EACCESSDENIED; the reason is logged only: the pin's hook API has no way
 * to set the response's "rsn". A write done here is MGMT_CB_ERROR_RC with MGMT_ERR_EOK:
 * settings_mgmt_write() returns it as is, so the client gets success and MCUmgr skips its own
 * settings_runtime_set() (zled returned MGMT_CB_OK after its own settings_save_one(), and
 * MCUmgr then set the raw value a second time).
 */
static enum mgmt_cb_return settings_cb(uint32_t event, enum mgmt_cb_return prev_status,
				       int32_t *rc, uint16_t *group, bool *abort_more, void *data,
				       size_t data_size)
{
	const struct settings_mgmt_access *a = data;
	const char *why = NULL;
	int ret;

	ARG_UNUSED(event);
	ARG_UNUSED(group);
	ARG_UNUSED(data_size);
	if (prev_status != MGMT_CB_OK) {
		return MGMT_CB_OK; /* refused by an earlier hook: write nothing */
	}
	*abort_more = true;
	if (a->access == SETTINGS_ACCESS_WRITE) {
		ret = node_smp_settings_write(a->name, a->val,
					      a->val_length != NULL ? *a->val_length : 0, &why);
	} else {
		(void)node_smp_settings_decide((enum node_smp_op)a->access, a->name, NULL, 0, &why);
		ret = -EACCES;
	}
	if (ret != 0) {
		LOG_WRN("SMP settings refused (%s): %s", log_name(a->name), why ? why : "-");
		*rc = MGMT_ERR_EACCESSDENIED;
		return MGMT_CB_ERROR_RC;
	}
	LOG_INF("%s set over SMP", log_name(a->name));
	*rc = MGMT_ERR_EOK;
	return MGMT_CB_ERROR_RC;
}

static struct mgmt_callback settings_hook = {
	.callback = settings_cb,
	.event_id = MGMT_EVT_OP_SETTINGS_MGMT_ACCESS,
};
#endif

static int node_smp_init(void)
{
	mgmt_callback_register(&reset_hook);
#if defined(CONFIG_NODE_SMP_SETTINGS)
	mgmt_callback_register(&settings_hook);
#endif
#if defined(CONFIG_NODE_FOTA_HTTP)
	mgmt_callback_register(&chunk_hook);
	mgmt_callback_register(&end_hook);
#endif
	return 0;
}

SYS_INIT(node_smp_init, APPLICATION, 99);
