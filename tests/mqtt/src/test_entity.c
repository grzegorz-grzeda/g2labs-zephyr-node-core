/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007: Discovery from Entity descriptors reproduces water-meter's publish_entity()
 * (mqtt_ha.c:134-152) and zled's hand-written entities byte for byte, and places the full device
 * block on exactly one entity. Goldens: goldens.h (origin formats; broker captures in ISSUE-0009).
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/mqtt.h>

#include "goldens.h"
#include "names.h"
#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_entity, NULL, NULL, NULL, NULL, NULL);

static char topic[NODE_MQTT_TOPIC_MAX];
static char json[1152];

/* water-meter mqtt_ha.c:159-162 */
static const struct node_entity w_total = {
	.component = "sensor",
	.suffix = "total",
	.name = "Water total",
	.extra = "\"device_class\":\"water\",\"unit_of_measurement\":\"m³\","
		 "\"state_class\":\"total_increasing\",\"suggested_display_precision\":4",
	.state = "meter",
	.value_template = "{{ value_json.total }}",
	.full_device = true,
};

/* water-meter mqtt_ha.c:168-171: the template is part of extra (before state_topic) */
static const struct node_entity w_flowing = {
	.component = "binary_sensor",
	.suffix = "flowing",
	.name = "Water running",
	.extra = "\"icon\":\"mdi:water\","
		 "\"value_template\":\"{{ 'ON' if value_json.flowing else 'OFF' }}\"",
	.state = "meter",
};

/* water-meter mqtt_ha.c:184-190 */
static const struct node_entity w_reading = {
	.component = "number",
	.suffix = "reading",
	.name = "Set reading",
	.extra = "\"entity_category\":\"config\",\"icon\":\"mdi:counter\",\"mode\":\"box\","
		 "\"min\":0,\"max\":99999999,\"step\":0.0001,\"unit_of_measurement\":\"m³\"",
	.cmd = "total/set",
	.state = "meter",
	.value_template = "{{ value_json.total }}",
};

/* water-meter mqtt_ha.c:198-203 */
static const struct node_entity w_min_amp = {
	.component = "number",
	.suffix = "min_amp",
	.name = "Minimum swing",
	.extra = "\"entity_category\":\"config\",\"icon\":\"mdi:sine-wave\",\"mode\":\"box\","
		 "\"min\":0,\"max\":20000,\"step\":1",
	.cmd = "min_amp/set",
	.state = "settings",
	.value_template = "{{ value_json.min_amp }}",
};

/* zled mqtt_ha.c:239-252, relay 1 */
static const struct node_entity z_relay1_auto = {
	.component = "number",
	.suffix = "relay1_auto",
	.name = "Relay 1 auto-off",
	.extra = "\"entity_category\":\"config\",\"icon\":\"mdi:timer-outline\","
		 "\"min\":0,\"max\":86400,\"step\":1,\"mode\":\"box\","
		 "\"unit_of_measurement\":\"s\",\"device_class\":\"duration\"",
	.cmd = "relay/1/auto/set",
	.state = "relay/1/auto",
};

static void check(const struct node_mqtt_names *n, const struct node_entity *e, bool full,
		  const char *want_topic, const char *want_json)
{
	int rc = node_mqtt_fmt_entity(n, e, full, topic, sizeof(topic), json, sizeof(json));

	zassert_equal(rc, (int)strlen(want_json), "%s: rc %d", e->suffix, rc);
	zassert_str_equal(topic, want_topic, "%s", e->suffix);
	zassert_str_equal(json, want_json, "%s", e->suffix);
}

ZTEST(mqtt_entity, test_sensor_with_value_template_and_full_device_matches_water_meter)
{
	check(&wmeter_names, &w_total, true, W_TOTAL_TOPIC, W_TOTAL_JSON);
}

ZTEST(mqtt_entity, test_binary_sensor_matches_water_meter)
{
	check(&wmeter_names, &w_flowing, false, W_FLOWING_TOPIC, W_FLOWING_JSON);
}

ZTEST(mqtt_entity, test_number_with_command_topic_matches_water_meter)
{
	check(&wmeter_names, &w_reading, false, W_READING_TOPIC, W_READING_JSON);
	check(&wmeter_names, &w_min_amp, false, W_MIN_AMP_TOPIC, W_MIN_AMP_JSON);
}

