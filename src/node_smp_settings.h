/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Settings over SMP (ISSUE-0006): the decision and the write of the MCUmgr settings access hook.
 * The kernel-bound hook (node_smp.c) only maps node_smp_settings_write()'s result to an MCUmgr
 * rc. Reasons (*err, *why) go to the Node's log only: the client gets MGMT_ERR_EACCESSDENIED
 * without a reason, as the hook cannot set the response's "rsn" on the Zephyr pin.
 */

#ifndef NODE_SMP_SETTINGS_H_
#define NODE_SMP_SETTINGS_H_

#include <stddef.h>

/* MCUmgr's settings access types (enum settings_mgmt_access_types), same order. */
enum node_smp_op {
	NODE_SMP_OP_READ,
	NODE_SMP_OP_WRITE,
	NODE_SMP_OP_DELETE,
	NODE_SMP_OP_COMMIT,
	NODE_SMP_OP_LOAD,
	NODE_SMP_OP_SAVE,
};

#define NODE_SMP_DENY  0 /* refused; *err holds the reason (logged, not sent to the client) */
#define NODE_SMP_WRITE 1 /* write "<tree>/<key>" of a Field in its own tree */

/*
 * Decides an SMP settings access of `name` with the value val[0..len) (not NUL-terminated).
 * Only a write of "<tree>/<key>" (node_field_tree(): "app" or "node") of a Field flagged NODE_FF_SMP_WRITABLE that is not a SECRET,
 * with a value of at most NODE_FIELD_STR_MAX - 1 bytes and no NUL, is allowed.
 */
int node_smp_settings_decide(enum node_smp_op op, const char *name, const char *val, size_t len,
			     const char **err);

/*
 * The hook's write: decide, copy val[0..len) into a bounded buffer and NUL-terminate it,
 * node_config_set(<key>, copy), wipe the buffer. 0 on success; a negative errno on refusal
 * (-EACCES) or validation/storage failure (node_config_set()'s rc), with *why set to the
 * decide reason or node_config_errmsg_buf() text. *why points into one static buffer: only
 * the MCUmgr work queue may call this (not the shell or the web).
 */
int node_smp_settings_write(const char *name, const void *val, size_t len, const char **why);

#endif /* NODE_SMP_SETTINGS_H_ */
