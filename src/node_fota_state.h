/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Pure FOTA seams (no kernel calls, unit tested): run state, URL check, confirmation policy. */

#ifndef NODE_FOTA_STATE_H_
#define NODE_FOTA_STATE_H_

#include <stdbool.h>
#include <stddef.h>
#include <node/fota.h>

/* Zero-initialised = idle. fota.c guards it with its own lock. */
struct node_fota_state {
	struct node_fota_status st;
	bool smp; /* an SMP upload is running (node_fota_state_smp) */
};

/* IDLE or FAILED -> DOWNLOADING at 0 %, err cleared: 0. DOWNLOADING or DONE: -EBUSY. */
int node_fota_state_start(struct node_fota_state *s);
/* DOWNLOADING only: pct clamped to 0..100, never lower than before. Else ignored. */
void node_fota_state_progress(struct node_fota_state *s, int pct);
/* DOWNLOADING -> FAILED with err (cut to NODE_FOTA_ERR_MAX - 1, NULL = ""). Else ignored. */
void node_fota_state_fail(struct node_fota_state *s, const char *err);
/* DOWNLOADING -> DONE at 100 %. Else ignored. */
void node_fota_state_done(struct node_fota_state *s);
void node_fota_state_get(const struct node_fota_state *s, struct node_fota_status *out);

/*
 * An SMP upload started (active) or stopped. While active, start is -EBUSY and the phase reads
 * NODE_FOTA_SMP_UPLOAD; when it stops the phase is IDLE again.
 */
void node_fota_state_smp(struct node_fota_state *s, bool active);
/* May an SMP upload start now? false while an HTTP pull is DOWNLOADING. */
bool node_fota_state_smp_allowed(const struct node_fota_state *s);

/*
 * Is a finished HTTP download a whole image? hdr_len: header bytes seen (FOTA_IMG_HDR_LEN
 * needed); done: body bytes written; content_len_or_0: Content-Length (0 = not sent);
 * img_total_or_0: header + image + TLVs from the image header (0 = unknown). 0, or -EIO with
 * *why set to a short reason.
 */
int node_fota_finish_check(size_t hdr_len, size_t done, size_t content_len_or_0,
			   size_t img_total_or_0, const char **why);

/*
 * An image URL fit to start a pull: plain http://host[:port][/path], at most 127 chars
 * (the fw_url Field). 0, or -EINVAL with *err set to a short user message.
 */
int node_fota_url_check(const char *url, const char **err);

/*
 * Confirm the running image now? With MQTT: on the broker connection (zled ADR-0004).
 * Without MQTT: when Wi-Fi is up (L4 connected).
 */
bool node_confirm_due(bool mqtt_enabled, bool wifi_l4_up, bool mqtt_connected);

enum node_confirm_action {
	NODE_CONFIRM_NONE,  /* already confirmed, or not due yet */
	NODE_CONFIRM_WRITE, /* boot_write_img_confirmed() now */
};

enum node_confirm_action node_confirm_action(bool already_confirmed, bool due);

/* After boot_write_img_confirmed() returned write_rc: keep the revert timer armed? */
bool node_confirm_keep_timer(int write_rc);

#endif /* NODE_FOTA_STATE_H_ */
