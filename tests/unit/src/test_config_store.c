/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Settings I/O on a real backend: NVS on native_sim's simulated flash (storage_partition).
 * The bytes written by settings_save_one() below are exactly what zled's app_config_save()
 * writes today ("app/<key>", the characters, no NUL; ADR-0003).
 */

#include <errno.h>
#include <string.h>
#include <zephyr/settings/settings.h>
#include <zephyr/ztest.h>
#include <node/config.h>
#include <node/wifi_roam.h>

#include "app_fields.h"

static void save_raw(const char *name, const char *text)
{
	zassert_ok(settings_save_one(name, text, strlen(text)), "%s", name);
}

struct raw {
	bool found;
	size_t len;
	char data[160];
};

static int raw_cb(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
		  void *param)
{
	struct raw *r = param;

	ARG_UNUSED(key);
	r->found = true;
	r->len = len;
	if (len <= sizeof(r->data)) {
		zassert_equal(read_cb(cb_arg, r->data, len), (ssize_t)len);
	}
	return 0;
}

/* What is stored under `name`, byte for byte. */
static struct raw stored(const char *name)
{
	struct raw r = {0};

	zassert_ok(settings_load_subtree_direct(name, raw_cb, &r));
	return r;
}

#define ASSERT_STORED(name, text)                                                                  \
	do {                                                                                       \
		struct raw _r = stored(name);                                                      \
		zassert_true(_r.found, "%s not stored", name);                                     \
		zassert_equal(_r.len, strlen(text), "%s: %zu bytes", name, _r.len);                \
		zassert_mem_equal(_r.data, text, strlen(text), "%s", name);                        \
	} while (0)

static void *suite_setup(void)
{
	zassert_ok(settings_subsys_init());
	return NULL;
}

/* Every test starts and ends with nothing under app/ and the boot values (any suite order). */
static void reset(void *fixture)
{
	ARG_UNUSED(fixture);
	test_config_reset();
}

ZTEST_SUITE(node_config, NULL, suite_setup, reset, reset, NULL);

ZTEST(node_config, test_core_defaults_come_from_kconfig)
{
	zassert_str_equal(test_boot_cfg.host, "homeassistant.local");
	zassert_equal(test_boot_cfg.port, 1883);
	zassert_str_equal(test_boot_cfg.user, "");
	zassert_str_equal(test_boot_cfg.pass, "");
	zassert_str_equal(test_boot_cfg.prefix,
			  IS_ENABLED(CONFIG_TEST_EXPECT_ZLED_PREFIXES) ? "zled" : "node");
	zassert_str_equal(test_boot_cfg.discovery, "homeassistant");
	zassert_str_equal(test_boot_cfg.fw_url, "");
	zassert_str_equal(test_boot_cfg.ntp, "pool.ntp.org");
	zassert_str_equal(test_boot_cfg.tz, "CET-1CEST,M3.5.0,M10.5.0/3");
}

