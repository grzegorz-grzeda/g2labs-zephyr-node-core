/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Configuration page on port 80 (ported from zled's web.c): every Field plus the Wi-Fi network.
 * In Setup mode it is open on the setup AP and is the captive portal; on the home network it
 * needs the admin password (HTTP Basic, user "admin") and stays off until one is set. Passwords
 * are write-only: an empty field keeps the stored value. Saving validates everything first,
 * stores every Field through node_config_set() (so on_change hooks run), then the Wi-Fi network,
 * then restarts after 2 s.
 *
 * Application routes (NODE_API_DEFINE) need the API token (Authorization: Bearer), made on the
 * Access tab and shown once; without one the API is off. The rendering, checks and access
 * decisions are the pure functions of node_web_page.c.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/wifi.h>
#include <zephyr/net/wifi_credentials.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/random/random.h>
#include <zephyr/shell/shell.h>
#include <node/config.h>
#include <node/diag.h>
#include <node/id.h>
#include <node/node.h>
#include <node/web.h>
#include <node/wifi.h>

#include "form.h"
#include "node_internal.h"
#include "node_web.h"

#if __has_include(<zephyr/app_version.h>)
#include <zephyr/app_version.h>
#define APP_VERSION_TEXT APP_VERSION_STRING
#else
#define APP_VERSION_TEXT ""
#endif

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

#define PASS_MIN     8
#define BODY_MAX     2048
/* Longest wait for a scan asked for on the page. */
#define SCAN_WAIT_S  8
#define AP_URL       "http://192.168.4.1/"
#define HOST_MAX     48
#define ADMIN_MAX    64 /* admin Field storage */
#define TOKEN_MAX    33 /* api_token Field storage */

/*
 * Per-boot token in the form: another site cannot read it, so it cannot post a working form with
 * the browser's stored login (CSRF).
 */
static char csrf[33];
/* Random per boot, served open at /alive: the saved page sees the restart end. */
static char boot_id[17];

static struct node_web_backoff page_backoff, api_backoff;

/*
 * One buffer for every page and API reply; during a save it holds the save plan first. Used by
 * the HTTP server thread only, which sends a reply before it runs the next callback. The mutex
 * guards the rendering against any other caller; it does not cover the send.
 */
static union {
	char page[CONFIG_NODE_WEB_PAGE_MAX];
	struct node_web_save_item items[FORM_MAX_FIELDS];
} buf;
static K_MUTEX_DEFINE(buf_lock);
static struct node_html out;

static struct form form;

/* volatile stores: the buffer may hold a secret. */
static void wipe(void *p, size_t n)
{
	volatile uint8_t *v = p;

	while (n-- > 0) {
		*v++ = 0;
	}
}

/* ---- Wi-Fi networks (SPEC-0003) ---- */

struct stored {
	char ssid[NODE_WEB_NETS_MAX][WIFI_SSID_MAX_LEN + 1];
	const char *list[NODE_WEB_NETS_MAX];
	size_t n;
};

static void stored_cb(void *arg, const char *ssid, size_t len)
{
	struct stored *st = arg;

	if (st->n < NODE_WEB_NETS_MAX && len <= WIFI_SSID_MAX_LEN) {
		snprintf(st->ssid[st->n], sizeof(st->ssid[0]), "%.*s", (int)len, ssid);
		st->list[st->n] = st->ssid[st->n];
		st->n++;
	}
}

static void stored_get(struct stored *st)
{
	memset(st, 0, sizeof(*st));
	wifi_credentials_for_each_ssid(stored_cb, st);
}

/* The networks card's data; HTTP server thread, under buf_lock. */
static struct {
	struct stored st;
	struct node_web_net nets[NODE_WEB_NETS_MAX];
	struct node_wifi_seen scan[CONFIG_NODE_WIFI_SCAN_MAX];
	struct node_web_seen seen[CONFIG_NODE_WIFI_SCAN_MAX];
	struct node_roam roam;
	struct node_web_ap aps[CONFIG_NODE_WIFI_CANDIDATES_MAX];
	struct node_web_wifi w;
} wv;

static bool stored_secured(const char *ssid)
{
	struct wifi_credentials_personal c;
	bool secured;

	if (wifi_credentials_get_by_ssid_personal_struct(ssid, strlen(ssid), &c)) {
		return false;
	}
	secured = c.header.type != WIFI_SECURITY_TYPE_NONE || c.password_len > 0;
	wipe(&c, sizeof(c));
	return secured;
}

static const struct node_web_wifi *wifi_view(void)
{
	struct wifi_iface_status link = {0};
	int64_t now = k_uptime_get();
	bool up;
	int ns;

	stored_get(&wv.st);
	up = net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, net_if_get_wifi_sta(), &link,
		      sizeof(link)) == 0 &&
	     link.state >= WIFI_STATE_ASSOCIATED;
	link.ssid[sizeof(link.ssid) - 1] = '\0';
	ns = node_wifi_scan_results(wv.scan, ARRAY_SIZE(wv.scan));
	for (int i = 0; i < ns; i++) {
		wv.seen[i] = (struct node_web_seen){
			.ssid = wv.scan[i].ssid,
			.rssi = wv.scan[i].rssi,
			.secured = wv.scan[i].secured,
		};
	}
	for (size_t i = 0; i < wv.st.n; i++) {
		struct node_web_net *n = &wv.nets[i];

		*n = (struct node_web_net){
			.ssid = wv.st.ssid[i],
			.secured = stored_secured(wv.st.ssid[i]),
		};
		if (up && !strcmp(link.ssid, n->ssid)) {
			n->state = NODE_WEB_NET_CONNECTED;
			n->rssi = (int8_t)link.rssi;
			continue;
		}
		/* scan results are strongest first: the first match is the best AP */
		for (int k = 0; k < ns; k++) {
			if (!strcmp(wv.scan[k].ssid, n->ssid)) {
				n->state = NODE_WEB_NET_VISIBLE;
				n->rssi = wv.scan[k].rssi;
				break;
			}
		}
	}
	node_wifi_roam_snapshot(&wv.roam, &wv.w.roaming);
	wv.w.n_aps = 0;
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX && wv.w.roaming; i++) {
		const struct node_roam_cand *c = &wv.roam.c[i];

		if (!c->used) {
			continue;
		}
		wv.aps[wv.w.n_aps++] = (struct node_web_ap){
			.ssid = c->ssid,
			.bssid = c->bssid,
			.rssi = c->rssi,
			.smooth = (int8_t)node_roam_ewma_dbm(c),
			.age_s = (uint32_t)((now - c->seen_ms) / 1000),
			.fails = c->fails,
			.switches = c->switches,
			.current = i == wv.roam.cur,
		};
	}
	wv.w.nets = wv.nets;
	wv.w.n_nets = wv.st.n;
	wv.w.seen = wv.seen;
	wv.w.n_seen = (size_t)ns;
	wv.w.aps = wv.aps;
	wv.w.scanning = node_wifi_scan_busy();
	return &wv.w;
}

