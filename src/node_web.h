/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Pure seams of the Configuration page (ISSUE-0004): render, validate, save plan, access
 * decisions, boot ID. No kernel calls, so the unit tests build them.
 */
#ifndef NODE_WEB_INTERNAL_H_
#define NODE_WEB_INTERNAL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <node/config.h>
#include <node/fota.h>
#include <node/web.h>

#include "form.h"

/* Appends n chars of s; what does not fit is cut and flagged (node_html.c). */
void node_html_put(struct node_html *h, const char *s, size_t n);

/* The input element(s) of one Field: f->ui->render, else the default by type. */
void node_web_render_field(const struct node_field *f, struct node_html *out);

/* --- Wi-Fi networks (SPEC-0003) --- */

/* Rows of the networks card: one per Stored network the device can hold. */
#if defined(CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES)
#define NODE_WEB_NETS_MAX CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES
#else
#define NODE_WEB_NETS_MAX 4
#endif
#define NODE_WEB_SSID_MAX 32

enum node_web_net_state {
	NODE_WEB_NET_NOT_VISIBLE,
	NODE_WEB_NET_VISIBLE,
	NODE_WEB_NET_CONNECTED,
};

/* A Stored network as the page shows it; never its password. */
struct node_web_net {
	const char *ssid;
	bool secured;  /* a password is stored */
	uint8_t state; /* enum node_web_net_state */
	int8_t rssi;   /* strongest of the last scan (or the link), when not NOT_VISIBLE */
};

/* A network of the last scan. */
struct node_web_seen {
	const char *ssid;
	int8_t rssi;
	bool secured;
};

/* A Candidate (access point of a Stored network) with its RAM telemetry. */
struct node_web_ap {
	const char *ssid;
	const uint8_t *bssid; /* 6 bytes */
	int8_t rssi;          /* last sample */
	int8_t smooth;        /* smoothed */
	uint32_t age_s;       /* since last seen */
	uint16_t fails, switches;
	bool current;
};

struct node_web_wifi {
	const struct node_web_net *nets;
	size_t n_nets;
	const struct node_web_seen *seen; /* strongest first */
	size_t n_seen;
	const struct node_web_ap *aps;
	size_t n_aps;
	bool scanning;
	bool roaming; /* 2+ networks: the link follows the Roaming path */
};

struct node_web_wifi_op {
	bool del;                          /* delete ssid; else store ssid with pass */
	char ssid[NODE_WEB_SSID_MAX + 1];
	const char *pass;                  /* into the form; "" = open network */
};

/*
 * The changes to the Stored networks a valid form asks for, deletes first. Rows: "ssid",
 * "wpass", "wold" (the stored name the row showed), then "ssid1"/"wpass1"/"wold1", ... An
 * empty name deletes the row's network; a new name is delete + add; an empty password keeps
 * the stored one for the same name. A form without "wold" (an older page or script) replaces
 * every Stored network by "ssid", as one network did before; if "ssid" is stored and "wpass"
 * is empty, it keeps its password. Returns the count, or -ENOSPC.
 */
int node_web_wifi_plan(const struct form *f, const char *const *stored, size_t n_stored,
		       struct node_web_wifi_op *ops, size_t max);

struct node_web_page_ctx {
	const char *device_id;
	const char *fw_version; /* the Application's version, "Firmware <v>" */
	const char *ssid;       /* stored Wi-Fi network, "" = none (used when wifi is NULL) */
	const struct node_web_wifi *wifi; /* the networks card and access points; may be NULL */
	const char *diag_json;  /* node_diag_json() text for the Status tab */
	const char *csrf;       /* this boot's CSRF token */
	const char *msg;        /* NULL, or a message shown above the tabs */
	bool setup;             /* Setup mode: opens on the Wi-Fi tab */
	/* HTTP FOTA state for the Firmware tab; NULL: no HTTP pull (no status, no button) */
	const struct node_fota_status *fota;
};

/* The whole Configuration page. Secrets show only "set / not set". */
void node_web_render_page(struct node_html *out, const struct node_web_page_ctx *ctx);

