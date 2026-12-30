/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Settings over SMP (ISSUE-0006): the access hook's decision, the user message of a failed set
 * and the hook's write (node_smp_settings_write: decide -> node_config_set() -> on_change),
 * without the MCUmgr kernel. Refusal reasons are zled's (src/smp_hooks.c), byte for byte; they
 * go to the log only, the client gets MGMT_ERR_EACCESSDENIED.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/settings/settings.h>
#include <zephyr/ztest.h>
#include <node/config.h>

#include "app_fields.h"
#include "node_internal.h"
#include "node_smp_settings.h"

#define ONLY_WRITES  "only writes"
#define NOT_WRITABLE "not writable over SMP"
#define TOO_LONG     "value too long"

static const char *decide_err;

static int decide(enum node_smp_op op, const char *name, const char *val, size_t len)
{
	decide_err = NULL;
	return node_smp_settings_decide(op, name, val, len, &decide_err);
}

static int wr(const char *name, const char *val)
{
	return decide(NODE_SMP_OP_WRITE, name, val, strlen(val));
}

#define ASSERT_DENIED(rc, why, what)                                                               \
	do {                                                                                       \
		zassert_equal((rc), NODE_SMP_DENY, "%s: not refused (%d)", what, (rc));            \
		zassert_not_null(decide_err, "%s: no reason", what);                               \
		zassert_str_equal(decide_err, why, "%s: reason \"%s\"", what, decide_err);         \
	} while (0)

static void *suite_setup(void)
{
	zassert_ok(settings_subsys_init());
	return NULL;
}

static void reset(void *fixture)
{
	ARG_UNUSED(fixture);
	test_config_reset();
	test_smp_hook_reset();
}

ZTEST_SUITE(node_smp_settings, NULL, suite_setup, reset, reset, NULL);

ZTEST(node_smp_settings, test_write_of_smp_writable_field_is_allowed)
{
	zassert_equal(wr("app/host", "mqtt.lan"), NODE_SMP_WRITE);
	zassert_equal(wr("app/port", "8883"), NODE_SMP_WRITE);
	zassert_equal(wr("app/max_bri", "50"), NODE_SMP_WRITE, "Application Field");
}

ZTEST(node_smp_settings, test_every_op_but_write_is_refused_with_only_writes)
{
	static const struct {
		enum node_smp_op op;
		const char *what;
	} ops[] = {
		{NODE_SMP_OP_READ, "read"},     {NODE_SMP_OP_DELETE, "delete"},
		{NODE_SMP_OP_COMMIT, "commit"}, {NODE_SMP_OP_LOAD, "load"},
		{NODE_SMP_OP_SAVE, "save"},
	};

	for (size_t i = 0; i < ARRAY_SIZE(ops); i++) {
		/* Even a writable Field: no value leaves the device, nothing is deleted. */
		ASSERT_DENIED(decide(ops[i].op, "app/host", NULL, 0), ONLY_WRITES, ops[i].what);
		ASSERT_DENIED(decide(ops[i].op, "app/pass", NULL, 0), ONLY_WRITES, ops[i].what);
	}
	/* MCUmgr sets no name for a commit or a load. */
	ASSERT_DENIED(decide(NODE_SMP_OP_COMMIT, NULL, NULL, 0), ONLY_WRITES, "commit, no name");
	ASSERT_DENIED(decide(NODE_SMP_OP_LOAD, NULL, NULL, 0), ONLY_WRITES, "load, no name");
}

ZTEST(node_smp_settings, test_write_outside_app_is_not_writable)
{
	static const char *const names[] = {
		"node/x", "wifi/ssid", "apphost", "app", "app/", "APP/host", "/app/host", "mcuboot/x",
	};

	for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
		ASSERT_DENIED(wr(names[i], "x"), NOT_WRITABLE, names[i]);
	}
	ASSERT_DENIED(decide(NODE_SMP_OP_WRITE, NULL, "x", 1), NOT_WRITABLE, "no name");
}

ZTEST(node_smp_settings, test_write_of_unknown_key_is_not_writable)
{
	ASSERT_DENIED(wr("app/nosuch", "1"), NOT_WRITABLE, "app/nosuch");
	ASSERT_DENIED(wr("app/hostx", "1"), NOT_WRITABLE, "app/hostx");
	ASSERT_DENIED(wr("app/aaaaaaaaaaaaaaaaaaaaaaaa", "1"), NOT_WRITABLE, "key too long");
}