ZTEST(mqtt_entity, test_number_without_value_template_matches_zled_relay_auto)
{
	check(&zled_names, &z_relay1_auto, false, Z_RELAY1_AUTO_TOPIC, Z_RELAY1_AUTO_JSON);
}

ZTEST(mqtt_entity, test_empty_suffix_gives_object_id_and_unique_id_without_suffix)
{
	static const struct node_entity light = {
		.component = "light",
		.suffix = "",
		.name = "Light",
		.extra = "\"schema\":\"json\"",
		.cmd = "set",
		.state = "state",
	};
	/* Layout of the descriptor format with zled's light topic (mqtt_ha.c:816) and id (:147). */
	static const char want[] =
		"{\"name\":\"Light\",\"unique_id\":\"zled_404cca57c89c\",\"schema\":\"json\","
		"\"command_topic\":\"zled/404cca57c89c/set\",\"state_topic\":"
		"\"zled/404cca57c89c/state\",\"availability_topic\":\"zled/404cca57c89c/status\","
		"\"device\":" Z_DEVICE_FULL "}";

	check(&zled_names, &light, true, Z_LIGHT_TOPIC, want);
}

ZTEST(mqtt_entity, test_entity_without_extra_or_state_leaves_them_out)
{
	/* A button: command only, no extra (NULL), no state topic. */
	static const struct node_entity identify = {
		.component = "button",
		.suffix = "identify",
		.name = "Identify",
		.cmd = "identify",
	};
	static const char want[] =
		"{\"name\":\"Identify\",\"unique_id\":\"zled_404cca57c89c_identify\","
		"\"command_topic\":\"zled/404cca57c89c/identify\",\"availability_topic\":"
		"\"zled/404cca57c89c/status\",\"device\":" Z_DEVICE_SHORT "}";

	check(&zled_names, &identify, false,
	      "homeassistant/button/zled_404cca57c89c_identify/config", want);
}

ZTEST(mqtt_entity, test_entity_that_does_not_fit_is_an_error_never_partial)
{
	char small[64];

	zassert_true(node_mqtt_fmt_entity(&wmeter_names, &w_total, true, topic, sizeof(topic),
					  json, sizeof(json)) > 0, "the full buffer works");
	zassert_equal(node_mqtt_fmt_entity(&wmeter_names, &w_total, true, topic, sizeof(topic),
					   small, sizeof(small)),
		      -ENOSPC);
	zassert_str_equal(small, "");
	zassert_str_equal(topic, "");
}

/* ---- full device placement ---- */

ZTEST(mqtt_entity, test_full_device_goes_to_first_flagged_entity)
{
	const struct node_entity ents[] = {w_flowing, w_total, w_reading, w_total};

	zassert_equal(node_mqtt_full_device_index(ents, ARRAY_SIZE(ents)), 1);
}

ZTEST(mqtt_entity, test_full_device_goes_to_update_entity_when_none_flagged)
{
	const struct node_entity ents[] = {w_flowing, w_reading, z_relay1_auto};

	zassert_equal(node_mqtt_full_device_index(ents, ARRAY_SIZE(ents)), -1);
	zassert_equal(node_mqtt_full_device_index(NULL, 0), -1);
	/* sanity: a flagged first entity is found, so -1 above is a real answer */
	zassert_equal(node_mqtt_full_device_index(&w_total, 1), 0);
}

/* ---- node_mqtt_disc_entity: a hook reusing the generator (fake publish) ---- */

static char pub_topic[NODE_MQTT_TOPIC_MAX];
static char pub_json[1152];
static int pubs;

static int fake_publish(struct node_mqtt_disc *d, const char *t, const char *j)
{
	ARG_UNUSED(d);
	pubs++;
	strncpy(pub_topic, t, sizeof(pub_topic) - 1);
	strncpy(pub_json, j, sizeof(pub_json) - 1);
	return 0;
}

static char hook_buf[1152];

static struct node_mqtt_disc hook_ctx(const struct node_mqtt_names *n, bool full_taken)
{
	memset(pub_topic, 0, sizeof(pub_topic));
	memset(pub_json, 0, sizeof(pub_json));
	pubs = 0;
	return (struct node_mqtt_disc){.buf = hook_buf, .len = sizeof(hook_buf),
				       .full_taken = full_taken, .names = n,
				       .publish = fake_publish};
}

