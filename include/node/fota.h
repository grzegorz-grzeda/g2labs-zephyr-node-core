/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* FOTA: HTTP pull from the fw_url Field (CONFIG_NODE_FOTA_HTTP). */

#ifndef NODE_FOTA_H_
#define NODE_FOTA_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum node_fota_phase {
	NODE_FOTA_IDLE,        /* nothing ran since boot */
	NODE_FOTA_DOWNLOADING, /* busy: pct counts 0..100 */
	NODE_FOTA_FAILED,      /* the last run failed: err says why; a new run may start */
	NODE_FOTA_DONE,        /* image written, the Node restarts into it */
	NODE_FOTA_SMP_UPLOAD,  /* an SMP (mcumgr) upload is running: no HTTP pull meanwhile */
};

/* Short error text, NUL included (longer texts are cut). */
#define NODE_FOTA_ERR_MAX 48

struct node_fota_status {
	enum node_fota_phase state;
	uint8_t pct;                 /* 0..100, never goes down within one run */
	char err[NODE_FOTA_ERR_MAX]; /* FAILED: why; "" otherwise */
};

/*
 * Starts an HTTP pull from url, or from the fw_url Field when NULL. 0, -EBUSY while a run is
 * going (or done, waiting for the restart, or an SMP upload
 * runs), -EINVAL for a bad or empty URL.
 */
int node_fota_start(const char *url_or_null);

/* Copies the current state. 0. */
int node_fota_status(struct node_fota_status *out);

#ifdef __cplusplus
}
#endif

#endif /* NODE_FOTA_H_ */