ZTEST(node_smp_settings, test_write_of_field_without_smp_writable_is_refused)
{
	/* Registered Fields, none flagged NODE_FF_SMP_WRITABLE. */
	static const char *const names[] = {
		"app/fx_reverse", "app/led_boot", "app/lpr", "app/led_pin", "app/hooked", "app/i32",
	};

	for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
		ASSERT_DENIED(wr(names[i], "1"), NOT_WRITABLE, names[i]);
	}
}

ZTEST(node_smp_settings, test_secret_is_refused_even_when_flagged_writable)
{
	const struct node_field *f = node_field_find("smpsecret");

	zassert_not_null(f);
	zassert_equal(f->type, NODE_FT_SECRET);
	zassert_true(f->flags & NODE_FF_SMP_WRITABLE, "fixture: hand-flagged writable");
	ASSERT_DENIED(wr("app/smpsecret", "hunter22"), NOT_WRITABLE, "app/smpsecret");
	ASSERT_DENIED(wr("app/pass", "hunter22"), NOT_WRITABLE, "app/pass");
	ASSERT_DENIED(wr("app/hsecret", "hunter22"), NOT_WRITABLE, "app/hsecret");
}

ZTEST(node_smp_settings, test_value_of_127_bytes_is_allowed_128_too_long)
{
	char v[NODE_FIELD_STR_MAX + 1];

	memset(v, 'a', sizeof(v));
	zassert_equal(decide(NODE_SMP_OP_WRITE, "app/fw_url", v, 127), NODE_SMP_WRITE);
	ASSERT_DENIED(decide(NODE_SMP_OP_WRITE, "app/fw_url", v, 128), TOO_LONG, "128 bytes");
	ASSERT_DENIED(decide(NODE_SMP_OP_WRITE, "app/fw_url", v, 129), TOO_LONG, "129 bytes");
}

ZTEST(node_smp_settings, test_empty_value_is_allowed)
{
	zassert_equal(decide(NODE_SMP_OP_WRITE, "app/user", "", 0), NODE_SMP_WRITE);
}

ZTEST(node_smp_settings, test_value_with_embedded_nul_is_refused)
{
	static const char v[] = {'a', 'b', '\0', 'c', 'd'};
	int rc = decide(NODE_SMP_OP_WRITE, "app/host", v, sizeof(v));

	zassert_equal(rc, NODE_SMP_DENY, "embedded NUL accepted (%d)", rc);
	zassert_not_null(decide_err);
	zassert_true(decide_err[0] != '\0', "no reason");
	/* A trailing NUL is a NUL in the value as well. */
	rc = decide(NODE_SMP_OP_WRITE, "app/host", "ab", 3);
	zassert_equal(rc, NODE_SMP_DENY, "trailing NUL accepted (%d)", rc);
}

/* The core Fields writable over SMP are exactly zled's core keys (smp_hooks.c writable[]). */
ZTEST(node_smp_settings, test_core_writable_set_is_exactly_zleds)
{
	static const struct {
		const char *key;
		bool writable;
	} core[] = {
		{"host", true},       {"port", true},   {"user", true}, {"pass", false},
		{"prefix", true},     {"discovery", true}, {"fw_url", true}, {"ntp", true},
		{"tz", true},
	};
	char name[24];

	for (size_t i = 0; i < ARRAY_SIZE(core); i++) {
		const struct node_field *f = node_field_find(core[i].key);

		zassert_not_null(f, "%s", core[i].key);
		zassert_equal(!!(f->flags & NODE_FF_SMP_WRITABLE), core[i].writable, "flag of %s",
			      core[i].key);
		snprintf(name, sizeof(name), "app/%s", core[i].key);
		if (core[i].writable) {
			zassert_equal(wr(name, "1"), NODE_SMP_WRITE, "%s", name);
		} else {
			ASSERT_DENIED(wr(name, "1"), NOT_WRITABLE, name);
		}
	}
}

/* The allowlist is the Field descriptors: every registered Field, core and Application. */
ZTEST(node_smp_settings, test_allowlist_follows_every_field_descriptor)
{
	char name[24];
	size_t allowed = 0;

	STRUCT_SECTION_FOREACH(node_field_group, g) {
		for (size_t i = 0; i < g->count; i++) {
			const struct node_field *f = &g->fields[i];
			bool want = (f->flags & NODE_FF_SMP_WRITABLE) && f->type != NODE_FT_SECRET;

			snprintf(name, sizeof(name), "%s/%s", node_field_tree(f), f->key);
			if (want) {
				zassert_equal(wr(name, "1"), NODE_SMP_WRITE, "%s", name);
				allowed++;
			} else {
				ASSERT_DENIED(wr(name, "1"), NOT_WRITABLE, name);
			}
		}
	}
	/* 8 core + 5 roaming (node/) + max_bri, t_offset, smp_hook */
	zassert_equal(allowed, 16);
}