/* Golden: settings as a zled Node in the field has them; load must give the same config. */
ZTEST(node_config, test_load_reads_settings_written_by_zled)
{
	save_raw("app/host", "192.168.10.5");
	save_raw("app/port", "8883");
	save_raw("app/user", "zled");
	save_raw("app/pass", "mqtt-Pa55");
	save_raw("app/prefix", "zled");
	save_raw("app/discovery", "ha");
	save_raw("app/fw_url", "http://homeassistant.local:8123/local/zled/zephyr-ha-led.signed.bin");
	save_raw("app/ntp", "ntp.lan");
	save_raw("app/tz", "EET-2EEST,M3.5.0/3,M10.5.0/4");
	save_raw("app/max_bri", "40");
	save_raw("app/t_offset", "-15");
	save_raw("app/fx_reverse", "1");
	save_raw("app/led_boot", "on");
	save_raw("app/relay1_auto", "600");
	save_raw("app/lpr", "250000");
	save_raw("app/led_pin", "22");

	zassert_ok(settings_load());

	zassert_str_equal(node_cfg.host, "192.168.10.5");
	zassert_equal(node_cfg.port, 8883);
	zassert_str_equal(node_cfg.user, "zled");
	zassert_str_equal(node_cfg.pass, "mqtt-Pa55");
	zassert_str_equal(node_cfg.prefix, "zled");
	zassert_str_equal(node_cfg.discovery, "ha");
	zassert_str_equal(node_cfg.fw_url,
			  "http://homeassistant.local:8123/local/zled/zephyr-ha-led.signed.bin");
	zassert_str_equal(node_cfg.ntp, "ntp.lan");
	zassert_str_equal(node_cfg.tz, "EET-2EEST,M3.5.0/3,M10.5.0/4");
	zassert_equal(test_app.max_bri, 40);
	zassert_equal(test_app.t_offset, -15);
	zassert_true(test_app.fx_reverse);
	zassert_equal(test_app.led_boot, 1);
	zassert_equal(test_app.relay1_auto, 600);
	zassert_equal(test_app.lpr, 250000);
	zassert_equal(test_app.led_pin, 22);
}

ZTEST(node_config, test_load_clamps_out_of_range_values)
{
	save_raw("app/port", "70000");    /* zled's SMP path could store this */
	save_raw("app/max_bri", "250");
	save_raw("app/t_offset", "-150");
	save_raw("app/relay1_auto", "90000");

	zassert_ok(settings_load());

	zassert_equal(node_cfg.port, 65535);
	zassert_equal(test_app.max_bri, 100);
	zassert_equal(test_app.t_offset, -100);
	zassert_equal(test_app.relay1_auto, 86400);
}

/* ISSUE-0009 gap: zled's max_bri stored as "300" (uint8 storage, max 100) loads as 100. */
ZTEST(node_config, test_load_clamps_value_beyond_storage_type)
{
	save_raw("app/max_bri", "300");
	save_raw("app/t_offset", "-40000");
	save_raw("app/port", "4294967296");
	test_app.max_bri = 42; /* the default is 100 = max: make a refused load visible */

	zassert_ok(settings_load());

	zassert_equal(test_app.max_bri, 100, "not 44 (wrapped) and not kept");
	zassert_equal(test_app.t_offset, -100);
	zassert_equal(node_cfg.port, 65535);
}

ZTEST(node_config, test_load_keeps_default_for_invalid_values)
{
	save_raw("app/lpr", "0");          /* NODE_FF_LOAD_IGNORE: out of range ignored */
	save_raw("app/led_pin", "5");      /* check() fails */
	save_raw("app/led_boot", "maybe"); /* unknown choice */
	save_raw("app/port", "12abc");     /* bad syntax */
	save_raw("app/tz", "CET-25");      /* not a POSIX TZ */

	zassert_ok(settings_load());

	zassert_equal(test_app.lpr, TEST_LPR_DEF);
	zassert_equal(test_app.led_pin, TEST_LED_PIN_DEF);
	zassert_equal(test_app.led_boot, TEST_LED_BOOT_DEF);
	zassert_equal(node_cfg.port, 1883);
	zassert_str_equal(node_cfg.tz, "CET-1CEST,M3.5.0,M10.5.0/3");
}

/* A value with no room for the NUL must be refused, not written past the buffer (ASan). */
ZTEST(node_config, test_load_refuses_string_as_long_as_its_buffer)
{
	static char exact[64]; /* sizeof(node_cfg.host), no NUL anywhere */

	memset(exact, 'a', sizeof(exact));
	zassert_equal(settings_runtime_set("app/host", exact, sizeof(exact)), -E2BIG);
	zassert_str_equal(node_cfg.host, "homeassistant.local");
	zassert_ok(settings_runtime_set("app/host", exact, sizeof(exact) - 1));
	zassert_equal(strlen(node_cfg.host), 63);
}

