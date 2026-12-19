/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007 review 1: the Discovery plan of one connection (design-0007 "On connect"):
 * entities, hooks, update, restart, 6 diagnostic sensors (CONFIG_NODE_DIAG), then online,
 * diagnostics (CONFIG_NODE_DIAG), version and the publishers. Exactly one step carries the full
 * device block: the flagged entity, else the hook that asks for it, else the update entity.
 */

#include <zephyr/ztest.h>

#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_plan, NULL, NULL, NULL, NULL, NULL);

#define STEPS_MAX 64

struct plan {
	struct node_mqtt_plan_step s[STEPS_MAX];
	size_t n;
};

static void make(const struct node_mqtt_plan_in *in, struct plan *p)
{
	p->n = node_mqtt_disc_plan(in, p->s, STEPS_MAX);
	zassert_true(p->n <= STEPS_MAX, "%zu steps", p->n);
}

static size_t count(const struct plan *p, enum node_mqtt_step_kind k)
{
	size_t c = 0;

	for (size_t i = 0; i < p->n; i++) {
		c += p->s[i].kind == k;
	}
	return c;
}

static size_t fulls(const struct plan *p)
{
	size_t c = 0;

	for (size_t i = 0; i < p->n; i++) {
		c += p->s[i].full;
	}
	return c;
}

static const struct node_mqtt_step_want {
	enum node_mqtt_step_kind kind;
	int index;
} order_want[] = {
	{NODE_MQTT_STEP_ENTITY, 0},      {NODE_MQTT_STEP_ENTITY, 1},
	{NODE_MQTT_STEP_HOOK, 0},        {NODE_MQTT_STEP_UPDATE, 0},
	{NODE_MQTT_STEP_RESTART, 0},     {NODE_MQTT_STEP_DIAG_SENSOR, 0},
	{NODE_MQTT_STEP_DIAG_SENSOR, 1}, {NODE_MQTT_STEP_DIAG_SENSOR, 2},
	{NODE_MQTT_STEP_DIAG_SENSOR, 3}, {NODE_MQTT_STEP_DIAG_SENSOR, 4},
	{NODE_MQTT_STEP_DIAG_SENSOR, 5}, {NODE_MQTT_STEP_ONLINE, 0},
	{NODE_MQTT_STEP_DIAG, 0},        {NODE_MQTT_STEP_VERSION, 0},
	{NODE_MQTT_STEP_PUBLISHER, 0},   {NODE_MQTT_STEP_PUBLISHER, 1},
	{NODE_MQTT_STEP_PUBLISHER, 2},
};

ZTEST(mqtt_plan, test_steps_in_connect_order)
{
	const struct node_mqtt_plan_in in = {
		.entities = 2, .full_entity = 1, .hooks = 1, .full_hook = -1,
		.fota_http = true, .diag = true, .publishers = 3,
	};
	struct plan p;

	make(&in, &p);
	zassert_equal(p.n, ARRAY_SIZE(order_want), "%zu steps", p.n);
	for (size_t i = 0; i < ARRAY_SIZE(order_want); i++) {
		zassert_equal(p.s[i].kind, order_want[i].kind, "step %zu: kind %d", i, p.s[i].kind);
		zassert_equal(p.s[i].index, order_want[i].index, "step %zu: index %d", i,
			      p.s[i].index);
	}
	zassert_true(p.s[1].full, "the flagged entity carries the full block");
}

ZTEST(mqtt_plan, test_plan_never_writes_past_max)
{
	const struct node_mqtt_plan_in in = {
		.entities = 2, .full_entity = -1, .hooks = 1, .full_hook = -1,
		.fota_http = true, .diag = true, .publishers = 3,
	};
	struct node_mqtt_plan_step s[4 + 1];

	s[4].kind = (enum node_mqtt_step_kind)0x5a;
	zassert_equal(node_mqtt_disc_plan(&in, s, 4), ARRAY_SIZE(order_want),
		      "returns the whole plan's length");
	zassert_equal(s[4].kind, (enum node_mqtt_step_kind)0x5a, "wrote past max");
}

