/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007 review 1: connect policy. First attempt at once; then back-off 5, 10, 20, 40, 60 s;
 * reset only after a session whose on_connected returned 0 (a TCP connect with failed Discovery
 * keeps backing off); a kick (network up) never brings the gap below 5 s.
 */

#include <errno.h>
#include <zephyr/ztest.h>

#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_conn, NULL, NULL, NULL, NULL, NULL);

ZTEST(mqtt_conn, test_first_attempt_is_immediate)
{
	struct node_mqtt_conn_policy p = {0};
	struct node_mqtt_conn_policy k = {0};

	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 0);
	zassert_equal(node_mqtt_conn_next_delay_ms(&k, true), 0);
}

ZTEST(mqtt_conn, test_failures_back_off_to_60_s)
{
	static const uint32_t want[] = {5000, 10000, 20000, 40000, 60000, 60000};
	struct node_mqtt_conn_policy p = {0};

	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 0);
	for (size_t i = 0; i < ARRAY_SIZE(want); i++) {
		node_mqtt_conn_result(&p, false, -ECONNREFUSED);
		zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), want[i], "attempt %zu", i);
	}
}

ZTEST(mqtt_conn, test_failed_discovery_keeps_backing_off)
{
	struct node_mqtt_conn_policy p = {0};

	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 0);
	node_mqtt_conn_result(&p, true, -ENOSPC);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 5000);
	node_mqtt_conn_result(&p, true, -ENOSPC);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 10000);
	node_mqtt_conn_result(&p, true, -ENOSPC);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 20000);
}

ZTEST(mqtt_conn, test_backoff_resets_only_after_a_good_session)
{
	struct node_mqtt_conn_policy p = {0};

	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 0);
	node_mqtt_conn_result(&p, false, -ETIMEDOUT);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 5000);
	node_mqtt_conn_result(&p, false, -ETIMEDOUT);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 10000);
	node_mqtt_conn_result(&p, false, -ETIMEDOUT);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 20000);
	node_mqtt_conn_result(&p, true, 0); /* session ran, then the broker went away */
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 5000);
	node_mqtt_conn_result(&p, false, -ECONNREFUSED);
	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 10000);
}

ZTEST(mqtt_conn, test_kick_never_shortens_the_gap_below_5_s)
{
	struct node_mqtt_conn_policy p = {0};

	zassert_equal(node_mqtt_conn_next_delay_ms(&p, false), 0);
	for (int i = 0; i < 6; i++) {
		struct node_mqtt_conn_policy kicked, plain;
		uint32_t dk, dp;

		node_mqtt_conn_result(&p, false, -ECONNREFUSED);
		kicked = p;
		plain = p;
		dk = node_mqtt_conn_next_delay_ms(&kicked, true);
		dp = node_mqtt_conn_next_delay_ms(&plain, false);
		zassert_true(dk >= 5000, "failure %d: kicked %u ms", i, dk);
		zassert_true(dk <= dp, "failure %d: kicked %u > plain %u ms", i, dk, dp);
		p = plain;
	}
	node_mqtt_conn_result(&p, true, 0);
	zassert_true(node_mqtt_conn_next_delay_ms(&p, true) >= 5000, "after a session too");
}

/* iot-11, 2026-12-30: a lost network-up event left MQTT offline for 3 h with the link up. */
ZTEST(mqtt_conn, test_link_up_without_the_event_goes_online)
{
	zassert_true(node_mqtt_link_missed(false, true), "event lost, link ready");
	zassert_false(node_mqtt_link_missed(true, true), "the event came: nothing missed");
	zassert_false(node_mqtt_link_missed(false, false), "really offline");
	zassert_false(node_mqtt_link_missed(true, false));
}

ZTEST(mqtt_conn, test_session_ends_after_two_unanswered_pings)
{
	zassert_false(node_mqtt_ping_lost(0));
	zassert_false(node_mqtt_ping_lost(1), "one PINGRESP may still be on its way");
	zassert_true(node_mqtt_ping_lost(2));
	zassert_true(node_mqtt_ping_lost(INT8_MAX));
	zassert_false(node_mqtt_ping_lost(-1));
}