/* fw_url is char[128]: 127 bytes fit with the NUL; 128 and more are refused whole (ASan). */
ZTEST(node_config, test_load_string_boundary_at_buffer_size)
{
	static char val[200];

	memset(val, 'u', sizeof(val));
	zassert_equal(settings_runtime_set("app/fw_url", val, 128), -E2BIG);
	zassert_str_equal(node_cfg.fw_url, "", "default not kept");
	zassert_equal(settings_runtime_set("app/fw_url", val, 200), -E2BIG);
	zassert_str_equal(node_cfg.fw_url, "", "default not kept");
	zassert_ok(settings_runtime_set("app/fw_url", val, 127));
	zassert_equal(strlen(node_cfg.fw_url), 127);
	zassert_mem_equal(node_cfg.fw_url, val, 127);
}

/* A NUL inside the stored bytes is not ASCII text: refused, never silently cut short. */
ZTEST(node_config, test_load_refuses_value_with_embedded_nul)
{
	static const char host[] = {'a', 'b', 'c', '\0', 'd', 'e', 'f'};
	static const char port[] = {'8', '8', '\0', '3'};

	zassert_equal(settings_runtime_set("app/host", host, sizeof(host)), -EINVAL);
	zassert_str_equal(node_cfg.host, "homeassistant.local");
	zassert_equal(settings_runtime_set("app/port", port, sizeof(port)), -EINVAL);
	zassert_equal(node_cfg.port, 1883);
}

/* NODE_FF_LOAD_IGNORE: an out-of-range value on flash is skipped, not a load error. */
ZTEST(node_config, test_load_ignore_out_of_range_is_not_a_handler_error)
{
	zassert_ok(settings_runtime_set("app/lpr", "0", 1));
	zassert_equal(test_app.lpr, TEST_LPR_DEF);
	zassert_ok(settings_runtime_set("app/lpr", "10000001", 8));
	zassert_equal(test_app.lpr, TEST_LPR_DEF);
	zassert_ok(settings_runtime_set("app/lpr", "250000", 6));
	zassert_equal(test_app.lpr, 250000);
}

/* A negative in an unsigned Field is bad syntax on load too: default kept, not the minimum. */
ZTEST(node_config, test_load_keeps_default_for_negative_unsigned)
{
	zassert_equal(settings_runtime_set("app/port", "-5", 2), -EINVAL);
	zassert_equal(node_cfg.port, 1883);
	zassert_equal(settings_runtime_set("app/max_bri", "-0", 2), -EINVAL);
	zassert_equal(test_app.max_bri, TEST_MAX_BRI_DEF);
}

ZTEST(node_config, test_int32_field_round_trips_through_flash)
{
	zassert_ok(node_config_set("i32", "-1999999"));
	ASSERT_STORED("app/i32", "-1999999");
	test_app_defaults();
	zassert_ok(settings_load());
	zassert_equal(test_app.i32, -1999999);
}

/* Values on flash carry no NUL: the handler reads exactly `len` bytes. */
ZTEST(node_config, test_load_reads_exactly_len_bytes)
{
	static const char port[] = {'8', '8', '8', '3', '9'};

	zassert_ok(settings_runtime_set("app/port", port, 4));
	zassert_equal(node_cfg.port, 8883);
	zassert_ok(settings_runtime_set("app/user", "abcdef", 3));
	zassert_str_equal(node_cfg.user, "abc");
}

ZTEST(node_config, test_unknown_app_key_is_rejected_harmlessly)
{
	zassert_equal(settings_runtime_set("app/nosuch", "1", 1), -ENOENT);
	save_raw("app/nosuch", "1");
	zassert_ok(settings_load());
	zassert_mem_equal(&node_cfg, &test_boot_cfg, sizeof(node_cfg));
}

ZTEST(node_config, test_node_subtree_has_a_handler_that_rejects_unknown_keys)
{
	/* -EINVAL would mean no handler for "node/" at all. */
	zassert_equal(settings_runtime_set("node/nosuch", "1", 1), -ENOENT);
	save_raw("node/nosuch", "1");
	zassert_ok(settings_load());
	zassert_mem_equal(&node_cfg, &test_boot_cfg, sizeof(node_cfg));
}