/*
 * The page after a save: on the setup AP where to find the Node (http://<host>.local/), else a
 * script that waits for a new /alive boot ID (ap_ssid: the setup AP named if it takes long).
 */
void node_web_render_saved(struct node_html *out, bool setup, const char *boot_id,
			   const char *host, const char *ap_ssid);

/* The API token page: the token, shown once, with a curl example for http://<host>.local<path>. */
void node_web_render_token(struct node_html *out, const char *token, const char *host,
			   const char *api_path);

/*
 * Checks every form field (Wi-Fi networks, core and Application Fields, admin password). 0, or
 * -EINVAL with the user message of the first bad field in msg ("MQTT port: 1-65535").
 */
int node_web_validate(const struct form *f, char *msg, size_t len);

struct node_web_save_item {
	const char *key; /* Field key */
	char text[NODE_FIELD_STR_MAX]; /* canonical stored text */
	bool clear; /* SECRET without NODE_FF_KEEP_EMPTY posted empty: delete it (text "") */
};

/*
 * What a valid form saves, without I/O, from the Fields on the page (as validated), in group
 * order: every plain Field, then the secrets: non-empty ones as (key, text), an empty one
 * without NODE_FF_KEEP_EMPTY as clear (an empty KEEP_EMPTY one keeps the stored value: no
 * item). Wi-Fi credentials are not in it. Count, -EINVAL for an invalid form, or -ENOSPC when
 * max is too small.
 */
int node_web_save_plan(const struct form *f, struct node_web_save_item *items, size_t max);

/* Wrong passwords or tokens in a row; pause end (uptime ms). Zero-initialised = none. */
struct node_web_backoff {
	int fails;
	int64_t until_ms;
};

struct node_web_req {
	bool setup;                /* Setup mode active */
	bool from_setup_ap;        /* the peer talks to the setup AP (node_web_from_setup_ap) */
	const char *authorization; /* captured Authorization header, or NULL */
	int64_t now_ms;            /* uptime */
};

/* Page access: 0 (OK), 401 (ask), 403 (no admin password), 429 (paused). admin "" = unset. */
int node_web_access(struct node_web_backoff *b, const struct node_web_req *r, const char *admin);
/* API access: 0, 401 (bad or no token), 403 (API off or setup AP), 429 (paused). */
int node_web_api_access(struct node_web_backoff *b, const struct node_web_req *r,
			const char *token);

struct node_web_denial {
	const char *body;             /* page: plain text; API: the "error" message */
	const char *www_authenticate; /* WWW-Authenticate value, or NULL */
};

void node_web_denial(int status, struct node_web_denial *d);
void node_web_api_denial(int status, struct node_web_denial *d);

/* The /alive boot ID: 16 lowercase hex chars from two random words. */
void node_web_boot_id(char *out, size_t len, uint32_t a, uint32_t b);

/* ---- HTTP API request pieces, JSON errors, statuses, setup AP ---- */

/* struct node_api_state and NODE_API_BODY_MAX: <node/web.h> (NODE_API_DEFINE makes one). */

/*
 * Feeds one piece of a request (headers in r count on the first piece only). 0: need more;
 * 1: final, authorised, body in s->body/s->len; else the HTTP status to answer (401/403/429
 * denied, 413 body over NODE_API_BODY_MAX). After a non-zero return the next call starts a new
 * request.
 */
int node_api_feed(struct node_api_state *s, const struct node_web_req *r, const char *token,
		  struct node_web_backoff *b, const uint8_t *chunk, size_t n, bool final);

/* {"error":"<msg JSON-escaped>"} into buf: length, or -ENOSPC (buf NUL-terminated). */
int node_web_json_error(char *buf, size_t len, const char *msg);

/* An Application handler's return as an HTTP status: outside 100..599 -> 500. */
int node_web_status_norm(int rc);
/* false for statuses that carry no body (204, 304). */
bool node_web_status_has_body(int s);

/* The peer talks to the setup AP: local address 192.168.4.1, peer in 192.168.4.0/24. */
bool node_web_from_setup_ap(const uint8_t peer[4], const uint8_t local[4]);

#endif /* NODE_WEB_INTERNAL_H_ */