/* A Field is writable only under its own tree: "node/" for NODE_FF_NODE_KEY (SPEC-0003). */
ZTEST(node_smp_settings, test_node_key_field_is_writable_only_under_node)
{
	zassert_equal(wr("node/roam_rssi", "-75"), NODE_SMP_WRITE);
	ASSERT_DENIED(wr("app/roam_rssi", "-75"), NOT_WRITABLE, "app/roam_rssi");
	ASSERT_DENIED(wr("node/host", "x"), NOT_WRITABLE, "node/host");
	ASSERT_DENIED(wr("nodex/roam_rssi", "1"), NOT_WRITABLE, "nodex/roam_rssi");
	ASSERT_DENIED(wr("roam_rssi", "1"), NOT_WRITABLE, "roam_rssi");
}

ZTEST(node_smp_settings, test_node_key_write_sets_the_field)
{
	const char *why = "x";

	zassert_ok(node_smp_settings_write("node/roam_scan", "120", 3, &why));
	zassert_is_null(why);
	zassert_equal(node_roam_cfg.roam_scan, 120);
	node_roam_cfg = test_boot_roam;
	(void)settings_delete("node/roam_scan");
}

/* --- node_config_errmsg(): the message of a failed node_config_set() --- */

static const char *set_msg(const char *key, const char *text, int want_rc)
{
	const struct node_field *f = node_field_find(key);
	int rc = node_config_set(key, text);

	zassert_not_null(f, "%s", key);
	zassert_equal(rc, want_rc, "%s=%s: rc %d", key, text, rc);
	return node_config_errmsg(f, rc);
}

ZTEST(node_smp_settings, test_errmsg_uint_out_of_range_names_the_range)
{
	zassert_str_equal(set_msg("port", "0", -ERANGE), "not 1-65535");
	zassert_str_equal(set_msg("port", "65536", -ERANGE), "not 1-65535");
	zassert_str_equal(set_msg("max_bri", "101", -ERANGE), "not 1-100");
	zassert_str_equal(set_msg("smp_hook", "1001", -ERANGE), "not 0-1000");
}

ZTEST(node_smp_settings, test_errmsg_bad_number_names_the_range)
{
	zassert_str_equal(set_msg("port", "12abc", -EINVAL), "not 1-65535");
	zassert_str_equal(set_msg("port", "-1", -EINVAL), "not 1-65535");
}

/* Signed ranges in the Configuration page's words ("-2000000 to 2000000", tenths "-10.0"). */
ZTEST(node_smp_settings, test_errmsg_int_and_tenths_name_the_range)
{
	zassert_str_equal(set_msg("i32", "2000001", -ERANGE), "not -2000000 to 2000000");
	zassert_str_equal(set_msg("t_offset", "101", -ERANGE), "not -10.0 to 10.0");
}

ZTEST(node_smp_settings, test_errmsg_invalid_tz_is_zleds_message)
{
	zassert_str_equal(set_msg("tz", "CET-1x", -EINVAL), "not a POSIX TZ string");
}

ZTEST(node_smp_settings, test_errmsg_empty_required_string_is_required)
{
	zassert_str_equal(set_msg("host", "", -EINVAL), "required");
	zassert_str_equal(set_msg("prefix", "", -EINVAL), "required");
}

ZTEST(node_smp_settings, test_errmsg_string_too_long_is_value_too_long)
{
	char v[100];

	memset(v, 'h', sizeof(v) - 1);
	v[sizeof(v) - 1] = '\0';
	zassert_str_equal(set_msg("host", v, -E2BIG), TOO_LONG); /* host holds 63 */
}

ZTEST(node_smp_settings, test_errmsg_bool_and_enum_name_the_choices)
{
	zassert_str_equal(set_msg("fx_reverse", "2", -EINVAL), "not 0 or 1");
	zassert_str_equal(set_msg("led_boot", "maybe", -EINVAL), "not off, on or last");
}

/* A failed save (flash) is zled's "storing failed". */
ZTEST(node_smp_settings, test_errmsg_storage_failure_is_storing_failed)
{
	zassert_str_equal(node_config_errmsg(node_field_find("port"), -EIO), "storing failed");
}

/* --- The hook's path without MCUmgr: decide, then node_config_set() of the key --- */

/* The hook's write on a NUL-terminated value (length without the NUL). */
static int smp_write(const char *name, const char *val, const char **why)
{
	*why = NULL;
	return node_smp_settings_write(name, val, strlen(val), why);
}

