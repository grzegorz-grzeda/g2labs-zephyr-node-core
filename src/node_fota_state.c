/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Pure FOTA seams (see node_fota_state.h): run state, image URL check, confirmation policy. */

#include <errno.h>
#include <string.h>
#include <node/config.h>

#include "fota_image.h"
#include "node_fota_state.h"

/* The fw_url Field's storage, NUL included. */
#define URL_MAX (sizeof(((struct node_config *)0)->fw_url) - 1)

int node_fota_state_start(struct node_fota_state *s)
{
	if (s->st.state == NODE_FOTA_DOWNLOADING || s->st.state == NODE_FOTA_DONE ||
	    s->st.state == NODE_FOTA_SMP_UPLOAD) {
		return -EBUSY;
	}
	s->st.state = NODE_FOTA_DOWNLOADING;
	s->st.pct = 0;
	s->st.err[0] = '\0';
	return 0;
}

void node_fota_state_progress(struct node_fota_state *s, int pct)
{
	if (s->st.state != NODE_FOTA_DOWNLOADING || pct < 0) {
		return;
	}
	if (pct > 100) {
		pct = 100;
	}
	if (pct > s->st.pct) {
		s->st.pct = (uint8_t)pct;
	}
}

void node_fota_state_fail(struct node_fota_state *s, const char *err)
{
	if (s->st.state != NODE_FOTA_DOWNLOADING) {
		return;
	}
	s->st.state = NODE_FOTA_FAILED;
	strncpy(s->st.err, err != NULL ? err : "", sizeof(s->st.err) - 1);
	s->st.err[sizeof(s->st.err) - 1] = '\0';
}

void node_fota_state_done(struct node_fota_state *s)
{
	if (s->st.state != NODE_FOTA_DOWNLOADING) {
		return;
	}
	s->st.state = NODE_FOTA_DONE;
	s->st.pct = 100;
	s->st.err[0] = '\0';
}

void node_fota_state_get(const struct node_fota_state *s, struct node_fota_status *out)
{
	*out = s->st;
	out->err[sizeof(out->err) - 1] = '\0';
}

int node_fota_url_check(const char *url, const char **err)
{
	const char *host;

	if (url == NULL || url[0] == '\0') {
		*err = "No image URL set";
		return -EINVAL;
	}
	if (strlen(url) > URL_MAX) {
		*err = "Image URL too long (at most 127 characters)";
		return -EINVAL;
	}
	if (!strncmp(url, "https://", 8)) {
		*err = "https needs TLS, which the Node does not have: use http://";
		return -EINVAL;
	}
	if (strncmp(url, "http://", 7)) {
		*err = "Image URL must start with http://";
		return -EINVAL;
	}
	host = url + 7;
	if (*host == '\0' || *host == '/' || *host == ':') {
		*err = "No host in the image URL";
		return -EINVAL;
	}
	return 0;
}

bool node_confirm_due(bool mqtt_enabled, bool wifi_l4_up, bool mqtt_connected)
{
	return mqtt_enabled ? mqtt_connected : wifi_l4_up;
}

void node_fota_state_smp(struct node_fota_state *s, bool active)
{
	if (active) {
		if (s->st.state == NODE_FOTA_DOWNLOADING || s->st.state == NODE_FOTA_DONE) {
			return; /* refused by node_fota_state_smp_allowed() */
		}
		s->smp = true;
		s->st.state = NODE_FOTA_SMP_UPLOAD;
		s->st.pct = 0;
		s->st.err[0] = '\0';
	} else if (s->smp) {
		s->smp = false;
		s->st.state = NODE_FOTA_IDLE;
		s->st.pct = 0;
		s->st.err[0] = '\0';
	}
}

bool node_fota_state_smp_allowed(const struct node_fota_state *s)
{
	return s->st.state != NODE_FOTA_DOWNLOADING && s->st.state != NODE_FOTA_DONE;
}

int node_fota_finish_check(size_t hdr_len, size_t done, size_t content_len_or_0,
			   size_t img_total_or_0, const char **why)
{
	if (hdr_len < FOTA_IMG_HDR_LEN || done < FOTA_IMG_HDR_LEN) {
		*why = "shorter than an image header";
		return -EIO;
	}
	if (content_len_or_0 != 0 && done != content_len_or_0) {
		*why = "incomplete: length differs from Content-Length";
		return -EIO;
	}
	if (img_total_or_0 != 0 && done < img_total_or_0) {
		*why = "incomplete: shorter than the image";
		return -EIO;
	}
	return 0;
}

enum node_confirm_action node_confirm_action(bool already_confirmed, bool due)
{
	return !already_confirmed && due ? NODE_CONFIRM_WRITE : NODE_CONFIRM_NONE;
}

bool node_confirm_keep_timer(int write_rc)
{
	return write_rc != 0;
}
