/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Wi-Fi auto-connect decisions, as zled's wifi.c takes them. */

#include <zephyr/ztest.h>
#include <node/wifi.h>

ZTEST_SUITE(node_wifi, NULL, NULL, NULL, NULL, NULL);

ZTEST(node_wifi, test_no_stored_network_opens_setup_mode)
{
	zassert_equal(node_wifi_next(false, NODE_WIFI_EV_ATTEMPT), NODE_WIFI_PROVISION);
}

ZTEST(node_wifi, test_stored_network_is_connected_on_attempt)
{
	zassert_equal(node_wifi_next(true, NODE_WIFI_EV_ATTEMPT), NODE_WIFI_CONNECT);
}

ZTEST(node_wifi, test_failures_and_disconnects_retry_later)
{
	zassert_equal(node_wifi_next(true, NODE_WIFI_EV_REQUEST_FAILED), NODE_WIFI_RETRY_LATER);
	zassert_equal(node_wifi_next(true, NODE_WIFI_EV_CONNECT_FAILED), NODE_WIFI_RETRY_LATER);
	zassert_equal(node_wifi_next(true, NODE_WIFI_EV_DISCONNECTED), NODE_WIFI_RETRY_LATER);
}

/* zled retries even if the network was forgotten meanwhile; the next attempt opens Setup mode. */
ZTEST(node_wifi, test_disconnect_after_forgetting_the_network_still_retries)
{
	zassert_equal(node_wifi_next(false, NODE_WIFI_EV_DISCONNECTED), NODE_WIFI_RETRY_LATER);
}

ZTEST(node_wifi, test_connected_needs_no_action)
{
	zassert_equal(node_wifi_next(true, NODE_WIFI_EV_CONNECTED), NODE_WIFI_NONE);
}

ZTEST(node_wifi, test_retry_delay_is_10_s)
{
	zassert_equal(NODE_WIFI_RETRY_MS, 10000);
}

ZTEST(node_wifi, test_unknown_event_does_nothing)
{
	zassert_equal(node_wifi_next(true, (enum node_wifi_event)99), NODE_WIFI_NONE);
}