ZTEST(node_smp_settings, test_smp_write_applies_at_once_and_fires_on_change)
{
	const char *why = NULL;

	zassert_equal(test_app.smp_hook, TEST_SMP_HOOK_DEF);
	zassert_ok(smp_write("app/smp_hook", "42", &why), "%s", why ? why : "-");
	zassert_equal(test_app.smp_hook, 42, "not applied in RAM");
	zassert_equal(test_smp_hook.calls, 1, "on_change calls");
	zassert_equal(test_smp_hook.seen, 42, "on_change before the value was applied");
}

ZTEST(node_smp_settings, test_smp_write_of_core_tz_applies_at_once)
{
	const char *why = NULL;

	zassert_ok(smp_write("app/tz", "UTC0", &why), "%s", why ? why : "-");
	zassert_str_equal(node_cfg.tz, "UTC0");
}

ZTEST(node_smp_settings, test_smp_write_invalid_value_reports_field_message_and_keeps_old)
{
	const char *why = NULL;

	zassert_equal(smp_write("app/port", "70000", &why), -ERANGE);
	zassert_not_null(why);
	zassert_str_equal(why, "not 1-65535");
	zassert_equal(node_cfg.port, test_boot_cfg.port);
	zassert_equal(test_smp_hook.calls, 0);
}

ZTEST(node_smp_settings, test_smp_write_of_secret_changes_nothing)
{
	const char *why = NULL;

	zassert_equal(smp_write("app/smpsecret", "hunter22", &why), -EACCES);
	zassert_not_null(why);
	zassert_str_equal(why, NOT_WRITABLE);
	zassert_equal(test_app.smpsecret[0], '\0');
}

/* MCUmgr's value is not NUL-terminated: only len bytes count. */
ZTEST(node_smp_settings, test_smp_write_uses_only_len_bytes_of_the_value)
{
	static const char buf[] = {'4', '2', 'X', 'Y', 'Z'};
	const char *why = NULL;

	zassert_ok(node_smp_settings_write("app/smp_hook", buf, 2, &why), "%s",
		   why ? why : "-");
	zassert_equal(test_app.smp_hook, 42);
	zassert_ok(node_smp_settings_write("app/host", "mqtt.lanXYZ", 8, &why), "%s",
		   why ? why : "-");
	zassert_str_equal(node_cfg.host, "mqtt.lan");
}

/* Refused by decide or by the Field's rules: old value kept, no on_change. */
ZTEST(node_smp_settings, test_refused_write_keeps_old_value_and_fires_no_on_change)
{
	const char *why = NULL;
	int rc;

	test_on_change_reset();
	rc = smp_write("app/hooked", "42", &why); /* not SMP_WRITABLE */
	zassert_true(rc < 0, "hooked written (%d)", rc);
	zassert_not_null(why);
	zassert_str_equal(why, NOT_WRITABLE);
	zassert_equal(test_app.hooked, TEST_HOOKED_DEF);
	zassert_equal(test_on_change.calls, 0);

	rc = smp_write("app/smp_hook", "1001", &why); /* out of range */
	zassert_equal(rc, -ERANGE);
	zassert_not_null(why);
	zassert_str_equal(why, "not 0-1000");
	zassert_equal(test_app.smp_hook, TEST_SMP_HOOK_DEF);
	zassert_equal(test_smp_hook.calls, 0);

	rc = smp_write("app/smp_hook", "12", &why);
	zassert_ok(rc);
	rc = node_smp_settings_write("app/smp_hook", "ab\0", 3, &why); /* embedded NUL */
	zassert_true(rc < 0, "NUL value written (%d)", rc);
	zassert_equal(test_app.smp_hook, 12);
	zassert_equal(test_smp_hook.calls, 1, "only the good write fires on_change");
}

/* ISSUE-0012 end to end: an empty SMP value is node_config_set(key, "") and survives a restart. */
ZTEST(node_smp_settings, test_smp_empty_value_survives_a_restart)
{
	const char *why = NULL;

	zassert_ok(node_config_set("ntp", "ntp.lan"));
	zassert_ok(node_smp_settings_write("app/ntp", NULL, 0, &why), "%s", why ? why : "-");
	zassert_is_null(why);
	zassert_str_equal(node_cfg.ntp, "");

	node_cfg = test_boot_cfg;
	zassert_ok(settings_load());
	zassert_str_equal(node_cfg.ntp, "");
}

/* An empty SMP value for a REQUIRED string is refused and changes nothing. */
ZTEST(node_smp_settings, test_smp_empty_value_for_required_string_is_refused)
{
	const char *why = NULL;

	zassert_equal(node_smp_settings_write("app/host", NULL, 0, &why), -EINVAL);
	zassert_str_equal(node_cfg.host, "homeassistant.local");
}
