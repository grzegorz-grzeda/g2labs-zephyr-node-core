/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Diagnostics JSON (ISSUE-0003). Goldens are zled's diag_json() output (Home Assistant
 * value_templates read it, ADR-0003) with the new "app" and "node" keys appended last.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/ztest.h>
#include <node/diag.h>

ZTEST_SUITE(node_diag, NULL, NULL, NULL, NULL, NULL);

#define GUARD 'Z'

static struct node_diag_values base(void)
{
	return (struct node_diag_values){
		.rssi = -61,
		.ssid = "home",
		.channel = 6,
		.ip = "192.168.1.23",
		.uptime_s = 3600,
		.reset = "power-on",
		.extra = NULL,
		.time = NULL,
		.synced = NULL,
		.app_version = "1.4.0",
		.node_version = "0.1.0",
	};
}

ZTEST(node_diag, test_unsynced_clock_prints_nulls_and_versions_last)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-61,\"ssid\":\"home\",\"channel\":6,\"ip\":\"192.168.1.23\","
		"\"uptime\":3600,\"reset\":\"power-on\",\"time\":null,\"synced\":null,"
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\"}";
	char buf[384];
	int rc = node_diag_format(buf, sizeof(buf), &v);

	zassert_equal(rc, (int)strlen(want), "rc %d", rc);
	zassert_str_equal(buf, want);
}

ZTEST(node_diag, test_synced_clock_prints_local_time_and_iso_sync_time)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-61,\"ssid\":\"home\",\"channel\":6,\"ip\":\"192.168.1.23\","
		"\"uptime\":3600,\"reset\":\"power-on\","
		"\"time\":\"2026-12-08 14:03:05 CET\",\"synced\":\"2026-12-08T14:03:05+01:00\","
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\"}";
	char buf[384];

	v.time = "2026-12-08 14:03:05 CET";
	v.synced = "2026-12-08T14:03:05+01:00";
	zassert_equal(node_diag_format(buf, sizeof(buf), &v), (int)strlen(want));
	zassert_str_equal(buf, want);
}

/* zled prints the clock only when both the time and the last sync are known. */
ZTEST(node_diag, test_time_without_sync_moment_counts_as_unsynced)
{
	struct node_diag_values v = base();
	char buf[384];

	v.time = "2026-12-08 14:03:05 CET";
	zassert_true(node_diag_format(buf, sizeof(buf), &v) > 0);
	zassert_not_null(strstr(buf, ",\"time\":null,\"synced\":null,"), "%s", buf);
}

/* zled's climate keys sit between "reset" and "time"; the Application extra goes there. */
ZTEST(node_diag, test_application_extra_goes_between_reset_and_time)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-72,\"ssid\":\"home\",\"channel\":11,\"ip\":\"10.0.0.7\","
		"\"uptime\":42,\"reset\":\"watchdog: sysworkq\","
		"\"temperature\":-1.5,\"humidity\":40.0,"
		"\"time\":\"2026-12-08 14:03:05 CET\",\"synced\":\"2026-12-08T14:03:05+01:00\","
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\"}";
	char buf[384];

	v.rssi = -72;
	v.channel = 11;
	v.ip = "10.0.0.7";
	v.uptime_s = 42;
	v.reset = "watchdog: sysworkq";
	v.extra = ",\"temperature\":-1.5,\"humidity\":40.0";
	v.time = "2026-12-08 14:03:05 CET";
	v.synced = "2026-12-08T14:03:05+01:00";
	zassert_equal(node_diag_format(buf, sizeof(buf), &v), (int)strlen(want));
	zassert_str_equal(buf, want);
}

/* Not connected: zled prints a zeroed Wi-Fi status and no address. No VERSION: app "". */
ZTEST(node_diag, test_offline_node_without_app_version)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":0,\"ssid\":\"\",\"channel\":0,\"ip\":\"\","
		"\"uptime\":4294967295,\"reset\":\"unknown\",\"time\":null,\"synced\":null,"
		"\"app\":\"\",\"node\":\"0.1.0\"}";
	char buf[384];

	v.rssi = 0;
	v.ssid = NULL;
	v.channel = 0;
	v.ip = NULL;
	v.uptime_s = UINT32_MAX;
	v.reset = "unknown";
	v.app_version = "";
	zassert_equal(node_diag_format(buf, sizeof(buf), &v), (int)strlen(want));
	zassert_str_equal(buf, want);
}