ZTEST(mqtt_plan, test_exactly_one_full_device_block_in_every_combination)
{
	for (size_t ents = 0; ents <= 3; ents++) {
		for (int fe = -1; fe < (int)ents; fe++) {
			for (size_t hooks = 0; hooks <= 2; hooks++) {
				for (int fh = -1; fh < (int)hooks; fh++) {
					for (int f = 0; f < 4; f++) {
						struct node_mqtt_plan_in in = {
							.entities = ents, .full_entity = fe,
							.hooks = hooks, .full_hook = fh,
							.fota_http = f & 1, .diag = f & 2,
							.publishers = 1,
						};
						struct plan p;

						make(&in, &p);
						zassert_equal(fulls(&p), 1,
							      "ents %zu fe %d hooks %zu fh %d f %d: %zu",
							      ents, fe, hooks, fh, f, fulls(&p));
					}
				}
			}
		}
	}
}

static int full_step(const struct plan *p, enum node_mqtt_step_kind *kind)
{
	for (size_t i = 0; i < p->n; i++) {
		if (p->s[i].full) {
			*kind = p->s[i].kind;
			return p->s[i].index;
		}
	}
	return -2;
}

ZTEST(mqtt_plan, test_full_block_goes_entity_then_hook_then_update)
{
	struct node_mqtt_plan_in in = {
		.entities = 3, .full_entity = 2, .hooks = 2, .full_hook = 1,
		.fota_http = true, .diag = true,
	};
	enum node_mqtt_step_kind k = NODE_MQTT_STEP_ONLINE;
	struct plan p;

	make(&in, &p);
	zassert_equal(full_step(&p, &k), 2);
	zassert_equal(k, NODE_MQTT_STEP_ENTITY);

	in.full_entity = -1;
	make(&in, &p);
	zassert_equal(full_step(&p, &k), 1);
	zassert_equal(k, NODE_MQTT_STEP_HOOK);

	in.full_hook = -1;
	make(&in, &p);
	zassert_equal(full_step(&p, &k), 0);
	zassert_equal(k, NODE_MQTT_STEP_UPDATE);
}

ZTEST(mqtt_plan, test_update_installs_only_with_fota_http)
{
	struct node_mqtt_plan_in in = {.full_entity = -1, .full_hook = -1, .fota_http = true};
	struct plan p;
	size_t i;

	make(&in, &p);
	for (i = 0; i < p.n && p.s[i].kind != NODE_MQTT_STEP_UPDATE; i++) {
	}
	zassert_true(i < p.n, "an update step");
	zassert_true(p.s[i].install);

	in.fota_http = false;
	make(&in, &p);
	for (i = 0; i < p.n && p.s[i].kind != NODE_MQTT_STEP_UPDATE; i++) {
	}
	zassert_true(i < p.n, "the update entity stays without FOTA HTTP");
	zassert_false(p.s[i].install);
}

ZTEST(mqtt_plan, test_no_diag_sensors_or_diag_publish_without_diag)
{
	struct node_mqtt_plan_in in = {
		.entities = 1, .full_entity = -1, .full_hook = -1, .fota_http = true,
		.diag = true, .publishers = 1,
	};
	struct plan p;

	make(&in, &p);
	zassert_equal(count(&p, NODE_MQTT_STEP_DIAG_SENSOR), 6);
	zassert_equal(count(&p, NODE_MQTT_STEP_DIAG), 1);

	in.diag = false;
	make(&in, &p);
	zassert_equal(count(&p, NODE_MQTT_STEP_DIAG_SENSOR), 0);
	zassert_equal(count(&p, NODE_MQTT_STEP_DIAG), 0);
	zassert_equal(count(&p, NODE_MQTT_STEP_UPDATE), 1);
	zassert_equal(count(&p, NODE_MQTT_STEP_RESTART), 1);
	zassert_equal(count(&p, NODE_MQTT_STEP_ONLINE), 1);
	zassert_equal(count(&p, NODE_MQTT_STEP_VERSION), 1);
	zassert_equal(count(&p, NODE_MQTT_STEP_PUBLISHER), 1);
	zassert_equal(p.n, 6, "entity, update, restart, online, version, publisher");
}
