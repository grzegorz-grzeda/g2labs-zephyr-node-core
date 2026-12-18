/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* `node config list|get|set|clear`. A secret is shown as <set>/<unset>, never its value. */

#include <errno.h>
#include <string.h>
#include <zephyr/shell/shell.h>
#include <node/config.h>

#include "node_internal.h"

static void print_field(const struct shell *sh, const struct node_field *f)
{
	char buf[NODE_FIELD_STR_MAX];
	int rc;

	if (f->type == NODE_FT_SECRET) {
		shell_print(sh, "%s = %s", f->key, node_config_is_set(f->key) ? "<set>" : "<unset>");
		return;
	}
	rc = node_config_get(f->key, buf, sizeof(buf));
	if (rc < 0) {
		shell_print(sh, "%s = <error %d>", f->key, rc);
	} else {
		shell_print(sh, "%s = %s", f->key, buf);
	}
}

static int cmd_list(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	STRUCT_SECTION_FOREACH(node_field_group, g) {
		for (size_t i = 0; i < g->count; i++) {
			print_field(sh, &g->fields[i]);
		}
	}
	return 0;
}

static int cmd_get(const struct shell *sh, size_t argc, char **argv)
{
	const struct node_field *f = node_field_find(argv[1]);

	ARG_UNUSED(argc);
	if (f == NULL) {
		shell_error(sh, "%s: no such key", argv[1]);
		return -ENOENT;
	}
	print_field(sh, f);
	return 0;
}

static const char *why(int rc)
{
	switch (rc) {
	case -ENOENT:
		return "no such key";
	case -ERANGE:
		return "out of range";
	case -E2BIG:
		return "too long";
	case -EINVAL:
		return "invalid value";
	default:
		return "failed";
	}
}

/*
 * Errors name the key only: the value may be a secret. A secret is refused: typed in the shell
 * it would be echoed and kept in the shell history.
 */
static int cmd_set(const struct shell *sh, size_t argc, char **argv)
{
	const struct node_field *f = node_field_find(argv[1]);
	char msg[NODE_CONFIG_ERRMSG_MAX];
	int rc;

	ARG_UNUSED(argc);
	if (f != NULL && f->type == NODE_FT_SECRET) {
		shell_error(sh, "%s: a secret is not set here; use the configuration page", argv[1]);
		return -EPERM;
	}
	rc = node_config_set(argv[1], argv[2]);
	if (rc != 0) {
		shell_error(sh, "%s: %s (%d)", argv[1],
			    node_config_errmsg_buf(f, rc, msg, sizeof(msg)), rc);
		return rc;
	}
	shell_print(sh, "%s saved%s", argv[1],
		    (f->flags & NODE_FF_REBOOT) ? "; takes effect after a restart" : "");
	return 0;
}

static int cmd_clear(const struct shell *sh, size_t argc, char **argv)
{
	int rc = node_config_clear(argv[1]);

	ARG_UNUSED(argc);
	if (rc != 0) {
		shell_error(sh, "%s: %s (%d)", argv[1],
			    rc == -EINVAL ? "only a secret can be cleared" : why(rc), rc);
		return rc;
	}
	shell_print(sh, "%s cleared", argv[1]);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(node_config_cmds,
	SHELL_CMD_ARG(list, NULL, "List all Fields (secrets as <set>/<unset>)", cmd_list, 1, 0),
	SHELL_CMD_ARG(get, NULL, "<key>", cmd_get, 2, 0),
	SHELL_CMD_ARG(set, NULL, "<key> <value>", cmd_set, 3, 0),
	SHELL_CMD_ARG(clear, NULL, "<secret-key>", cmd_clear, 2, 0),
	SHELL_SUBCMD_SET_END);

SHELL_SUBCMD_SET_CREATE(node_cmds, (node));
SHELL_SUBCMD_ADD((node), config, &node_config_cmds, "Node configuration (Fields)", NULL, 0, 0);
SHELL_CMD_REGISTER(node, &node_cmds, "G2Labs Node core", NULL);
