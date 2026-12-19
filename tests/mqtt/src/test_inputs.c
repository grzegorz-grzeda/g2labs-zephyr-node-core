/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007: what comes in from the broker. Payloads and topics are length-bounded, not
 * NUL-terminated (they sit in the MQTT rx buffer). Wildcard subscriptions ('+' = one level),
 * node_mqtt_number() for HA's float numbers (zled whole_number(), mqtt_ha.c:497, tightened: a
 * fraction other than zeros is refused), and the core commands restart / update install
 * (zled mqtt_ha.c:584-591: exact "PRESS" and "install").
 */

#include <errno.h>
#include <limits.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/mqtt.h>

#include "goldens.h"
#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_match, NULL, NULL, NULL, NULL, NULL);
ZTEST_SUITE(mqtt_number, NULL, NULL, NULL, NULL, NULL);
ZTEST_SUITE(mqtt_cmd, NULL, NULL, NULL, NULL, NULL);

static bool match(const char *filter, const char *topic)
{
	return node_mqtt_topic_match(filter, topic, strlen(topic));
}

/* ---- wildcard match ---- */

ZTEST(mqtt_match, test_exact_topic_matches_itself_only)
{
	zassert_true(match("restart", "restart"));
	zassert_false(match("restart", "restarts"));
	zassert_false(match("restart", "restar"));
	zassert_false(match("restart", "Restart"));
}

ZTEST(mqtt_match, test_plus_matches_one_level)
{
	zassert_true(match("relay/+/set", "relay/1/set"));
	zassert_true(match("relay/+/set", "relay/12/set"));
	zassert_true(match("relay/+/auto/set", "relay/4/auto/set"));
	zassert_true(match("+/set", "fx/set"));
}

ZTEST(mqtt_match, test_plus_never_matches_across_a_slash)
{
	zassert_true(match("relay/+/set", "relay/1/set"), "positive case first");
	zassert_false(match("relay/+/set", "relay/1/2/set"));
	zassert_false(match("relay/+/set", "relay/1/auto/set"));
	zassert_false(match("relay/+", "relay/1/set"));
	zassert_false(match("relay/+/set", "relay/1/set/x"));
	zassert_false(match("relay/+/set", "relay/1/se"));
	zassert_false(match("relay/+/set", "relay/1"));
}

ZTEST(mqtt_match, test_topic_length_bounds_the_compare)
{
	static const char rx[] = "restartXYZ"; /* rx buffer: no NUL after the topic */

	zassert_true(node_mqtt_topic_match("restart", rx, 7));
	zassert_false(node_mqtt_topic_match("restart", rx, 6));
	zassert_false(node_mqtt_topic_match("restart", rx, 8));
	zassert_true(node_mqtt_topic_match("relay/+/set", "relay/3/setjunk", 11));
}

/* ---- node_mqtt_number ---- */

static int num(const char *s, int32_t *out)
{
	return node_mqtt_number(s, strlen(s), out);
}

ZTEST(mqtt_number, test_whole_number_and_ha_float_forms)
{
	int32_t v;

	v = -7;
	zassert_ok(num("300", &v));
	zassert_equal(v, 300);
	v = -7;
	zassert_ok(num("300.0", &v));
	zassert_equal(v, 300);
	v = -7;
	zassert_ok(num("300.00", &v));
	zassert_equal(v, 300);
	v = -7;
	zassert_ok(num("0", &v));
	zassert_equal(v, 0);
}

ZTEST(mqtt_number, test_negative_numbers_and_int32_limits)
{
	int32_t v = 0;

	zassert_ok(num("-1", &v));
	zassert_equal(v, -1);
	zassert_ok(num("2147483647", &v));
	zassert_equal(v, INT32_MAX);
	zassert_ok(num("-2147483648", &v));
	zassert_equal(v, INT32_MIN);
}

ZTEST(mqtt_number, test_fraction_is_refused)
{
	int32_t v;

	zassert_ok(num("300", &v), "positive case first");
	zassert_true(num("300.5", &v) < 0);
	zassert_true(num("300.05", &v) < 0);
	zassert_true(num("0.1", &v) < 0);
}

