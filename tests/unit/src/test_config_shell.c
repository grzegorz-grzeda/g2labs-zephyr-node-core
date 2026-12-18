/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* `node config ...` shell commands through the dummy shell backend. Secrets never printed. */

#include <string.h>
#include <zephyr/settings/settings.h>
#include <zephyr/shell/shell.h>
#include <zephyr/shell/shell_dummy.h>
#include <zephyr/ztest.h>
#include <node/config.h>

#include "app_fields.h"

#define SECRET "s3cr3t-Pass"

static const struct shell *sh;

static const char *run(const char *cmd, int *rc)
{
	size_t len;

	shell_backend_dummy_clear_output(sh);
	*rc = shell_execute_cmd(sh, cmd);
	return shell_backend_dummy_get_output(sh, &len);
}

/* Shell output for a failure message: prompt and VT100 bytes would garble the console log. */
static const char *show(const char *out)
{
	static char buf[256];
	size_t i;

	for (i = 0; out[i] != '\0' && i < sizeof(buf) - 1; i++) {
		buf[i] = (out[i] >= ' ' && out[i] <= '~') ? out[i] : '.';
	}
	buf[i] = '\0';
	return buf;
}

static void *suite_setup(void)
{
	sh = shell_backend_dummy_get_ptr();
	zassert_not_null(sh);
	/* The dummy backend comes up from a work item: wait until it takes commands. */
	WAIT_FOR(shell_ready(sh), 1000000, k_msleep(1));
	zassert_ok(settings_subsys_init());
	return NULL;
}

/* Every test starts and ends with nothing under app/ and the boot values (any suite order). */
static void reset(void *fixture)
{
	ARG_UNUSED(fixture);
	test_config_reset();
}

ZTEST_SUITE(node_config_shell, NULL, suite_setup, reset, reset, NULL);

ZTEST(node_config_shell, test_get_prints_the_value)
{
	int rc;
	const char *out = run("node config get port", &rc);

	zassert_ok(rc);
	zassert_not_null(strstr(out, "1883"), "output: %s", show(out));
}

ZTEST(node_config_shell, test_set_stores_the_value)
{
	int rc;

	run("node config set port 8883", &rc);
	zassert_ok(rc);
	zassert_equal(node_cfg.port, 8883);
}

ZTEST(node_config_shell, test_set_out_of_range_fails_and_keeps_value)
{
	int rc;

	run("node config set port 0", &rc);
	zassert_not_equal(rc, 0);
	zassert_equal(node_cfg.port, 1883);
	run("node config set nosuch 1", &rc);
	zassert_not_equal(rc, 0);
}

ZTEST(node_config_shell, test_get_of_a_secret_says_set_not_the_value)
{
	int rc;
	const char *out;

	out = run("node config get pass", &rc);
	zassert_not_null(strstr(out, "<unset>"), "output: %s", show(out));

	zassert_ok(node_config_set("pass", SECRET));
	out = run("node config get pass", &rc);
	zassert_not_null(strstr(out, "<set>"), "output: %s", show(out));
	zassert_is_null(strstr(out, SECRET), "secret printed by get");
}

ZTEST(node_config_shell, test_list_shows_fields_and_hides_secrets)
{
	int rc;
	const char *out;

	zassert_ok(node_config_set("pass", SECRET));
	out = run("node config list", &rc);
	zassert_ok(rc);
	zassert_not_null(strstr(out, "host = homeassistant.local"), "output: %s", show(out));
	zassert_not_null(strstr(out, "port = 1883"), "output: %s", show(out));
	zassert_not_null(strstr(out, "led_boot = last"), "output: %s", show(out));
	zassert_not_null(strstr(out, "pass = <set>"), "output: %s", show(out));
	zassert_is_null(strstr(out, SECRET), "secret printed by list");
}

ZTEST(node_config_shell, test_clear_forgets_the_secret)
{
	int rc;

	zassert_ok(node_config_set("pass", SECRET));
	run("node config clear pass", &rc);
	zassert_ok(rc);
	zassert_false(node_config_is_set("pass"));
}

static int found_cb(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
		    void *param)
{
	ARG_UNUSED(key);
	ARG_UNUSED(len);
	ARG_UNUSED(read_cb);
	ARG_UNUSED(cb_arg);
	*(bool *)param = true;
	return 0;
}

/* A secret is never set from the shell: its history and the log would keep it. */
ZTEST(node_config_shell, test_set_of_a_secret_is_refused_and_not_echoed)
{
	int rc;
	bool found = false;
	const char *out = run("node config set pass hunter2pass", &rc);

	zassert_not_equal(rc, 0);
	zassert_is_null(strstr(out, "hunter2pass"), "secret echoed: %s", show(out));
	zassert_str_equal(node_cfg.pass, "");
	zassert_ok(settings_load_subtree_direct("app/pass", found_cb, &found));
	zassert_false(found, "secret stored under app/pass");
}
