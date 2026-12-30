/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Saving the Configuration page: node_web_validate() checks every field with zled's
 * user-visible messages (web.c validate()), node_web_save_plan() lists what a valid form
 * stores, in zled's order (save_all(): plain Fields, then the non-empty secrets), without I/O.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/config.h>

#include "node_web.h"
#include "tz.h"
#include "web_fields.h"

static struct form f;
static char msg[96];

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	web_reset();
	/* The base form keeps the stored password. A missing admin Field fails the asserts. */
	if (node_field_find("admin")) {
		web_set("admin", SECRET_ADMIN);
	}
	memset(msg, 0, sizeof(msg));
}

/* Validates the base form with key=val; expects exactly this message. */
static void rejects(const char *key, const char *val, const char *want)
{
	web_form(&f, key, val);
	zassert_equal(node_web_validate(&f, msg, sizeof(msg)), -EINVAL, "%s=%s accepted", key,
		      val ? val : "(none)");
	zassert_str_equal(msg, want);
}

static const char *rep(char c, size_t n)
{
	static char s[200];

	memset(s, c, n);
	s[n] = '\0';
	return s;
}

ZTEST(web_validate, test_accepts_complete_form)
{
	web_form(&f, NULL, NULL);
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_wifi_fields)
{
	rejects("ssid", "", "Wi-Fi network: missing field");
	rejects("ssid", rep('s', 33), "Wi-Fi network: value too long");
	rejects("wpass", "short12", "Wi-Fi password: at least 8 characters");
	rejects("wpass", rep('p', 65), "Wi-Fi password: value too long");
}

ZTEST(web_validate, test_wifi_password_empty_or_long_enough)
{
	web_form(&f, "wpass", "");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "empty: open network or kept");
	web_form(&f, "wpass", "12345678");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_string_fields)
{
	rejects("host", "", "MQTT host: missing field");
	rejects("host", rep('h', 64), "MQTT host: value too long");
	rejects("user", rep('u', 32), "MQTT user: value too long");
	rejects("prefix", "", "Topic prefix: missing field");
	rejects("discovery", rep('d', 32), "Discovery prefix: value too long");
	rejects("ntp", rep('n', 64), "NTP server: value too long");
	rejects("fw_url", rep('f', 128), "Image URL: value too long");
}

ZTEST(web_validate, test_optional_strings_may_be_empty)
{
	web_form2(&f, "user", "", "ntp", "");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
	web_form(&f, "fw_url", "");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_unsigned_fields)
{
	rejects("port", "0", "MQTT port: 1-65535");
	rejects("port", "65536", "MQTT port: 1-65535");
	rejects("port", "80a", "MQTT port: 1-65535");
	rejects("port", "", "MQTT port: 1-65535");
	rejects("max_bri", "101", "Maximum output: 1-100");
	rejects("max_bri", "-1", "Maximum output: 1-100");
}

ZTEST(web_validate, test_unsigned_bounds_accepted)
{
	web_form2(&f, "port", "65535", "max_bri", "1");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_tenths_field)
{
	rejects("t_offset", "10.1", "Temperature offset: -10.0 to 10.0");
	rejects("t_offset", "-10.1", "Temperature offset: -10.0 to 10.0");
	rejects("t_offset", "abc", "Temperature offset: -10.0 to 10.0");
	rejects("t_offset", "", "Temperature offset: -10.0 to 10.0");
	web_form(&f, "t_offset", "-10.0");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_enum_and_bool_fields)
{
	rejects("led_boot", "maybe", "At power-on: invalid");
	rejects("mode", "On", "Mode: invalid"); /* the label is not the value */
	rejects("fx_reverse", "2", "Effect direction: invalid");
	web_form2(&f, "led_boot", "off", "fx_reverse", "0");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_from_form_error_is_shown)
{
	rejects("lpr", "11", "Litres per revolution: 0.000001 to 10");
	rejects("lpr", "0.0000001", "Litres per revolution: 0.000001 to 10");
}

ZTEST(web_validate, test_time_zone)
{
	struct tz z;

	zassert_not_equal(tz_parse("1234", &z), 0, "precondition: not a TZ string");
	rejects("tz", "", "Time zone: missing field");
	rejects("tz", "1234", "Time zone: not a POSIX TZ string");
	rejects("tz", rep('A', 48), "Time zone: value too long");
}

ZTEST(web_validate, test_mqtt_password_empty_keeps_stored)
{
	web_form(&f, "mpass", "");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
	rejects("mpass", rep('m', 64), "MQTT password: value too long");
}