ZTEST(node_config, test_set_saves_canonical_text_without_nul_and_load_restores_it)
{
	zassert_ok(node_config_set("port", "8883"));
	zassert_ok(node_config_set("host", "mqtt.lan"));
	zassert_ok(node_config_set("t_offset", "-15"));
	zassert_ok(node_config_set("fx_reverse", "1"));
	zassert_ok(node_config_set("led_boot", "off"));
	zassert_ok(node_config_set("tz", "UTC0"));

	ASSERT_STORED("app/port", "8883");
	ASSERT_STORED("app/host", "mqtt.lan");
	ASSERT_STORED("app/t_offset", "-15");
	ASSERT_STORED("app/fx_reverse", "1");
	ASSERT_STORED("app/led_boot", "off");
	ASSERT_STORED("app/tz", "UTC0");

	/* Power cycle: storage back to defaults, then load from flash. */
	node_cfg = test_boot_cfg;
	test_app_defaults();
	zassert_ok(settings_load());

	zassert_equal(node_cfg.port, 8883);
	zassert_str_equal(node_cfg.host, "mqtt.lan");
	zassert_equal(test_app.t_offset, -15);
	zassert_true(test_app.fx_reverse);
	zassert_equal(test_app.led_boot, 0);
	zassert_str_equal(node_cfg.tz, "UTC0");
}

ZTEST(node_config, test_set_rejects_invalid_value_and_stores_nothing)
{
	zassert_equal(node_config_set("port", "0"), -ERANGE);
	zassert_equal(node_config_set("port", "65536"), -ERANGE);
	zassert_equal(node_config_set("port", "12abc"), -EINVAL);
	zassert_equal(node_config_set("port", "-5"), -EINVAL);
	zassert_equal(node_config_set("host", ""), -EINVAL);
	zassert_equal(node_config_set("tz", "CET-1x"), -EINVAL);
	zassert_equal(node_config_set("led_pin", "5"), -EINVAL);

	zassert_equal(node_cfg.port, 1883);
	zassert_str_equal(node_cfg.host, "homeassistant.local");
	zassert_equal(test_app.led_pin, TEST_LED_PIN_DEF);
	zassert_false(stored("app/port").found);
	zassert_false(stored("app/host").found);
	zassert_false(stored("app/tz").found);
	zassert_false(stored("app/led_pin").found);
}

ZTEST(node_config, test_set_unknown_key_is_enoent)
{
	zassert_equal(node_config_set("nosuch", "1"), -ENOENT);
	zassert_false(stored("app/nosuch").found);
}

ZTEST(node_config, test_get_returns_canonical_text)
{
	char buf[16];

	zassert_equal(node_config_get("port", buf, sizeof(buf)), 4);
	zassert_str_equal(buf, "1883");
	zassert_ok(node_config_set("t_offset", "-15"));
	zassert_equal(node_config_get("t_offset", buf, sizeof(buf)), 3);
	zassert_str_equal(buf, "-15");
	zassert_equal(node_config_get("led_boot", buf, sizeof(buf)), 4);
	zassert_str_equal(buf, "last");
	zassert_equal(node_config_get("port", buf, 4), -ENOSPC);
	zassert_equal(node_config_get("nosuch", buf, sizeof(buf)), -ENOENT);
}

ZTEST(node_config, test_get_never_returns_a_secret)
{
	char buf[80];

	zassert_ok(node_config_set("pass", "s3cr3t-Pass"));
	ASSERT_STORED("app/pass", "s3cr3t-Pass");
	zassert_str_equal(node_cfg.pass, "s3cr3t-Pass");

	memset(buf, 0, sizeof(buf));
	zassert_equal(node_config_get("pass", buf, sizeof(buf)), -EPERM);
	zassert_is_null(strstr(buf, "s3cr3t"), "secret leaked through get");
}