/* A network name is untrusted text: quotes, backslashes and control chars must not break JSON. */
ZTEST(node_diag, test_hostile_ssid_is_json_escaped)
{
	struct node_diag_values v = base();
	char buf[384];

	v.ssid = "a\"b\\c\n";
	zassert_true(node_diag_format(buf, sizeof(buf), &v) > 0);
	zassert_not_null(strstr(buf, ",\"ssid\":\"a\\\"b\\\\c\\n\",\"channel\":6,"), "%s", buf);
}

ZTEST(node_diag, test_other_control_chars_become_unicode_escapes)
{
	struct node_diag_values v = base();
	char buf[384];

	v.ssid = "x\x01y\x1f";
	zassert_true(node_diag_format(buf, sizeof(buf), &v) > 0);
	zassert_not_null(strstr(buf, "\"ssid\":\"x\\u0001y\\u001f\","), "%s", buf);
}

/* UTF-8 network names (bytes >= 0x80) pass through unchanged. */
ZTEST(node_diag, test_utf8_ssid_passes_through)
{
	struct node_diag_values v = base();
	char buf[384];

	v.ssid = "Caf\xc3\xa9";
	zassert_true(node_diag_format(buf, sizeof(buf), &v) > 0);
	zassert_not_null(strstr(buf, "\"ssid\":\"Caf\xc3\xa9\","), "%s", buf);
}

/* The Configuration page formats into 384 bytes: a worst-case realistic line must fit. */
ZTEST(node_diag, test_realistic_values_fit_384_bytes)
{
	struct node_diag_values v = base();
	char buf[384];
	int rc;

	v.rssi = -100;
	v.ssid = "\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\""; /* 32 */
	v.channel = 165;
	v.ip = "255.255.255.255";
	v.uptime_s = UINT32_MAX;
	v.reset = "watchdog: abcdefghijklmno";
	v.extra = ",\"temperature\":-40.0,\"humidity\":100.0";
	v.time = "2026-12-08 14:03:05 CEST";
	v.synced = "2026-12-08T14:03:05+02:00";
	v.app_version = "99.99.99-rc10";
	v.node_version = "99.99.99-rc10";
	rc = node_diag_format(buf, sizeof(buf), &v);
	zassert_true(rc > 0 && rc < (int)sizeof(buf), "rc %d", rc);
	zassert_equal(strlen(buf), (size_t)rc);
}

/*
 * NODE_DIAG_JSON_MAX holds the true worst case: 32-char SSID of control characters (6 bytes
 * each escaped), longest of every other value.
 */
ZTEST(node_diag, test_true_worst_case_fits_node_diag_json_max)
{
	static char buf[NODE_DIAG_JSON_MAX];
	char ssid[33], reset[42], extra[96], time[48], synced[48], app[32], node[32];
	struct node_diag_values v;
	int rc;

	memset(ssid, 0x01, 32);
	ssid[32] = '\0';
	memcpy(reset, "watchdog: ", 10);
	memset(reset + 10, 't', 31);
	reset[41] = '\0';
	extra[0] = ',';
	memset(extra + 1, '1', 94); /* the shape does not matter: the bytes are copied as they are */
	extra[95] = '\0';
	memset(time, 'T', 47);
	time[47] = '\0';
	memset(synced, 'S', 47);
	synced[47] = '\0';
	memset(app, 'a', 31);
	app[31] = '\0';
	memset(node, 'n', 31);
	node[31] = '\0';
	v = (struct node_diag_values){
		.rssi = -128,
		.ssid = ssid,
		.channel = 255,
		.bssid = "ff:ff:ff:ff:ff:ff",
		.networks = UINT32_MAX,
		.ip = "255.255.255.255",
		.uptime_s = UINT32_MAX,
		.reset = reset,
		.extra = extra,
		.time = time,
		.synced = synced,
		.app_version = app,
		.node_version = node,
	};
	rc = node_diag_format(buf, sizeof(buf), &v);
	zassert_true(rc > 0, "rc %d with NODE_DIAG_JSON_MAX %d", rc, NODE_DIAG_JSON_MAX);
	zassert_equal(strlen(buf), (size_t)rc);
	zassert_not_null(strstr(buf, "\"ssid\":\"\\u0001\\u0001"), "%s", buf);
}

