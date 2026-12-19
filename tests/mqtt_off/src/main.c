/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007 ("CONFIG_NODE_MQTT turns all of it off"): an Application written against
 * <node/mqtt.h> still builds and links when the Application turns MQTT off. Build only.
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/iterable_sections.h>
#include <node/mqtt.h>
#include <node/node.h>

NODE_ENTITY_DEFINE(a_total, .component = "sensor", .suffix = "total", .name = "Total",
		   .state = "meter", .value_template = "{{ value_json.total }}",
		   .full_device = true);

static const struct node_entity relay_auto = {
	.component = "number",
	.suffix = "relay1_auto",
	.name = "Relay 1 auto-off",
	.extra = "\"min\":0,\"max\":86400",
	.cmd = "relay/1/auto/set",
	.state = "relay/1/auto",
};

static int light_discovery(struct node_mqtt_disc *d)
{
	const char *dev = node_mqtt_disc_device(d, true);
	int rc;

	/* zled builds its light's raw payload from these two */
	if (node_mqtt_disc_base(d)[0] == '\0' || node_mqtt_disc_uid(d)[0] == '\0') {
		return -ENOTSUP;
	}
	rc = node_mqtt_disc_publish(d, "light", "", dev);

	return rc < 0 ? rc : node_mqtt_disc_entity(d, &relay_auto);
}

NODE_MQTT_DISCOVERY_DEFINE(a_light, light_discovery);

static void on_auto_set(const char *topic_suffix, const char *payload, size_t len)
{
	int32_t secs;

	if (node_mqtt_number(payload, len, &secs) == 0) {
		(void)node_mqtt_publish(topic_suffix, payload, true);
	}
}

NODE_MQTT_SUB_DEFINE(a_auto, "relay/+/auto/set", on_auto_set);

static int publish_state(void)
{
	return node_mqtt_publish("state", "{}", true);
}

NODE_MQTT_PUBLISHER_DEFINE(a_state, publish_state);

/*
 * native_sim's final link drops what nothing reaches, unresolved symbols included: reach the
 * hooks and handlers from main (never run, build only) so a missing definition fails the link.
 */
static volatile bool reach;

int main(void)
{
	if (reach) {
		STRUCT_SECTION_FOREACH(node_mqtt_discovery, h) {
			struct node_mqtt_disc d = {0};

			(void)h->fn(&d);
		}
		STRUCT_SECTION_FOREACH(node_mqtt_sub, s) {
			s->handler("relay/1/auto/set", "300", 3);
		}
		STRUCT_SECTION_FOREACH(node_mqtt_publisher, p) {
			(void)p->fn();
		}
	}
	node_init();
	node_mqtt_dirty(&a_state);
	return node_start();
}
