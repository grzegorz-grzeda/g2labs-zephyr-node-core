/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Reboot preparation: the Application saves first (water-meter), then MQTT says it is going
 * down, then the reason is stored for the next boot. The hooks below override the module's
 * weak defaults and record the order.
 */

#include <string.h>
#include <zephyr/ztest.h>
#include <node/node.h>
#include "node_internal.h"

static char calls[64];
static const char *why_now;
static bool reason_early;

static void record(const char *what)
{
	const char *r = node_last_reboot_reason();

	if (r != NULL && why_now != NULL && strcmp(r, why_now) == 0) {
		reason_early = true;
	}
	strncat(calls, what, sizeof(calls) - strlen(calls) - 1);
}

void node_app_pre_reboot(void)
{
	record("app;");
}

void node_mqtt_going_down(void)
{
	record("mqtt;");
}

static void reset(void *fixture)
{
	ARG_UNUSED(fixture);
	calls[0] = '\0';
	reason_early = false;
	why_now = NULL;
}

ZTEST_SUITE(node_reboot, NULL, NULL, reset, NULL, NULL);

ZTEST(node_reboot, test_app_hook_runs_before_mqtt_going_down)
{
	why_now = "factory reset";
	node_reboot_prepare(why_now);
	zassert_str_equal(calls, "app;mqtt;");
}

ZTEST(node_reboot, test_reason_is_stored_after_the_hooks)
{
	why_now = "new image downloaded";
	node_reboot_prepare(why_now);
	zassert_false(reason_early, "reason stored before the hooks ran");
	zassert_not_null(node_last_reboot_reason());
	zassert_str_equal(node_last_reboot_reason(), "new image downloaded");
}

ZTEST(node_reboot, test_latest_reason_wins)
{
	node_reboot_prepare("setup mode timed out");
	node_reboot_prepare("factory reset");
	zassert_not_null(node_last_reboot_reason());
	zassert_str_equal(node_last_reboot_reason(), "factory reset");
}

/* The stored reason has a fixed size: a long one is cut, terminated, never overruns. */
ZTEST(node_reboot, test_long_reason_is_truncated_to_a_terminated_prefix)
{
	static const char longwhy[] =
		"restart requested from the configuration page after changing many settings "
		"at once, which is a long reason text that no fixed no-init buffer will hold";
	const char *r;

	node_reboot_prepare(longwhy);
	r = node_last_reboot_reason();
	zassert_not_null(r);
	zassert_true(strlen(r) >= 15 && strlen(r) < strlen(longwhy), "len %zu", strlen(r));
	zassert_mem_equal(r, longwhy, strlen(r));
}

/* Factory reset erased the settings raw: the Application must not write them again. */
ZTEST(node_reboot, test_factory_reset_path_skips_the_application_hook)
{
	why_now = "factory reset";
	node_reboot_prepare_ex(why_now, false);
	zassert_str_equal(calls, "mqtt;");
	zassert_not_null(node_last_reboot_reason());
	zassert_str_equal(node_last_reboot_reason(), "factory reset");
}

ZTEST(node_reboot, test_prepare_ex_with_app_hook_runs_both_in_order)
{
	why_now = "new image downloaded";
	node_reboot_prepare_ex(why_now, true);
	zassert_str_equal(calls, "app;mqtt;");
	zassert_false(reason_early, "reason stored before the hooks ran");
	zassert_not_null(node_last_reboot_reason());
	zassert_str_equal(node_last_reboot_reason(), "new image downloaded");
}

ZTEST(node_reboot, test_cleared_reason_reads_as_none)
{
	node_reboot_prepare("setup mode timed out");
	zassert_not_null(node_last_reboot_reason());
	node_reboot_reason_clear();
	zassert_is_null(node_last_reboot_reason());
}