ZTEST(node_config, test_secret_reports_set_or_unset)
{
	zassert_false(node_config_is_set("pass"));
	zassert_ok(node_config_set("pass", "s3cr3t-Pass"));
	zassert_true(node_config_is_set("pass"));
}

ZTEST(node_config, test_clear_removes_secret_from_flash_and_memory)
{
	zassert_ok(node_config_set("pass", "s3cr3t-Pass"));
	zassert_ok(node_config_clear("pass"));
	zassert_false(stored("app/pass").found);
	zassert_str_equal(node_cfg.pass, "");
	zassert_false(node_config_is_set("pass"));

	node_cfg = test_boot_cfg;
	zassert_ok(settings_load());
	zassert_str_equal(node_cfg.pass, "");
}

ZTEST(node_config, test_clear_refuses_non_secret_field)
{
	zassert_ok(node_config_set("host", "mqtt.lan"));
	zassert_not_equal(node_config_clear("host"), 0);
	zassert_str_equal(node_cfg.host, "mqtt.lan");
	ASSERT_STORED("app/host", "mqtt.lan");
}

/* on_change: after a successful save (value in RAM and flash), never on load or failure. */
ZTEST(node_config, test_on_change_runs_once_after_a_successful_set)
{
	test_on_change_reset();
	zassert_ok(node_config_set("hooked", "42"));
	zassert_equal(test_on_change.calls, 1);
	zassert_str_equal(test_on_change.last_key, "hooked");
	zassert_true(test_on_change.applied, "hook ran before the value was saved");
}

ZTEST(node_config, test_on_change_not_called_when_set_fails)
{
	test_on_change_reset();
	zassert_equal(node_config_set("hooked", "1001"), -ERANGE);
	zassert_equal(node_config_set("hooked", "x"), -EINVAL);
	zassert_equal(test_on_change.calls, 0);
	zassert_equal(test_app.hooked, TEST_HOOKED_DEF);
}

ZTEST(node_config, test_on_change_not_called_on_load)
{
	save_raw("app/hooked", "42");
	save_raw("app/hsecret", "s3cr3t");
	test_on_change_reset();
	zassert_ok(settings_load());
	zassert_equal(test_app.hooked, 42);
	zassert_equal(test_on_change.calls, 0);
}

ZTEST(node_config, test_on_change_runs_once_after_clearing_a_secret)
{
	zassert_ok(node_config_set("hsecret", "s3cr3t"));
	test_on_change_reset();
	zassert_ok(node_config_clear("hsecret"));
	zassert_equal(test_on_change.calls, 1);
	zassert_str_equal(test_on_change.last_key, "hsecret");
	zassert_true(test_on_change.applied, "hook ran before the secret was cleared");
}

ZTEST(node_config, test_set_of_a_field_without_hook_calls_no_hook)
{
	test_on_change_reset();
	zassert_ok(node_config_set("max_bri", "50"));
	zassert_equal(test_on_change.calls, 0);
}

/*
 * ISSUE-0012: an empty optional string is stored as one NUL byte, because NVS deletes a key
 * saved with 0 bytes and the Kconfig default would come back after a restart.
 */
ZTEST(node_config, test_empty_optional_string_survives_a_restart)
{
	zassert_ok(node_config_set("ntp", ""));
	zassert_str_equal(node_cfg.ntp, "");

	struct raw r = stored("app/ntp");

	zassert_true(r.found, "app/ntp deleted");
	zassert_equal(r.len, 1);
	zassert_equal(r.data[0], '\0');

	node_cfg = test_boot_cfg;
	test_app_defaults();
	zassert_ok(settings_load());
	zassert_str_equal(node_cfg.ntp, "");
}