static int save_wifi(void)
{
	static struct node_web_wifi_op ops[2 * NODE_WEB_NETS_MAX];
	int n, rc = 0;

	stored_get(&wv.st);
	n = node_web_wifi_plan(&form, wv.st.list, wv.st.n, ops, ARRAY_SIZE(ops));
	if (n < 0) {
		return n;
	}
	for (int i = 0; i < n && !rc; i++) {
		const struct node_web_wifi_op *o = &ops[i];

		if (o->del) {
			rc = wifi_credentials_delete_by_ssid(o->ssid, strlen(o->ssid));
		} else {
			enum wifi_security_type t =
				*o->pass ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE;

			rc = wifi_credentials_set_personal(o->ssid, strlen(o->ssid), t, NULL, 0,
							   o->pass, strlen(o->pass), 0, 0, 0);
		}
		if (rc) {
			LOG_ERR("Wi-Fi network %s: %d", o->del ? "delete" : "store", rc);
		} else {
			LOG_INF("Wi-Fi network \"%s\" %s", o->ssid, o->del ? "deleted" : "stored");
		}
	}
	wipe(ops, sizeof(ops));
	return rc;
}

/* ---- pages ---- */

static void render_form(const char *msg)
{
	static char diag[NODE_DIAG_JSON_MAX];
	char ssid[WIFI_SSID_MAX_LEN + 1];
	struct node_web_page_ctx ctx = {
		.device_id = node_device_id(),
		.fw_version = APP_VERSION_TEXT,
		.ssid = ssid,
		.diag_json = diag,
		.csrf = csrf,
		.msg = msg,
		.setup = node_provision_active(),
	};

#if defined(CONFIG_NODE_FOTA_HTTP)
	static struct node_fota_status fota;

	node_fota_status(&fota);
	ctx.fota = &fota;
#endif
	ssid[0] = '\0';
	ctx.wifi = wifi_view();
	if (ctx.wifi->n_nets > 0) {
		snprintf(ssid, sizeof(ssid), "%s", ctx.wifi->nets[0].ssid);
	}
	diag[0] = '\0';
#if defined(CONFIG_NODE_DIAG)
	if (node_diag_json(diag, sizeof(diag)) < 0) {
		diag[0] = '\0';
	}
#endif
	node_html_init(&out, buf.page, sizeof(buf.page));
	node_web_render_page(&out, &ctx);
}