ZTEST(web_validate, test_admin_password_required_while_unset)
{
	web_clear("admin");
	rejects("admin", "", "Admin password: required");
	web_form(&f, "admin", "Adm1n-secret");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_admin_password_length)
{
	rejects("admin", "short12", "Admin password: at least 8 characters");
	rejects("admin", rep('a', 64), "Admin password: value too long");
	web_form(&f, "admin", ""); /* stored one kept */
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_every_missing_field_is_an_error)
{
	for (size_t i = 0; web_form_keys[i]; i++) {
		web_form(&f, web_form_keys[i], NULL);
		msg[0] = '\0';
		zassert_equal(node_web_validate(&f, msg, sizeof(msg)), -EINVAL, "without %s",
			      web_form_keys[i]);
		zassert_not_equal(msg[0], '\0', "a message without %s", web_form_keys[i]);
	}
	rejects("discovery", NULL, "Discovery prefix: missing field");
	rejects("admin", NULL, "Admin password: missing field");
}

ZTEST(web_validate, test_first_bad_field_in_page_order)
{
	web_form2(&f, "port", "0", "ssid", "");
	zassert_equal(node_web_validate(&f, msg, sizeof(msg)), -EINVAL);
	zassert_str_equal(msg, "Wi-Fi network: missing field");
	web_form2(&f, "tz", "1234", "max_bri", "0");
	zassert_equal(node_web_validate(&f, msg, sizeof(msg)), -EINVAL);
	zassert_str_equal(msg, "Maximum output: 1-100", "Application tab before Time");
}

ZTEST(web_validate, test_api_token_is_not_expected_in_form)
{
	web_form(&f, "api_token", "fedcba9876543210fedcba9876543210");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_validation_stores_nothing)
{
	char host[64];

	web_form(&f, NULL, NULL); /* host=broker.lan */
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
	zassert_true(node_field_format(node_field_find("host"), host, sizeof(host)) > 0);
	zassert_str_equal(host, "homeassistant.local");
	zassert_equal(web_app.t_offset, -15);
}

ZTEST_SUITE(web_validate, NULL, NULL, before, NULL, NULL);

/* ---- save plan ---- */

static struct node_web_save_item items[40];

static int find(int n, const char *key)
{
	for (int i = 0; i < n; i++) {
		if (items[i].key && !strcmp(items[i].key, key)) {
			return i;
		}
	}
	return -1;
}

static const char *text_of(int n, const char *key)
{
	int i = find(n, key);

	zassert_true(i >= 0, "%s not in the plan", key);
	return items[i].text;
}

static int plan(void)
{
	memset(items, 0, sizeof(items));

	/* The plan is made for a valid form (test_validate.c checks these forms pass). */
	int n = node_web_save_plan(&f, items, ARRAY_SIZE(items));

	zassert_true(n > 0, "plan: %d", n);
	return n;
}

static const char *const plain[] = {
	"roam", "roam_rssi", "roam_hyst", "roam_scan", "roam_hold",
	"host", "port", "user", "prefix", "discovery", "fw_url", "ntp", "tz",
	"max_bri", "t_offset", "led_boot", "fx_reverse", "mode", "lpr", "offset", "big",
	"relay1_auto", "th_interval", "note_a", "note_b",
};

ZTEST(web_save, test_plan_holds_every_plain_field_canonical)
{
	web_form(&f, NULL, NULL);

	int n = plan();

	/* Plain Fields plus the non-empty API key; MQTT and admin passwords are empty (kept). */
	zassert_equal(n, ARRAY_SIZE(plain) + 1, "plan: %d", n);
	zassert_equal(find(n, "apikey"), n - 1, "the secret after the plain Fields");
	zassert_str_equal(items[n - 1].text, "k3y-value");
	zassert_false(items[n - 1].clear);
	for (size_t i = 0; i < ARRAY_SIZE(plain); i++) {
		zassert_true(find(n, plain[i]) >= 0, "%s missing", plain[i]);
	}
	zassert_str_equal(text_of(n, "host"), "broker.lan");
	zassert_str_equal(text_of(n, "port"), "1883");
	zassert_str_equal(text_of(n, "user"), "ha");
	zassert_str_equal(text_of(n, "tz"), "CET-1CEST,M3.5.0,M10.5.0/3");
	zassert_str_equal(text_of(n, "fw_url"), "http://ha.lan/local/zled.bin");
	zassert_str_equal(text_of(n, "led_boot"), "last");
	zassert_str_equal(text_of(n, "fx_reverse"), "1");
	zassert_str_equal(text_of(n, "mode"), "on");
}

ZTEST(web_save, test_plan_converts_tenths_and_from_form)
{
	web_form2(&f, "t_offset", "0.5", "lpr", "2.25");

	int n = plan();

	zassert_str_equal(text_of(n, "t_offset"), "5", "tenths stored raw");
	zassert_str_equal(text_of(n, "lpr"), "2250000", "litres -> µL");

	web_form(&f, NULL, NULL);
	n = plan();
	zassert_str_equal(text_of(n, "t_offset"), "-15");
	zassert_str_equal(text_of(n, "lpr"), "100000");
}