ZTEST(mqtt_entity, test_hook_publishes_descriptor_like_the_generator)
{
	struct node_mqtt_disc d = hook_ctx(&wmeter_names, false);

	zassert_ok(node_mqtt_disc_entity(&d, &w_reading));
	zassert_equal(pubs, 1);
	zassert_str_equal(pub_topic, W_READING_TOPIC);
	zassert_str_equal(pub_json, W_READING_JSON);
	zassert_false(d.full_taken, "a short entity takes no full block");
}

ZTEST(mqtt_entity, test_hook_entity_takes_the_full_block_once)
{
	struct node_mqtt_disc d = hook_ctx(&wmeter_names, false);

	zassert_ok(node_mqtt_disc_entity(&d, &w_total));
	zassert_str_equal(pub_topic, W_TOTAL_TOPIC);
	zassert_str_equal(pub_json, W_TOTAL_JSON);
	zassert_true(d.full_taken);
	/* again: the block is taken, so the same descriptor gets the short device */
	zassert_ok(node_mqtt_disc_entity(&d, &w_total));
	zassert_equal(node_mqtt_fmt_entity(&wmeter_names, &w_total, false, topic, sizeof(topic),
					   json, sizeof(json)) > 0, true);
	zassert_str_equal(pub_json, json);
	zassert_not_null(strstr(pub_json, "\"device\":" W_DEVICE_SHORT "}"));
}

ZTEST(mqtt_entity, test_hook_entity_short_when_an_entity_has_the_full_block)
{
	struct node_mqtt_disc d = hook_ctx(&wmeter_names, true);

	zassert_ok(node_mqtt_disc_entity(&d, &w_total));
	zassert_equal(pubs, 1);
	zassert_str_equal(pub_topic, W_TOTAL_TOPIC);
	zassert_not_null(strstr(pub_json, "\"device\":" W_DEVICE_SHORT "}"));
}

/* ---- raw hook helpers: zled's light from node_mqtt_disc_base/uid (ISSUE-0009 gap) ---- */

ZTEST(mqtt_entity, test_disc_base_and_uid_come_from_the_names)
{
	struct node_mqtt_disc d = hook_ctx(&zled_names, false);

	zassert_str_equal(node_mqtt_disc_base(&d), Z_BASE);
	zassert_str_equal(node_mqtt_disc_uid(&d), "zled_" G_ID);
	d = hook_ctx(&wmeter_names, false);
	zassert_str_equal(node_mqtt_disc_base(&d), "wmeter/" G_ID);
	zassert_str_equal(node_mqtt_disc_uid(&d), "wmeter_" G_ID);
}

ZTEST(mqtt_entity, test_disc_base_and_uid_are_empty_without_a_client)
{
	struct node_mqtt_disc d = {0};

	zassert_not_null(node_mqtt_disc_base(&d));
	zassert_str_equal(node_mqtt_disc_base(&d), "");
	zassert_str_equal(node_mqtt_disc_uid(&d), "");
}

/* zled's light hook as the migrated Application writes it (mqtt_ha.c:146-154 layout). */
static int zled_light_hook(struct node_mqtt_disc *d)
{
	const char *base = node_mqtt_disc_base(d);
	const char *uid = node_mqtt_disc_uid(d);
	int n = snprintf(d->buf, d->len,
			 "{\"name\":null,\"unique_id\":\"%s\",\"schema\":\"json\","
			 "\"command_topic\":\"%s/set\",\"state_topic\":\"%s/state\","
			 "\"availability_topic\":\"%s/status\",\"brightness\":true,"
			 "\"supported_color_modes\":[\"rgb\"],"
			 "\"effect\":true,\"effect_list\":[%s],\"device\":%s}",
			 uid, base, base, base, Z_LIGHT_EFFECTS, node_mqtt_disc_device(d, true));

	if (n < 0 || (size_t)n >= d->len) {
		return -ENOSPC;
	}
	return node_mqtt_disc_publish(d, "light", "", d->buf);
}

ZTEST(mqtt_entity, test_raw_hook_reproduces_the_zled_light)
{
	struct node_mqtt_disc d = hook_ctx(&zled_names, false);

	zassert_ok(zled_light_hook(&d));
	zassert_equal(pubs, 1);
	zassert_str_equal(pub_topic, Z_LIGHT_TOPIC);
	zassert_str_equal(pub_json, Z_LIGHT_JSON);
	zassert_true(d.full_taken);
}