static void render_saved(bool setup)
{
	char host[HOST_MAX], ap[HOST_MAX];

	if (node_hostname(host, sizeof(host)) < 0) {
		host[0] = '\0';
	}
	if (node_ap_ssid(ap, sizeof(ap)) < 0) {
		ap[0] = '\0';
	}
	node_html_init(&out, buf.page, sizeof(buf.page));
	node_web_render_saved(&out, setup, boot_id, host, ap);
}

static void render_token(void)
{
	char host[HOST_MAX], token[TOKEN_MAX];
	const char *path = "/api/";

	if (node_hostname(host, sizeof(host)) < 0) {
		host[0] = '\0';
	}
	STRUCT_SECTION_FOREACH(node_api, api) {
		path = api->path;
		break;
	}
	if (node_config_secret_copy("api_token", token, sizeof(token)) < 0) {
		token[0] = '\0';
	}
	node_html_init(&out, buf.page, sizeof(buf.page));
	node_web_render_token(&out, token, host, path);
	wipe(token, sizeof(token));
}

/* New API token (128 random bits), or none: stored, in use at once. */
static int token_action(bool make)
{
	char tok[33] = "";
	int rc;

	if (make) {
		uint8_t rnd[16];

		if (sys_csrand_get(rnd, sizeof(rnd))) {
			return -EIO;
		}
		for (size_t i = 0; i < sizeof(rnd); i++) {
			snprintf(&tok[2 * i], 3, "%02x", rnd[i]);
		}
		wipe(rnd, sizeof(rnd));
	}
	rc = make ? node_config_set("api_token", tok) : node_config_clear("api_token");
	wipe(tok, sizeof(tok));
	if (!rc) {
		LOG_INF("API token %s", make ? "made" : "removed: API off");
	}
	return rc;
}

/* ---- access ---- */

HTTP_SERVER_REGISTER_HEADER_CAPTURE(node_capture_auth, "Authorization");
HTTP_SERVER_REGISTER_HEADER_CAPTURE(node_capture_host, "Host");
HTTP_SERVER_REGISTER_HEADER_CAPTURE(node_capture_origin, "Origin");
HTTP_SERVER_REGISTER_HEADER_CAPTURE(node_capture_referer, "Referer");

static const char *header(const struct http_request_ctx *req, const char *name)
{
	for (size_t i = 0; i < req->header_count; i++) {
		if (!strcasecmp(req->headers[i].name, name)) {
			return req->headers[i].value;
		}
	}
	return NULL;
}

