/*
 * Smallest Application on the Node core: joins Wi-Fi (or opens Setup mode), keeps time,
 * watches its health, reports diagnostics and serves the Configuration page. Builds into an
 * MCUboot image for the ESP32-C6.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/logging/log.h>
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

int main(void)
{
	node_init();
	/* Application inits go here: settings are loaded, Wi-Fi is not up yet. */
	node_start();
	return 0;
}
