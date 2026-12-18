/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Setup mode SSID and mDNS host name (ADR-0003: names unchanged). zled today: SSID
 * "zled-" + last 6 Device ID chars (provision.c); host name CONFIG_NET_HOSTNAME="zled-" with
 * NET_HOSTNAME_UNIQUE, i.e. "zled-" + the Wi-Fi MAC in lowercase hex = "zled-404cca57c89c".
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/id.h>
#include <node/wifi.h>

ZTEST_SUITE(node_names, NULL, NULL, NULL, NULL, NULL);

#define GUARD 'Z'

ZTEST(node_names, test_ap_ssid_is_prefix_and_last_six_id_chars)
{
	char buf[16];

	zassert_equal(node_ap_ssid_fmt(buf, sizeof(buf), "zled", "404cca57c89c"), 11);
	zassert_str_equal(buf, "zled-57c89c");
	zassert_equal(node_ap_ssid_fmt(buf, sizeof(buf), "wmeter", "404cca57c89c"), 13);
	zassert_str_equal(buf, "wmeter-57c89c");
}

ZTEST(node_names, test_ap_ssid_with_short_id_uses_the_whole_id)
{
	char buf[16];

	zassert_equal(node_ap_ssid_fmt(buf, sizeof(buf), "zled", "c89c"), 9);
	zassert_str_equal(buf, "zled-c89c");
}

/* Longest allowed prefix (9 chars) fills the 16-byte SSID buffer exactly. */
ZTEST(node_names, test_ap_ssid_exact_fit_and_one_byte_short)
{
	char buf[20];

	memset(buf, GUARD, sizeof(buf));
	/* 9 + 1 + 6 = 16 characters: needs 17 bytes with the NUL */
	zassert_equal(node_ap_ssid_fmt(buf, 17, "abcdefghi", "404cca57c89c"), 16);
	zassert_str_equal(buf, "abcdefghi-57c89c");
	zassert_equal(buf[17], GUARD);

	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_ap_ssid_fmt(buf, 16, "abcdefghi", "404cca57c89c"), -ENOSPC);
	zassert_not_null(memchr(buf, '\0', 16), "not terminated within len");
	zassert_equal(buf[16], GUARD, "wrote past len");
}

ZTEST(node_names, test_hostname_is_prefix_and_whole_device_id)
{
	char buf[64];

	zassert_equal(node_hostname_fmt(buf, sizeof(buf), "zled", "404cca57c89c"), 17);
	zassert_str_equal(buf, "zled-404cca57c89c");
	zassert_equal(node_hostname_fmt(buf, sizeof(buf), "wmeter", "404cca57c89c"), 19);
	zassert_str_equal(buf, "wmeter-404cca57c89c");
}

ZTEST(node_names, test_hostname_exact_fit_and_one_byte_short)
{
	char buf[24];

	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_hostname_fmt(buf, 18, "zled", "404cca57c89c"), 17);
	zassert_str_equal(buf, "zled-404cca57c89c");
	zassert_equal(buf[18], GUARD);

	memset(buf, GUARD, sizeof(buf));
	zassert_equal(node_hostname_fmt(buf, 17, "zled", "404cca57c89c"), -ENOSPC);
	zassert_not_null(memchr(buf, '\0', 17), "not terminated within len");
	zassert_equal(buf[17], GUARD, "wrote past len");
}

ZTEST(node_names, test_null_inputs_are_einval)
{
	char buf[32];

	zassert_equal(node_ap_ssid_fmt(buf, sizeof(buf), NULL, "404cca57c89c"), -EINVAL);
	zassert_equal(node_ap_ssid_fmt(buf, sizeof(buf), "zled", NULL), -EINVAL);
	zassert_equal(node_hostname_fmt(buf, sizeof(buf), NULL, "404cca57c89c"), -EINVAL);
	zassert_equal(node_hostname_fmt(buf, sizeof(buf), "zled", NULL), -EINVAL);
}

/* This Node: CONFIG_NODE_HOST_PREFIX ("node", or "zled" in the zled_prefixes scenario). */
ZTEST(node_names, test_this_nodes_names_use_kconfig_prefix_and_device_id)
{
	const char *want_prefix = IS_ENABLED(CONFIG_TEST_EXPECT_ZLED_PREFIXES) ? "zled-" : "node-";
	const char *id = node_device_id();
	char buf[64];

	zassert_equal(node_hostname(buf, sizeof(buf)), 17);
	zassert_mem_equal(buf, want_prefix, 5);
	zassert_str_equal(buf + 5, id);

	zassert_equal(node_ap_ssid(buf, sizeof(buf)), 11);
	zassert_mem_equal(buf, want_prefix, 5);
	zassert_str_equal(buf + 5, id + 6);
}
