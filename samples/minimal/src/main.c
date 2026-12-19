/*
 * Smallest Application on the Node core: joins Wi-Fi (or opens Setup mode), keeps time,
 * watches its health, reports diagnostics and serves the Configuration page. Builds into an
 * MCUboot image for the ESP32-C6. With mqtt.conf (CONFIG_NODE_MQTT) it also shows up in Home
 * Assistant with an Identify button and a BOOT button press counter.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <node/mqtt.h>
#include <node/node.h>
#include <node/web.h>

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

/* Status tab: a button that posts act=identify (handled by identify() below). */
void node_app_web_status(struct node_html *out)
{
	node_html_printf(out, "<div class=bt><button form=tk class=b2 name=act value=identify>"
			      "Identify</button></div>");
}

/* 204: the browser stays on the page; nothing is saved. */
static int identify(void)
{
	LOG_INF("identify");
	return 204;
}

NODE_WEB_ACTION_DEFINE(app_identify, "identify", identify);

/* GET /api/ping with the API token: {"pong":true} */
static int ping(const struct node_api_req *req, struct node_html *out, const char **err)
{
	ARG_UNUSED(req);
	ARG_UNUSED(err);
	node_html_printf(out, "{\"pong\":true}");
	return 200;
}

NODE_API_DEFINE(app_ping, "/api/ping", BIT(HTTP_GET), ping);

/* --- Home Assistant (CONFIG_NODE_MQTT; without it these entries are unused) --- */

/* Identify button: HA publishes PRESS on <base>/identify. */
NODE_ENTITY_DEFINE(a10_identify, .component = "button", .suffix = "identify", .name = "Identify",
		   .extra = "\"entity_category\":\"config\",\"device_class\":\"identify\"",
		   .cmd = "identify");

static void on_identify(const char *topic, const char *payload, size_t len)
{
	ARG_UNUSED(topic);
	ARG_UNUSED(len);
	if (strcmp(payload, "PRESS") == 0) {
		LOG_INF("identify (MQTT)");
	}
}

NODE_MQTT_SUB_DEFINE(identify, "identify", on_identify);

/* BOOT button presses since the start: <base>/presses, retained. */
NODE_ENTITY_DEFINE(a20_presses, .component = "sensor", .suffix = "presses",
		   .name = "Button presses", .extra = "\"icon\":\"mdi:gesture-tap-button\"",
		   .state = "presses");

static atomic_t presses;

static int publish_presses(void)
{
	char text[12];

	snprintf(text, sizeof(text), "%ld", (long)atomic_get(&presses));
	return node_mqtt_publish("presses", text, true);
}

NODE_MQTT_PUBLISHER_DEFINE(presses_pub, publish_presses);

/* BOOT button short press (system workqueue): count it, the MQTT thread publishes. */
void node_app_button_short(void)
{
	atomic_inc(&presses);
	node_mqtt_dirty(&presses_pub);
}

int main(void)
{
	node_init();
	/* Application inits go here: settings are loaded, Wi-Fi is not up yet. */
	node_start();
	return 0;
}