static bool same_origin(const struct http_request_ctx *req)
{
	return form_same_origin(header(req, "Host"), header(req, "Origin"),
				header(req, "Referer"),
				req->headers_status == HTTP_HEADER_STATUS_DROPPED);
}

/*
 * A client of the setup AP: the connection's local address is 192.168.4.1 and the peer is in
 * 192.168.4.0/24 (a home LAN with that subnet does not count).
 */
static bool from_setup_ap(struct http_client_ctx *client)
{
	struct net_sockaddr_in peer, local;
	net_socklen_t plen = sizeof(peer), llen = sizeof(local);

	if (zsock_getpeername(client->fd, (struct net_sockaddr *)&peer, &plen) ||
	    zsock_getsockname(client->fd, (struct net_sockaddr *)&local, &llen) ||
	    peer.sin_family != NET_AF_INET || local.sin_family != NET_AF_INET) {
		return false;
	}
	return node_web_from_setup_ap(peer.sin_addr.s4_addr, local.sin_addr.s4_addr);
}

static bool setup_client(struct http_client_ctx *client)
{
	return node_provision_active() && from_setup_ap(client);
}

static struct node_web_req request(struct http_client_ctx *client,
				   const struct http_request_ctx *req)
{
	bool setup = node_provision_active();

	return (struct node_web_req){
		.setup = setup,
		.from_setup_ap = setup && from_setup_ap(client),
		.authorization = header(req, "Authorization"),
		.now_ms = k_uptime_get(),
	};
}

static int check_access(struct http_client_ctx *client, const struct http_request_ctx *req)
{
	struct node_web_req r = request(client, req);
	int64_t until = page_backoff.until_ms;
	char admin[ADMIN_MAX];
	int a;

	if (node_config_secret_copy("admin", admin, sizeof(admin)) < 0) {
		admin[0] = '\0';
	}
	a = node_web_access(&page_backoff, &r, admin);
	wipe(admin, sizeof(admin));

	if (page_backoff.until_ms != until) {
		LOG_WRN("5 wrong logins: page paused for 60 s");
	}
	return a;
}

static struct http_header ask_hdr[1] = {{.name = "WWW-Authenticate"}};

/* Fills the response for a denied request (status from node_web_access); true when denied. */
static bool deny(int a, struct http_response_ctx *rsp)
{
	struct node_web_denial d;

	if (a == 0) {
		return false;
	}
	node_web_denial(a, &d);
	rsp->status = a;
	if (d.www_authenticate) {
		ask_hdr[0].value = d.www_authenticate;
		rsp->headers = ask_hdr;
		rsp->header_count = 1;
	}
	rsp->body = (const uint8_t *)d.body;
	rsp->body_len = d.body ? strlen(d.body) : 0;
	rsp->final_chunk = true;
	return true;
}

/* No framing (clickjacking), no caching of a page with settings. */
static const struct http_header page_hdr[] = {
	{.name = "X-Frame-Options", .value = "DENY"},
	{.name = "Content-Security-Policy", .value = "frame-ancestors 'none'"},
	{.name = "Cache-Control", .value = "no-store"},
	{.name = "Referrer-Policy", .value = "same-origin"},
};

static void send_page(struct http_response_ctx *rsp, enum http_status status)
{
	static const char too_big[] = "Page too large\n";

	rsp->headers = page_hdr;
	rsp->header_count = ARRAY_SIZE(page_hdr);
	rsp->final_chunk = true;
	if (out.overflow) {
		LOG_ERR("page truncated: raise CONFIG_NODE_WEB_PAGE_MAX");
		rsp->status = HTTP_500_INTERNAL_SERVER_ERROR;
		rsp->body = (const uint8_t *)too_big;
		rsp->body_len = sizeof(too_big) - 1;
		return;
	}
	rsp->status = status;
	rsp->body = (const uint8_t *)buf.page;
	rsp->body_len = out.len;
}

