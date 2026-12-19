/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007: base topic, client id and topic builders (zled mqtt_ha.c:641, :794-803). Goldens:
 * see goldens.h (origin formats; broker captures are on-device checks in ISSUE-0009).
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>

#include "goldens.h"
#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_topics, NULL, NULL, NULL, NULL, NULL);

ZTEST(mqtt_topics, test_base_is_prefix_slash_device_id)
{
	char buf[64];

	zassert_equal(node_mqtt_fmt_base(buf, sizeof(buf), "zled", G_ID), strlen(Z_BASE));
	zassert_str_equal(buf, Z_BASE);
	zassert_equal(node_mqtt_fmt_base(buf, sizeof(buf), "wmeter", G_ID),
		      strlen("wmeter/" G_ID));
	zassert_str_equal(buf, "wmeter/404cca57c89c");
}

ZTEST(mqtt_topics, test_client_id_is_host_prefix_dash_device_id)
{
	char buf[32];

	zassert_equal(node_mqtt_fmt_client_id(buf, sizeof(buf), "zled", G_ID),
		      strlen(Z_CLIENT_ID));
	zassert_str_equal(buf, Z_CLIENT_ID);
	zassert_true(node_mqtt_fmt_client_id(buf, sizeof(buf), "wmeter", G_ID) > 0);
	zassert_str_equal(buf, "wmeter-404cca57c89c");
}

ZTEST(mqtt_topics, test_core_subscription_topics_under_base)
{
	char buf[96];

	zassert_true(node_mqtt_fmt_topic(buf, sizeof(buf), Z_BASE, "restart") > 0);
	zassert_str_equal(buf, Z_T_RESTART);
	zassert_true(node_mqtt_fmt_topic(buf, sizeof(buf), Z_BASE, "update/install") > 0);
	zassert_str_equal(buf, Z_T_INSTALL);
	zassert_true(node_mqtt_fmt_topic(buf, sizeof(buf), Z_BASE, "status") > 0);
	zassert_str_equal(buf, "zled/404cca57c89c/status");
}

ZTEST(mqtt_topics, test_topic_that_does_not_fit_is_an_error_and_empty)
{
	char buf[sizeof(Z_BASE) - 1]; /* one byte short for the NUL */

	zassert_equal(node_mqtt_fmt_base(buf, sizeof(buf), "zled", G_ID), -ENOSPC);
	zassert_str_equal(buf, "");
	zassert_equal(node_mqtt_fmt_client_id(buf, 8, "zled", G_ID), -ENOSPC);
	zassert_str_equal(buf, "");
	zassert_equal(node_mqtt_fmt_topic(buf, sizeof(buf), Z_BASE, "restart"), -ENOSPC);
	zassert_str_equal(buf, "");
}