ZTEST(mqtt_number, test_overflow_is_refused)
{
	int32_t v;

	zassert_ok(num("2147483647", &v), "positive case first");
	zassert_true(num("2147483648", &v) < 0);
	zassert_true(num("-2147483649", &v) < 0);
	zassert_true(num("99999999999999999999", &v) < 0);
}

ZTEST(mqtt_number, test_empty_junk_and_whitespace_are_refused)
{
	int32_t v;

	zassert_ok(num("5", &v), "positive case first");
	zassert_true(node_mqtt_number("", 0, &v) < 0);
	zassert_true(num("-", &v) < 0);
	zassert_true(num(".", &v) < 0);
	zassert_true(num(".0", &v) < 0);
	zassert_true(num("abc", &v) < 0);
	zassert_true(num("12abc", &v) < 0);
	zassert_true(num("1e3", &v) < 0);
	zassert_true(num(" 300", &v) < 0);
	zassert_true(num("300 ", &v) < 0);
	zassert_true(num("300\n", &v) < 0);
	zassert_true(num("ON", &v) < 0);
}

ZTEST(mqtt_number, test_payload_length_bounds_the_parse)
{
	static const char rx[] = "3009"; /* rx buffer: no NUL after the payload */
	int32_t v = 0;

	zassert_ok(node_mqtt_number(rx, 3, &v));
	zassert_equal(v, 300);
	zassert_true(node_mqtt_number("300.x", 5, &v) < 0);
	zassert_ok(node_mqtt_number("300.0junk", 5, &v));
	zassert_equal(v, 300);
}

/* ---- core command dispatch ---- */

static enum node_mqtt_core_cmd cmd(const char *topic, const char *payload)
{
	return node_mqtt_core_cmd(Z_BASE, topic, strlen(topic), payload, strlen(payload));
}

ZTEST(mqtt_cmd, test_restart_only_on_exact_press)
{
	zassert_equal(cmd(Z_T_RESTART, "PRESS"), NODE_MQTT_CMD_RESTART);
	zassert_equal(cmd(Z_T_RESTART, "press"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(Z_T_RESTART, "PRES"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(Z_T_RESTART, "PRESSED"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(Z_T_RESTART, ""), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(Z_T_RESTART, "install"), NODE_MQTT_CMD_NONE);
}

ZTEST(mqtt_cmd, test_install_only_on_exact_install)
{
	zassert_equal(cmd(Z_T_INSTALL, "install"), NODE_MQTT_CMD_INSTALL);
	zassert_equal(cmd(Z_T_INSTALL, "INSTALL"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(Z_T_INSTALL, "installx"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(Z_T_INSTALL, "PRESS"), NODE_MQTT_CMD_NONE);
}

ZTEST(mqtt_cmd, test_payload_is_length_bounded_not_nul_terminated)
{
	static const char rx[] = "PRESSinstall"; /* rx buffer: payload not NUL-terminated */

	zassert_equal(node_mqtt_core_cmd(Z_BASE, Z_T_RESTART, strlen(Z_T_RESTART), rx, 5),
		      NODE_MQTT_CMD_RESTART);
	zassert_equal(node_mqtt_core_cmd(Z_BASE, Z_T_RESTART, strlen(Z_T_RESTART), rx, 6),
		      NODE_MQTT_CMD_NONE);
	zassert_equal(node_mqtt_core_cmd(Z_BASE, Z_T_INSTALL, strlen(Z_T_INSTALL), rx + 5, 7),
		      NODE_MQTT_CMD_INSTALL);
}

ZTEST(mqtt_cmd, test_other_topics_never_trigger_a_core_command)
{
	static const char rx[] = Z_T_RESTART "/x";

	zassert_equal(cmd(Z_T_RESTART, "PRESS"), NODE_MQTT_CMD_RESTART, "positive case first");
	zassert_equal(cmd("zled/000000000000/restart", "PRESS"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd("zled/404cca57c89c/identify", "PRESS"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd("zled/404cca57c89c/update", "install"), NODE_MQTT_CMD_NONE);
	zassert_equal(cmd(rx, "PRESS"), NODE_MQTT_CMD_NONE);
	/* the topic is length-bounded too: rx without its "/x" is the restart topic */
	zassert_equal(node_mqtt_core_cmd(Z_BASE, rx, strlen(Z_T_RESTART), "PRESS", 5),
		      NODE_MQTT_CMD_RESTART);
}
