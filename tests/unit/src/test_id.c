/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Device ID and the host / uid prefixes (ADR-0003: unique_id and mDNS names unchanged). */

#include <ctype.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/id.h>

ZTEST_SUITE(node_id, NULL, NULL, NULL, NULL, NULL);

/* MAC 40:4c:ca:57:c8:9c gives Device ID "404cca57c89c" (as zled formats it). */
ZTEST(node_id, test_device_id_is_lowercase_hex_of_the_mac)
{
	static const uint8_t mac[6] = {0x40, 0x4c, 0xca, 0x57, 0xc8, 0x9c};
	char out[14];

	memset(out, 'Z', sizeof(out));
	zassert_ok(node_id_format(mac, out));
	zassert_str_equal(out, "404cca57c89c");
	zassert_equal(out[13], 'Z', "wrote past 13 bytes");
}

ZTEST(node_id, test_device_id_keeps_leading_zeros)
{
	static const uint8_t mac[6] = {0x00, 0x0a, 0xff, 0x10, 0x00, 0x01};
	char out[13];

	zassert_ok(node_id_format(mac, out));
	zassert_str_equal(out, "000aff100001");
}

ZTEST(node_id, test_prefixes_come_from_kconfig)
{
	const char *want = IS_ENABLED(CONFIG_TEST_EXPECT_ZLED_PREFIXES) ? "zled" : "node";

	zassert_str_equal(node_host_prefix(), want);
	zassert_str_equal(node_uid_prefix(), want);
}

/* The running Node's ID: 12 lowercase hex chars, computed once, same buffer every call. */
ZTEST(node_id, test_device_id_of_this_node_is_stable_lowercase_hex)
{
	const char *a = node_device_id();
	const char *b = node_device_id();

	zassert_not_null(a);
	zassert_equal(strlen(a), 12, "'%s'", a);
	for (size_t i = 0; i < 12; i++) {
		zassert_true(isdigit((unsigned char)a[i]) || (a[i] >= 'a' && a[i] <= 'f'),
			     "char %zu of '%s'", i, a);
	}
	zassert_equal_ptr(a, b);
	zassert_str_equal(a, b);
}