/* A 303 from an action: GET the page again (no-store as the page). */
static const struct http_header to_page_hdr[] = {
	{.name = "Location", .value = "/"},
	{.name = "Cache-Control", .value = "no-store"},
};

static void send_empty(struct http_response_ctx *rsp, enum http_status status)
{
	rsp->status = status;
	rsp->headers = page_hdr;
	rsp->header_count = ARRAY_SIZE(page_hdr);
	rsp->body = NULL;
	rsp->body_len = 0;
	rsp->final_chunk = true;
}

/* ---- resources ---- */

static void reboot_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	node_reboot("configuration saved");
}
static K_WORK_DELAYABLE_DEFINE(reboot_work, reboot_handler);

static int form_cb(struct http_client_ctx *client, enum http_transaction_status status,
		   const struct http_request_ctx *req, struct http_response_ctx *rsp, void *ud)
{
	ARG_UNUSED(ud);
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	if (!deny(check_access(client, req), rsp)) {
		k_mutex_lock(&buf_lock, K_FOREVER);
		render_form(NULL);
		send_page(rsp, HTTP_200_OK);
		k_mutex_unlock(&buf_lock);
	}
	return 0;
}

/* Stores the plan made from the valid form, then the Wi-Fi network. */
static int save_all(void)
{
	int n = node_web_save_plan(&form, buf.items, ARRAY_SIZE(buf.items));
	int rc = n < 0 ? n : 0;

	for (int i = 0; i < n && !rc; i++) {
		rc = buf.items[i].clear ? node_config_clear(buf.items[i].key)
					: node_config_set(buf.items[i].key, buf.items[i].text);
		if (rc) {
			LOG_ERR("save %s: %d", buf.items[i].key, rc);
		}
	}
	wipe(&buf, sizeof(buf)); /* passwords */
	return rc ? rc : save_wifi();
}

/* act=<name>: the token buttons and the Application's actions; nothing else is saved. */
static void act(const char *name, struct http_response_ctx *rsp)
{
	if (!strcmp(name, "wifi_scan")) {
		/* Waits for the scan (a few seconds), then the page shows the list (#wifi). */
		int rc = node_wifi_prescan(K_SECONDS(SCAN_WAIT_S));

		if (rc) {
			LOG_WRN("scan from the page: %d", rc);
		}
		send_empty(rsp, HTTP_303_SEE_OTHER);
		rsp->headers = to_page_hdr;
		rsp->header_count = ARRAY_SIZE(to_page_hdr);
		return;
	}
	if (!strcmp(name, "token_new") || !strcmp(name, "token_off")) {
		if (token_action(name[6] == 'n')) {
			render_form("Storing the token failed");
			send_page(rsp, HTTP_500_INTERNAL_SERVER_ERROR);
		} else {
			render_token();
			send_page(rsp, HTTP_200_OK);
		}
		return;
	}
	STRUCT_SECTION_FOREACH(node_web_action, a) {
		if (!strcmp(name, a->name)) {
			int st = node_web_status_norm(a->handler());

			send_empty(rsp, st);
			if (st == HTTP_303_SEE_OTHER) {
				/* Back to the page; the browser keeps the tab (#name). */
				rsp->headers = to_page_hdr;
				rsp->header_count = ARRAY_SIZE(to_page_hdr);
			}
			return;
		}
	}
	render_form("Unknown action");
	send_page(rsp, HTTP_400_BAD_REQUEST);
}