/* An empty value over a set one: the old text is gone after a restart too. */
ZTEST(node_config, test_emptying_a_set_string_survives_a_restart)
{
	zassert_ok(node_config_set("ntp", "ntp.lan"));
	zassert_ok(node_config_set("ntp", ""));

	node_cfg = test_boot_cfg;
	test_app_defaults();
	zassert_ok(settings_load());
	zassert_str_equal(node_cfg.ntp, "");
}

/* The marker on flash as the module writes it, read by a fresh boot. */
ZTEST(node_config, test_load_reads_one_nul_byte_as_empty)
{
	zassert_ok(settings_save_one("app/ntp", "", 1));
	zassert_ok(settings_load());
	zassert_str_equal(node_cfg.ntp, "");
}

/* What zled wrote for "" (a deleted key) still gives the default (ADR-0003). */
ZTEST(node_config, test_load_of_a_deleted_key_keeps_the_default)
{
	zassert_ok(settings_save_one("app/ntp", "x", 1));
	zassert_ok(settings_save_one("app/ntp", NULL, 0));
	zassert_ok(settings_load());
	zassert_str_equal(node_cfg.ntp, "pool.ntp.org");
}

/* A REQUIRED string must not become empty through the marker. */
ZTEST(node_config, test_load_refuses_one_nul_byte_for_a_required_string)
{
	zassert_equal(settings_runtime_set("app/host", "", 1), -EINVAL);
	zassert_str_equal(node_cfg.host, "homeassistant.local");
}

/* Only exactly one NUL is the marker; numbers never take it. */
ZTEST(node_config, test_load_refuses_other_nul_values)
{
	static const char two[] = {'\0', '\0'};
	static const char lead[] = {'\0', 'a'};
	static const char trail[] = {'a', '\0'};

	zassert_equal(settings_runtime_set("app/ntp", two, sizeof(two)), -EINVAL);
	zassert_equal(settings_runtime_set("app/ntp", lead, sizeof(lead)), -EINVAL);
	zassert_equal(settings_runtime_set("app/ntp", trail, sizeof(trail)), -EINVAL);
	zassert_str_equal(node_cfg.ntp, "pool.ntp.org");
	zassert_not_equal(settings_runtime_set("app/port", "", 1), 0);
	zassert_equal(node_cfg.port, 1883);
}

/* A secret set to "" keeps zled's behaviour: no key (node_config_clear is the explicit way). */
ZTEST(node_config, test_empty_secret_is_not_stored)
{
	zassert_ok(node_config_set("pass", "s3cret"));
	zassert_ok(node_config_set("pass", ""));
	zassert_false(stored("app/pass").found);
}

/* A non-empty value is still the characters only, no NUL (ADR-0003). */
ZTEST(node_config, test_non_empty_string_has_no_nul_on_flash)
{
	zassert_ok(node_config_set("ntp", "ntp.lan"));
	ASSERT_STORED("app/ntp", "ntp.lan");
}

/* Module Fields after v0.1 live under "node/" (NODE_FF_NODE_KEY, ADR-0003, SPEC-0003). */
ZTEST(node_config, test_node_key_field_is_stored_and_loaded_under_node)
{
	zassert_ok(node_config_set("roam_rssi", "-75"));
	ASSERT_STORED("node/roam_rssi", "-75");
	zassert_false(stored("app/roam_rssi").found);

	node_roam_cfg = test_boot_roam;
	zassert_ok(settings_load());
	zassert_equal(node_roam_cfg.roam_rssi, -75);
}

ZTEST(node_config, test_node_key_field_is_not_loaded_from_app_and_app_field_not_from_node)
{
	zassert_equal(settings_runtime_set("app/roam_rssi", "-80", 3), -ENOENT);
	zassert_equal(node_roam_cfg.roam_rssi, test_boot_roam.roam_rssi);
	zassert_equal(settings_runtime_set("node/port", "1884", 4), -ENOENT);
	zassert_equal(node_cfg.port, test_boot_cfg.port);
	zassert_ok(settings_runtime_set("node/roam_hold", "900", 3));
	zassert_equal(node_roam_cfg.roam_hold, 900);
}