ZTEST(web_save, test_plan_order_follows_zled)
{
	web_form(&f, NULL, NULL);

	int n = plan();

	zassert_true(find(n, "host") < find(n, "port") && find(n, "port") < find(n, "user") &&
		     find(n, "user") < find(n, "prefix") &&
		     find(n, "prefix") < find(n, "discovery"));
	zassert_true(find(n, "fw_url") < find(n, "ntp") && find(n, "ntp") < find(n, "tz"));
	zassert_true(find(n, "max_bri") < find(n, "t_offset") &&
		     find(n, "t_offset") < find(n, "led_boot") &&
		     find(n, "led_boot") < find(n, "fx_reverse") &&
		     find(n, "fx_reverse") < find(n, "mode") && find(n, "mode") < find(n, "lpr") &&
		     find(n, "lpr") < find(n, "offset") && find(n, "offset") < find(n, "big") &&
		     find(n, "big") < find(n, "relay1_auto"));
	for (int i = 0; i < n; i++) {
		zassert_false(items[i].clear, "%s", items[i].key);
	}
}

ZTEST(web_save, test_empty_secrets_are_kept_not_saved)
{
	web_form(&f, NULL, NULL); /* mpass= and admin= empty */

	int n = plan();

	zassert_equal(find(n, "pass"), -1, "empty MQTT password keeps the stored one");
	zassert_equal(find(n, "admin"), -1, "empty admin password keeps the stored one");
}

ZTEST(web_save, test_non_empty_secrets_saved_after_plain_fields)
{
	web_form2(&f, "mpass", SECRET_MQTT, "admin", "New-admin-pw");

	int n = plan();

	zassert_equal(n, ARRAY_SIZE(plain) + 3);
	zassert_equal(find(n, "pass"), n - 3, "MQTT password (form mpass) after plain Fields");
	zassert_str_equal(items[n - 3].text, SECRET_MQTT);
	zassert_equal(find(n, "apikey"), n - 2, "secrets in group order");
	zassert_equal(find(n, "admin"), n - 1, "admin password last");
	zassert_str_equal(items[n - 1].text, "New-admin-pw");
}

ZTEST(web_save, test_plan_never_holds_wifi_csrf_or_token)
{
	web_form2(&f, "wpass", "wifi-pass-1", "api_token", "fedcba9876543210fedcba9876543210");

	int n = plan();

	zassert_equal(find(n, "ssid"), -1);
	zassert_equal(find(n, "wpass"), -1);
	zassert_equal(find(n, "csrf"), -1);
	zassert_equal(find(n, "api_token"), -1, "NO_FORM: only the token buttons set it");
	zassert_equal(find(n, "mpass"), -1, "stored under the Field key, pass");
}

ZTEST(web_save, test_plan_too_small_is_refused)
{
	web_form(&f, NULL, NULL);
	zassert_equal(node_web_save_plan(&f, items, 3), -ENOSPC);
}

ZTEST(web_save, test_plan_does_no_io)
{
	char host[64];

	web_form(&f, NULL, NULL);
	(void)plan();
	zassert_true(node_field_format(node_field_find("host"), host, sizeof(host)) > 0);
	zassert_str_equal(host, "homeassistant.local", "RAM untouched");
	zassert_equal(web_app.lpr, 100000);
}

static void save_before(void *fixture)
{
	before(fixture);
}

ZTEST_SUITE(web_save, NULL, NULL, save_before, NULL, NULL);

/* ---- review round 1 ---- */

ZTEST(web_save, test_empty_secret_without_keep_empty_is_cleared)
{
	web_form(&f, "apikey", "");

	int n = plan();
	int i = find(n, "apikey");

	zassert_true(i >= 0, "an empty non-KEEP_EMPTY secret is in the plan");
	zassert_true(items[i].clear, "marked for deletion");
	zassert_str_equal(items[i].text, "");
	zassert_equal(i, n - 1, "with the secrets, after the plain Fields");
}

ZTEST(web_save, test_empty_keep_empty_secret_has_no_item)
{
	web_form2(&f, "mpass", "", "admin", "");

	int n = plan();

	zassert_equal(find(n, "pass"), -1);
	zassert_equal(find(n, "admin"), -1);
	zassert_true(find(n, "apikey") >= 0 && !items[find(n, "apikey")].clear);
}

ZTEST(web_save, test_tabless_group_is_not_saved)
{
	web_form(&f, NULL, NULL);

	int n = plan();

	zassert_equal(find(n, "hidden"), -1);
	web_form(&f, "hidden", "5");
	n = plan();
	zassert_equal(find(n, "hidden"), -1, "even when posted");
	zassert_equal(web_app.hidden, 3);
}

ZTEST(web_validate, test_tabless_group_is_not_validated)
{
	web_form(&f, NULL, NULL); /* no "hidden" in the form */
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
	web_form(&f, "hidden", "99999");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_plain_int_range_message)
{
	rejects("offset", "6", "Offset: -5 to 5");
	rejects("offset", "-6", "Offset: -5 to 5");
	web_form(&f, "offset", "-5");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

ZTEST(web_validate, test_uint_up_to_int32_max)
{
	web_form(&f, "big", "2147483647");
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
	rejects("big", "2147483648", "Big: 0-2147483647");
}