static int save_cb(struct http_client_ctx *client, enum http_transaction_status status,
		   const struct http_request_ctx *req, struct http_response_ctx *rsp, void *ud)
{
	static char body[BODY_MAX + 1];
	static size_t len;
	static int access;
	static bool started, cross_site;
	char msg[96];
	const char *action;

	ARG_UNUSED(ud);
	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		len = 0;
		started = false;
		return 0;
	}
	if (!started) {
		/* Headers come with the first piece only. */
		access = check_access(client, req);
		cross_site = !same_origin(req);
		started = true;
	}
	if (len + req->data_len > BODY_MAX) {
		len = BODY_MAX + 1; /* too large: remember, drop the rest */
	} else if (req->data_len) {
		memcpy(body + len, req->data, req->data_len);
		len += req->data_len;
	}
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	started = false;
	if (deny(access, rsp)) {
		wipe(body, sizeof(body));
		len = 0;
		return 0;
	}
	k_mutex_lock(&buf_lock, K_FOREVER);
	if (len > BODY_MAX) {
		len = 0;
		wipe(body, sizeof(body));
		render_form("Form too large");
		send_page(rsp, HTTP_413_PAYLOAD_TOO_LARGE);
		goto out;
	}
	body[len] = '\0';
	len = 0;
	form_parse(&form, body);
	if (cross_site || !form_csrf_ok(&form, csrf)) {
		wipe(body, sizeof(body));
		LOG_WRN("save refused: %s", cross_site ? "posted from another site" : "stale form");
		render_form("Not saved: the form is old or came from another site. "
			    "Check the values and save again.");
		send_page(rsp, HTTP_403_FORBIDDEN);
		goto out;
	}
	action = form_get(&form, "act");
	if (action) {
		char name[32];

		snprintf(name, sizeof(name), "%s", action);
		wipe(body, sizeof(body));
		act(name, rsp);
		goto out;
	}
	if (node_web_validate(&form, msg, sizeof(msg)) == 0 && save_all() != 0) {
		snprintf(msg, sizeof(msg), "storing failed, nothing restarted");
	}
	wipe(body, sizeof(body)); /* passwords */
	if (msg[0]) {
		render_form(msg);
		send_page(rsp, HTTP_400_BAD_REQUEST);
		goto out;
	}
	LOG_INF("configuration saved from the web page, restarting");
	render_saved(setup_client(client));
	send_page(rsp, HTTP_200_OK);
	k_work_reschedule(&reboot_work, K_SECONDS(2));
out:
	k_mutex_unlock(&buf_lock);
	return 0;
}

/* ---- HTTP API (NODE_API_DEFINE) ---- */

static const struct http_header api_hdr[] = {
	{.name = "Cache-Control", .value = "no-store"},
};
static struct http_header api_ask_hdr[] = {
	{.name = "WWW-Authenticate"},
	{.name = "Cache-Control", .value = "no-store"},
};

static void api_reply(struct http_response_ctx *rsp, int status, const char *err)
{
	status = node_web_status_norm(status);
	if (err) {
		int n;

		node_html_init(&out, buf.page, sizeof(buf.page));
		n = node_web_json_error(buf.page, sizeof(buf.page) - 1, err);
		out.len = n < 0 ? 0 : (size_t)n;
		out.overflow = n < 0;
	}
	node_html_printf(&out, "\n");
	if (out.overflow) {
		LOG_ERR("API reply truncated: raise CONFIG_NODE_WEB_PAGE_MAX");
		node_html_init(&out, buf.page, sizeof(buf.page));
		node_html_printf(&out, "{\"error\":\"reply too large\"}\n");
		status = HTTP_500_INTERNAL_SERVER_ERROR;
	}
	rsp->status = status;
	if (status == HTTP_401_UNAUTHORIZED) {
		struct node_web_denial d;

		node_web_api_denial(401, &d);
		api_ask_hdr[0].value = d.www_authenticate;
		rsp->headers = api_ask_hdr;
		rsp->header_count = ARRAY_SIZE(api_ask_hdr);
	} else {
		rsp->headers = api_hdr;
		rsp->header_count = ARRAY_SIZE(api_hdr);
	}
	rsp->body = (const uint8_t *)buf.page;
	rsp->body_len = node_web_status_has_body(status) ? out.len : 0;
	rsp->final_chunk = true;
}

