/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007: session-level pure parts: the version JSON (zled mqtt_ha.c:409-414), the reconnect
 * back-off (design-0007; zled had a fixed 5 s) and image confirmation on the first broker
 * connection (zled ADR-0004, ISSUE-0005 node_confirm_due). The call into node_health_image_ok()
 * and the broker side are on-device checks (ISSUE-0009).
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>

#include "goldens.h"
#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_session, NULL, NULL, NULL, NULL, NULL);

/* ---- version ---- */

ZTEST(mqtt_session, test_version_idle)
{
	char buf[128];

	zassert_equal(node_mqtt_fmt_version(buf, sizeof(buf), G_APP_VER, -1),
		      strlen(Z_VERSION_IDLE));
	zassert_str_equal(buf, Z_VERSION_IDLE);
}

ZTEST(mqtt_session, test_version_in_progress_with_percentage)
{
	char buf[128];

	zassert_equal(node_mqtt_fmt_version(buf, sizeof(buf), G_APP_VER, 42),
		      strlen(Z_VERSION_42));
	zassert_str_equal(buf, Z_VERSION_42);
	zassert_true(node_mqtt_fmt_version(buf, sizeof(buf), G_APP_VER, 0) > 0);
	zassert_str_equal(buf, Z_VERSION_0, "0 %% is in progress, not idle");
}

/* ---- back-off ---- */

ZTEST(mqtt_session, test_backoff_doubles_from_5_to_a_60_s_cap)
{
	static const uint32_t want[] = {5, 10, 20, 40, 60, 60, 60};
	struct node_mqtt_backoff b = {0};

	for (size_t i = 0; i < ARRAY_SIZE(want); i++) {
		uint32_t got = node_mqtt_backoff_next(&b);

		zassert_equal(got, want[i], "attempt %zu: %u s", i, got);
	}
}

ZTEST(mqtt_session, test_backoff_restarts_at_5_s_after_a_connect)
{
	struct node_mqtt_backoff b = {0};

	for (int i = 0; i < 4; i++) {
		(void)node_mqtt_backoff_next(&b);
	}
	node_mqtt_backoff_reset(&b);
	zassert_equal(node_mqtt_backoff_next(&b), 5);
	zassert_equal(node_mqtt_backoff_next(&b), 10);
}

/* ---- image confirmation ---- */

ZTEST(mqtt_session, test_image_confirmed_after_a_successful_connect)
{
	zassert_true(node_mqtt_confirm_now(0));
}

ZTEST(mqtt_session, test_image_not_confirmed_when_the_session_failed)
{
	zassert_true(node_mqtt_confirm_now(0), "positive case first");
	zassert_false(node_mqtt_confirm_now(-ENOTCONN));
	zassert_false(node_mqtt_confirm_now(-EIO));
}