/* Exactly fitting (length + NUL) works; one byte less is -ENOSPC; nothing past len is touched. */
ZTEST(node_diag, test_too_small_buffer_is_enospc_and_stays_in_bounds)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-61,\"ssid\":\"home\",\"channel\":6,\"ip\":\"192.168.1.23\","
		"\"uptime\":3600,\"reset\":\"power-on\",\"time\":null,\"synced\":null,"
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\"}";
	const size_t n = sizeof(want); /* with the NUL */
	char buf[sizeof(want) + 8];

	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_diag_format(buf, n, &v), (int)(n - 1));
	zassert_str_equal(buf, want);
	zassert_equal(buf[n], GUARD, "wrote past len");

	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_diag_format(buf, n - 1, &v), -ENOSPC);
	zassert_not_null(memchr(buf, '\0', n - 1), "not terminated within len");
	zassert_equal(buf[n - 1], GUARD, "wrote past len");

	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_diag_format(buf, 0, &v), -ENOSPC);
	zassert_equal(buf[0], GUARD, "wrote into a zero-length buffer");
}

/* Escaping grows the text: the size check must count escaped bytes, not raw ones. */
ZTEST(node_diag, test_escaping_growth_is_counted_in_the_size_check)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-61,\"ssid\":\"\\\"\\\"\\\"\\\"\",\"channel\":6,\"ip\":\"192.168.1.23\","
		"\"uptime\":3600,\"reset\":\"power-on\",\"time\":null,\"synced\":null,"
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\"}";
	char buf[sizeof(want) + 8];

	v.ssid = "\"\"\"\"";
	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_diag_format(buf, sizeof(want) - 1, &v), -ENOSPC);
	zassert_equal(buf[sizeof(want) - 1], GUARD, "wrote past len");
	zassert_equal(node_diag_format(buf, sizeof(want), &v), (int)strlen(want));
	zassert_str_equal(buf, want);
}

/* ISSUE-0005: a build signed with MCUboot's default key says so, after the versions. */
ZTEST(node_diag, test_dev_key_build_appends_devkey_after_versions)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-61,\"ssid\":\"home\",\"channel\":6,\"ip\":\"192.168.1.23\","
		"\"uptime\":3600,\"reset\":\"power-on\",\"time\":null,\"synced\":null,"
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\",\"devkey\":true}";
	char buf[384];

	v.devkey = true;
	zassert_equal(node_diag_format(buf, sizeof(buf), &v), (int)strlen(want), "%s", buf);
	zassert_str_equal(buf, want);
}

/* A release-key build keeps zled's document: no "devkey" member at all (not false). */
ZTEST(node_diag, test_release_key_build_has_no_devkey_member)
{
	struct node_diag_values v = base();
	char buf[384];

	v.devkey = false;
	zassert_true(node_diag_format(buf, sizeof(buf), &v) > 0);
	zassert_is_null(strstr(buf, "devkey"), "%s", buf);
}

/* The worst case with the flag still fits NODE_DIAG_JSON_MAX (617 + 14 bytes). */
ZTEST(node_diag, test_worst_case_with_devkey_fits_node_diag_json_max)
{
	static char buf[NODE_DIAG_JSON_MAX];
	char ssid[33], reset[42], extra[96], time[48], synced[48], app[32], node[32];
	struct node_diag_values v;
	int rc;

	memset(ssid, 0x01, 32);
	ssid[32] = '\0';
	memcpy(reset, "watchdog: ", 10);
	memset(reset + 10, 't', 31);
	reset[41] = '\0';
	extra[0] = ',';
	memset(extra + 1, '1', 94);
	extra[95] = '\0';
	memset(time, 'T', 47);
	time[47] = '\0';
	memset(synced, 'S', 47);
	synced[47] = '\0';
	memset(app, 'a', 31);
	app[31] = '\0';
	memset(node, 'n', 31);
	node[31] = '\0';
	v = (struct node_diag_values){
		.rssi = -128,
		.ssid = ssid,
		.channel = 255,
		.ip = "255.255.255.255",
		.uptime_s = UINT32_MAX,
		.reset = reset,
		.extra = extra,
		.time = time,
		.synced = synced,
		.app_version = app,
		.node_version = node,
		.devkey = true,
	};
	rc = node_diag_format(buf, sizeof(buf), &v);
	zassert_true(rc > 0, "rc %d with NODE_DIAG_JSON_MAX %d", rc, NODE_DIAG_JSON_MAX);
	zassert_equal(strlen(buf), (size_t)rc);
	zassert_not_null(strstr(buf, "\"node\":\"nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn\",\"devkey\":true}"),
			 "%s", buf);
}