/* Every NODE_API_DEFINE route; its own request state (two clients never mix). */
int node_api_http_cb(struct http_client_ctx *client, enum http_transaction_status status,
		     const struct http_request_ctx *req, struct http_response_ctx *rsp,
		     void *user_data)
{
	const struct node_api_route *route = user_data;
	struct node_api_state *s = route->state;
	struct node_web_req r = {0};
	char token[TOKEN_MAX] = "";
	int64_t until = api_backoff.until_ms;
	int rc;

	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		s->started = false;
		s->len = 0;
		wipe(s->body, sizeof(s->body));
		return 0;
	}
	if (!s->started) {
		/* Access is decided on the first piece: headers come with it only. */
		r = request(client, req);
		if (node_config_secret_copy("api_token", token, sizeof(token)) < 0) {
			token[0] = '\0';
		}
	}
	rc = node_api_feed(s, &r, token, &api_backoff, req->data, req->data_len,
			   status == HTTP_SERVER_REQUEST_DATA_FINAL);
	wipe(token, sizeof(token));
	if (api_backoff.until_ms != until) {
		LOG_WRN("5 wrong API tokens: API paused for 60 s");
	}
	if (rc == 0) {
		return 0;
	}
	k_mutex_lock(&buf_lock, K_FOREVER);
	if (rc == 1) {
		struct node_api_req ar = {
			.method = client->method, .body = s->body, .body_len = s->len};
		const char *err = NULL;
		int st;

		node_html_init(&out, buf.page, sizeof(buf.page));
		st = node_web_status_norm(route->api->handler(&ar, &out, &err));
		api_reply(rsp, st, st >= 400 ? err : NULL);
		wipe(s->body, sizeof(s->body));
		s->len = 0;
	} else if (rc == 413) {
		api_reply(rsp, rc, "body too large");
	} else {
		struct node_web_denial d;

		node_web_api_denial(rc, &d);
		api_reply(rsp, rc, d.body);
	}
	k_mutex_unlock(&buf_lock);
	return 0;
}

static int alive_cb(struct http_client_ctx *client, enum http_transaction_status status,
		    const struct http_request_ctx *req, struct http_response_ctx *rsp, void *ud)
{
	ARG_UNUSED(client);
	ARG_UNUSED(req);
	ARG_UNUSED(ud);
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	rsp->status = HTTP_200_OK;
	rsp->headers = api_hdr; /* no-store */
	rsp->header_count = ARRAY_SIZE(api_hdr);
	rsp->body = (const uint8_t *)boot_id;
	rsp->body_len = strlen(boot_id);
	rsp->final_chunk = true;
	return 0;
}

/* Anything else: in Setup mode send phones' connectivity checks to the page. */
static int other_cb(struct http_client_ctx *client, enum http_transaction_status status,
		    const struct http_request_ctx *req, struct http_response_ctx *rsp, void *ud)
{
	static const struct http_header to_page[] = {
		{.name = "Location", .value = AP_URL},
	};
	static const struct http_header to_root[] = {
		{.name = "Location", .value = "/"},
	};

	ARG_UNUSED(req);
	ARG_UNUSED(ud);
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	rsp->status = HTTP_302_FOUND;
	rsp->headers = setup_client(client) ? to_page : to_root;
	rsp->header_count = 1;
	rsp->final_chunk = true;
	return 0;
}

static struct http_resource_detail_dynamic form_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_GET),
		   .content_type = "text/html; charset=utf-8"},
	.cb = form_cb,
};
static struct http_resource_detail_dynamic save_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_POST),
		   .content_type = "text/html; charset=utf-8"},
	.cb = save_cb,
};
static struct http_resource_detail_dynamic alive_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_GET),
		   .content_type = "text/plain"},
	.cb = alive_cb,
};
static struct http_resource_detail_dynamic other_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods =
			   BIT(HTTP_GET) | BIT(HTTP_POST) | BIT(HTTP_HEAD),
		   .content_type = "text/plain"},
	.cb = other_cb,
};

