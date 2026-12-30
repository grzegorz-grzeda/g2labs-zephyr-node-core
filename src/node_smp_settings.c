/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Settings over SMP (ISSUE-0006): which MCUmgr settings accesses are allowed, and the write of an
 * allowed one. Refusal reasons are zled's words (src/smp_hooks.c); they are logged on the Node
 * only, never sent to the client (see node_smp_settings.h).
 */

#include <errno.h>
#include <string.h>
#include <node/config.h>

#include "node_internal.h"
#include "node_smp_settings.h"

/* The raw settings group would read, delete and write any key: never without the hook. */
#if defined(CONFIG_MCUMGR_GRP_SETTINGS) && !defined(CONFIG_NODE_SMP_SETTINGS)
#error "CONFIG_MCUMGR_GRP_SETTINGS needs CONFIG_NODE_SMP_SETTINGS (the Node's access hook)"
#endif

/* The Field named "<tree>/<key>" in its own tree ("app/" or "node/"), or NULL; *key: its key. */
static const struct node_field *smp_field(const char *name, const char **key)
{
	const struct node_field *f;
	const char *slash = name != NULL ? strchr(name, '/') : NULL;
	size_t tlen;

	if (slash == NULL) {
		return NULL;
	}
	f = node_field_find(slash + 1);
	if (f == NULL) {
		return NULL;
	}
	tlen = strlen(node_field_tree(f));
	if ((size_t)(slash - name) != tlen || strncmp(name, node_field_tree(f), tlen) != 0) {
		return NULL;
	}
	if (key != NULL) {
		*key = slash + 1;
	}
	return f;
}

int node_smp_settings_decide(enum node_smp_op op, const char *name, const char *val, size_t len,
			     const char **err)
{
	const struct node_field *f;

	/* Reads, deletes, loads, saves and commits: no stored value is read back, none is lost. */
	if (op != NODE_SMP_OP_WRITE) {
		*err = "only writes";
		return NODE_SMP_DENY;
	}
	f = smp_field(name, NULL);
	/* A SECRET is refused even when a hand-written descriptor flags it writable. */
	if (f == NULL || !(f->flags & NODE_FF_SMP_WRITABLE) || f->type == NODE_FT_SECRET) {
		*err = "not writable over SMP";
		return NODE_SMP_DENY;
	}
	if (len >= NODE_FIELD_STR_MAX) {
		*err = "value too long";
		return NODE_SMP_DENY;
	}
	/* Stored as text without a NUL (ADR-0003): a NUL anywhere is not a value we write. */
	if (len > 0 && (val == NULL || memchr(val, '\0', len) != NULL)) {
		*err = "not text";
		return NODE_SMP_DENY;
	}
	return NODE_SMP_WRITE;
}

int node_smp_settings_write(const char *name, const void *val, size_t len, const char **why)
{
	/*
	 * Holds the message of a failed set after the call. MCUmgr handles one request at a time
	 * on its work queue, the only caller besides the unit tests: one buffer is enough.
	 */
	static char msg[NODE_CONFIG_ERRMSG_MAX];
	char text[NODE_FIELD_STR_MAX];
	const char *key;
	int rc;

	if (node_smp_settings_decide(NODE_SMP_OP_WRITE, name, val, len, why) != NODE_SMP_WRITE) {
		return -EACCES;
	}
	/* decide() allowed len < NODE_FIELD_STR_MAX bytes without a NUL. */
	(void)smp_field(name, &key);
	if (len > 0) {
		memcpy(text, val, len);
	}
	text[len] = '\0';
	rc = node_config_set(key, text);
	/* Not a secret (decide), but wiped like every value buffer of the module. */
	for (volatile char *p = text; p < text + sizeof(text); p++) {
		*p = '\0';
	}
	if (rc != 0) {
		*why = node_config_errmsg_buf(node_field_find(key), rc, msg, sizeof(msg));
		return rc;
	}
	*why = NULL;
	return 0;
}