/* Reset cause names: zled's diag.c table; the first match in its order wins. */
ZTEST(node_diag, test_reset_cause_single_flags)
{
	static const struct {
		uint32_t flags;
		const char *name;
	} cases[] = {
		{RESET_WATCHDOG, "watchdog"}, {RESET_BROWNOUT, "brownout"},
		{RESET_CPU_LOCKUP, "lockup"}, {RESET_SOFTWARE, "software"},
		{RESET_POR, "power-on"},      {RESET_PIN, "pin"},
		{RESET_DEBUG, "debug"},       {RESET_LOW_POWER_WAKE, "wake"},
	};

	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		const char *got = node_reset_cause_name(cases[i].flags);

		zassert_not_null(got, "flags 0x%x", cases[i].flags);
		zassert_str_equal(got, cases[i].name, "flags 0x%x", cases[i].flags);
	}
}

ZTEST(node_diag, test_reset_cause_combinations_follow_zled_priority)
{
	static const struct {
		uint32_t flags;
		const char *name;
	} cases[] = {
		{RESET_POR | RESET_WATCHDOG, "watchdog"},
		{RESET_PIN | RESET_BROWNOUT, "brownout"},
		{RESET_SOFTWARE | RESET_CPU_LOCKUP, "lockup"},
		{RESET_PIN | RESET_SOFTWARE, "software"},
		{RESET_PIN | RESET_POR, "power-on"},
		{RESET_DEBUG | RESET_PIN, "pin"},
		{RESET_LOW_POWER_WAKE | RESET_DEBUG, "debug"},
		{RESET_CLOCK | RESET_LOW_POWER_WAKE, "wake"},
	};

	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		const char *got = node_reset_cause_name(cases[i].flags);

		zassert_not_null(got, "flags 0x%x", cases[i].flags);
		zassert_str_equal(got, cases[i].name, "flags 0x%x", cases[i].flags);
	}
}

ZTEST(node_diag, test_reset_cause_none_or_unnamed_is_unknown)
{
	static const uint32_t cases[] = {0, RESET_CLOCK, RESET_SECURITY | RESET_HARDWARE,
					 RESET_USER | RESET_FLASH | RESET_BOOTLOADER};

	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		const char *got = node_reset_cause_name(cases[i]);

		zassert_not_null(got, "flags 0x%x", cases[i]);
		zassert_str_equal(got, "unknown", "flags 0x%x", cases[i]);
	}
}

/* SPEC-0003 R5: the AP and the Stored network count, after the channel, when known. */
ZTEST(node_diag, test_bssid_and_networks_follow_the_channel)
{
	struct node_diag_values v = base();
	static const char want[] =
		"{\"rssi\":-61,\"ssid\":\"home\",\"channel\":6,\"bssid\":\"aa:00:00:00:00:01\","
		"\"networks\":2,\"ip\":\"192.168.1.23\","
		"\"uptime\":3600,\"reset\":\"power-on\",\"time\":null,\"synced\":null,"
		"\"app\":\"1.4.0\",\"node\":\"0.1.0\"}";
	char buf[384];
	int rc;

	v.bssid = "aa:00:00:00:00:01";
	v.networks = 2;
	rc = node_diag_format(buf, sizeof(buf), &v);
	zassert_equal(rc, (int)strlen(want), "rc %d", rc);
	zassert_str_equal(buf, want);
}
