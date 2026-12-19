/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007 review 1: inbound routing. Every message under <base>/ goes to a core command or to
 * the first matching Application subscription (by order); anything else, and anything too long
 * for the rx copy (topic >= 128, payload >= 256 bytes), is dropped. Topic and payload are
 * length-bounded, not NUL-terminated.
 */

#include <string.h>
#include <zephyr/ztest.h>

#include "goldens.h"
#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_route, NULL, NULL, NULL, NULL, NULL);

/* zled-like subscriptions; "+/set" overlaps "relay/+/set"'s neighbours on purpose. */
static const char *const subs[] = {
	"set",            /* 0 */
	"relay/+/set",    /* 1 */
	"relay/+/auto/set", /* 2 */
	"fx/speed/set",   /* 3 */
	"+/set",          /* 4: also matches fx/set, boot/set, max/set */
	"fx/set",         /* 5: never reached, 4 comes first */
};

static struct node_mqtt_route route(const char *topic, const char *payload)
{
	return node_mqtt_route(Z_BASE, topic, strlen(topic), payload, strlen(payload), subs,
			       ARRAY_SIZE(subs));
}

static void expect_sub(const char *topic, int index)
{
	struct node_mqtt_route r = route(topic, "ON");

	zassert_equal(r.kind, NODE_MQTT_ROUTE_SUB, "%s: kind %d", topic, r.kind);
	zassert_equal(r.sub_index, index, "%s: sub %d", topic, r.sub_index);
}

static void expect_drop(const char *topic, const char *payload)
{
	struct node_mqtt_route r = route(topic, payload);

	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "%s: kind %d", topic, r.kind);
}

ZTEST(mqtt_route, test_core_restart_and_install)
{
	struct node_mqtt_route r = route(Z_T_RESTART, "PRESS");

	zassert_equal(r.kind, NODE_MQTT_ROUTE_CORE);
	zassert_equal(r.core_cmd, NODE_MQTT_CMD_RESTART);
	r = route(Z_T_INSTALL, "install");
	zassert_equal(r.kind, NODE_MQTT_ROUTE_CORE);
	zassert_equal(r.core_cmd, NODE_MQTT_CMD_INSTALL);
}

ZTEST(mqtt_route, test_core_topic_with_wrong_payload_runs_no_command_and_no_sub)
{
	static const char *const any[] = {"+"};
	struct node_mqtt_route r;

	r = node_mqtt_route(Z_BASE, Z_T_RESTART, strlen(Z_T_RESTART), "PRESS", 5, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_CORE, "positive case first");
	r = node_mqtt_route(Z_BASE, Z_T_RESTART, strlen(Z_T_RESTART), "press", 5, any, 1);
	zassert_not_equal(r.kind, NODE_MQTT_ROUTE_SUB, "the core topic is not the app's");
	zassert_false(r.kind == NODE_MQTT_ROUTE_CORE && r.core_cmd != NODE_MQTT_CMD_NONE);
}

ZTEST(mqtt_route, test_exact_and_wildcard_subscriptions)
{
	expect_sub(Z_BASE "/set", 0);
	expect_sub(Z_BASE "/relay/1/set", 1);
	expect_sub(Z_BASE "/relay/4/auto/set", 2);
	expect_sub(Z_BASE "/fx/speed/set", 3);
	expect_sub(Z_BASE "/boot/set", 4);
}

ZTEST(mqtt_route, test_first_matching_subscription_wins)
{
	expect_sub(Z_BASE "/fx/set", 4); /* "+/set" (4) before "fx/set" (5) */
	expect_sub(Z_BASE "/max/set", 4);
}

ZTEST(mqtt_route, test_topics_outside_the_base_are_dropped)
{
	expect_sub(Z_BASE "/set", 0); /* positive case first */
	expect_drop("zled/000000000000/set", "ON");
	expect_drop("other/404cca57c89c/set", "ON");
	expect_drop("zled/404cca57c89c0/set", "ON"); /* base is a prefix, not a level */
	expect_drop("set", "ON");
	expect_drop(Z_BASE "/unknown", "ON");
	expect_drop(Z_BASE "/relay/1/2/set", "ON");
}

ZTEST(mqtt_route, test_base_alone_or_with_empty_suffix_is_dropped)
{
	static const char *const any[] = {"+"};
	struct node_mqtt_route r;

	r = node_mqtt_route(Z_BASE, Z_BASE "/x", strlen(Z_BASE "/x"), "1", 1, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_SUB, "positive case first");
	r = node_mqtt_route(Z_BASE, Z_BASE, strlen(Z_BASE), "1", 1, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "base alone");
	r = node_mqtt_route(Z_BASE, Z_BASE "/", strlen(Z_BASE "/"), "1", 1, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "base with an empty suffix");
}

ZTEST(mqtt_route, test_topic_of_128_bytes_or_more_is_dropped)
{
	static const char *const any[] = {"+"};
	char topic[200];
	size_t base_len = strlen(Z_BASE "/");
	struct node_mqtt_route r;

	strcpy(topic, Z_BASE "/");
	memset(topic + base_len, 'a', sizeof(topic) - base_len);
	/* 127 bytes: still routed */
	r = node_mqtt_route(Z_BASE, topic, 127, "1", 1, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_SUB, "127-byte topic");
	r = node_mqtt_route(Z_BASE, topic, 128, "1", 1, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "128-byte topic");
	r = node_mqtt_route(Z_BASE, topic, sizeof(topic), "1", 1, any, 1);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "200-byte topic");
}

ZTEST(mqtt_route, test_payload_of_256_bytes_or_more_is_dropped)
{
	static char payload[300];
	static const char t[] = Z_BASE "/set";
	struct node_mqtt_route r;

	memset(payload, '1', sizeof(payload));
	r = node_mqtt_route(Z_BASE, t, strlen(t), payload, 255, subs, ARRAY_SIZE(subs));
	zassert_equal(r.kind, NODE_MQTT_ROUTE_SUB, "255-byte payload");
	r = node_mqtt_route(Z_BASE, t, strlen(t), payload, 256, subs, ARRAY_SIZE(subs));
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "256-byte payload");
	memcpy(payload, "PRESS", 5);
	r = node_mqtt_route(Z_BASE, Z_T_RESTART, strlen(Z_T_RESTART), payload, 256, subs,
			    ARRAY_SIZE(subs));
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP, "too long for a core command too");
}

ZTEST(mqtt_route, test_no_subscriptions_routes_core_only)
{
	struct node_mqtt_route r;

	r = node_mqtt_route(Z_BASE, Z_T_RESTART, strlen(Z_T_RESTART), "PRESS", 5, NULL, 0);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_CORE);
	r = node_mqtt_route(Z_BASE, Z_BASE "/set", strlen(Z_BASE "/set"), "ON", 2, NULL, 0);
	zassert_equal(r.kind, NODE_MQTT_ROUTE_DROP);
}
