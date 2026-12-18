/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* BOOT button press classes (zled button.c: debounce 40 ms, short up to 1000 ms, hold 10 s). */

#include <zephyr/ztest.h>
#include <node/button.h>

ZTEST_SUITE(node_button, NULL, NULL, NULL, NULL, NULL);

ZTEST(node_button, test_bounce_under_40_ms_is_ignored)
{
	zassert_equal(node_button_classify(0), NODE_PRESS_NONE);
	zassert_equal(node_button_classify(39), NODE_PRESS_NONE);
}

ZTEST(node_button, test_40_to_1000_ms_is_a_short_press)
{
	zassert_equal(node_button_classify(40), NODE_PRESS_SHORT);
	zassert_equal(node_button_classify(500), NODE_PRESS_SHORT);
	zassert_equal(node_button_classify(1000), NODE_PRESS_SHORT);
}

ZTEST(node_button, test_over_1000_ms_is_long_and_not_short)
{
	zassert_equal(node_button_classify(1001), NODE_PRESS_LONG);
	zassert_equal(node_button_classify(9999), NODE_PRESS_LONG);
	zassert_equal(node_button_classify(UINT32_MAX), NODE_PRESS_LONG);
}

ZTEST(node_button, test_factory_reset_hold_is_10_s)
{
	zassert_equal(NODE_BUTTON_FACTORY_HOLD_MS, 10000);
}
