/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Settings over SMP (ISSUE-0006) with the Configuration page built in: the Access Fields
 * (admin password, API token) and the MQTT password are never writable over SMP.
 */

#include <stddef.h>
#include <stdio.h>
#include <zephyr/ztest.h>
#include <node/config.h>

#include "node_smp_settings.h"

ZTEST_SUITE(web_smp, NULL, NULL, NULL, NULL, NULL);

ZTEST(web_smp, test_access_secrets_are_not_writable_over_smp)
{
	static const char *const keys[] = {"admin", "api_token", "pass"};
	char name[24];

	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		const struct node_field *f = node_field_find(keys[i]);
		const char *err = NULL;
		int rc;

		zassert_not_null(f, "%s not registered", keys[i]);
		zassert_false(f->flags & NODE_FF_SMP_WRITABLE, "%s flagged writable", keys[i]);
		snprintf(name, sizeof(name), "app/%s", keys[i]);
		rc = node_smp_settings_decide(NODE_SMP_OP_WRITE, name, "0123456789", 10, &err);
		zassert_equal(rc, NODE_SMP_DENY, "%s: not refused (%d)", name, rc);
		zassert_not_null(err);
		zassert_str_equal(err, "not writable over SMP", "%s", name);
	}
}