static uint16_t http_port = 80;
HTTP_SERVICE_DEFINE(node_http, NULL, &http_port, 2, 2, NULL, &other_detail.common, NULL);
HTTP_RESOURCE_DEFINE(node_form_res, node_http, "/", &form_detail);
HTTP_RESOURCE_DEFINE(node_save_res, node_http, "/save", &save_detail);
HTTP_RESOURCE_DEFINE(node_alive_res, node_http, "/alive", &alive_detail);

int node_web_start(void)
{
	uint8_t rnd[16];
	int rc = sys_csrand_get(rnd, sizeof(rnd));

	for (size_t i = 0; i < sizeof(rnd); i++) {
		snprintf(&csrf[2 * i], 3, "%02x", rnd[i]);
	}
	wipe(rnd, sizeof(rnd));
	if (rc) {
		LOG_ERR("no random token (%d): saving is off", rc);
		csrf[0] = '\0'; /* the save check refuses an empty token */
	}
	node_web_boot_id(boot_id, sizeof(boot_id), sys_rand32_get(), k_cycle_get_32());
	rc = http_server_start();
	if (rc) {
		LOG_ERR("http server: %d", rc);
	} else if (!node_provision_active() && !node_config_is_set("admin")) {
		LOG_INF("config page off until an admin password is set: node web pass <password>");
	}
	return rc;
}

/* ---- shell: node web ---- */

#if defined(CONFIG_NODE_SHELL)
static int cmd_web(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	shell_print(sh, "config page: %s",
		    node_provision_active() ? "open to the setup AP (192.168.4.x), else as below"
		    : node_config_is_set("admin") ? "on, password protected"
						  : "off (no admin password)");
	shell_print(sh, "HTTP API %s", node_config_is_set("api_token") ? "on" : "off");
	return 0;
}

static int cmd_web_setup(const struct shell *sh, size_t argc, char **argv)
{
	int rc = node_provision_start();

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	if (!rc) {
		shell_print(sh, "setup mode on; it ends with a reboot after 15 min or a save");
	}
	return rc;
}

/* The one secret typed in the shell: a board without the page needs it. Never echoed. */
static int cmd_web_pass(const struct shell *sh, size_t argc, char **argv)
{
	size_t n = strlen(argv[1]);
	int rc;

	ARG_UNUSED(argc);
	if (n < PASS_MIN || n > 63) {
		shell_error(sh, "8-63 characters");
		return -EINVAL;
	}
	rc = node_config_set("admin", argv[1]);
	if (rc) {
		shell_error(sh, "storing failed: %d", rc);
		return rc;
	}
	shell_print(sh, "admin password set; page at http://<device>/ user admin");
	return 0;
}

static int cmd_web_token(const struct shell *sh, size_t argc, char **argv)
{
	if (argc == 2) {
		bool make = !strcmp(argv[1], "new");
		int rc;

		if (!make && strcmp(argv[1], "off")) {
			shell_error(sh, "use new or off");
			return -EINVAL;
		}
		rc = token_action(make);
		if (rc) {
			shell_error(sh, "failed: %d", rc);
			return rc;
		}
		if (make) {
			char token[TOKEN_MAX];

			if (node_config_secret_copy("api_token", token, sizeof(token)) < 0) {
				token[0] = '\0';
			}
			shell_print(sh, "API token (shown once): %s", token);
			wipe(token, sizeof(token));
			return 0;
		}
	}
	shell_print(sh, "HTTP API %s", node_config_is_set("api_token") ? "on" : "off");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(node_web_cmds,
	SHELL_CMD(setup, NULL, "Open the setup access point now (settings kept)", cmd_web_setup),
	SHELL_CMD_ARG(pass, NULL, "Set the admin password: pass <password>", cmd_web_pass, 2, 0),
	SHELL_CMD_ARG(token, NULL, "HTTP API token: token [new|off]", cmd_web_token, 1, 1),
	SHELL_SUBCMD_SET_END);
SHELL_SUBCMD_ADD((node), web, &node_web_cmds, "Configuration page", cmd_web, 1, 0);
#endif
