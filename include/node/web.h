/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Configuration page (ISSUE-0004): the bounded HTML writer, the per-Field UI extension and the
 * Application hooks: extra Status tab HTML, buttons (NODE_WEB_ACTION_DEFINE) and HTTP API
 * routes behind the API token (NODE_API_DEFINE).
 */

#ifndef NODE_WEB_H_
#define NODE_WEB_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zephyr/net/http/method.h>
#include <zephyr/sys/iterable_sections.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>
#include <node/config.h>
#if defined(CONFIG_NODE_WEB)
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Bounded HTML writer over a caller's buffer. The text in buf is always NUL-terminated; output
 * that does not fit is cut and sets `overflow` (never written past size).
 */
struct node_html {
	char *buf;
	size_t size;
	size_t len;    /* chars in buf, NUL not counted; at most size - 1 */
	bool overflow; /* something did not fit */
};

void node_html_init(struct node_html *h, char *buf, size_t size);
/* printf-style append. */
void node_html_printf(struct node_html *h, const char *fmt, ...);
/* Appends s with & < > " ' escaped (&amp; &lt; &gt; &quot; &#39;), for text and attributes. */
void node_html_esc(struct node_html *h, const char *s);

/* Optional Configuration page behaviour of a Field (struct node_field.ui). */
struct node_field_ui {
	/* Renders the input element(s) of this Field; NULL = default by type. */
	void (*render)(const struct node_field *f, struct node_html *out);
	/*
	 * Converts the form text into the canonical stored text (e.g. litres "0.1" -> µL
	 * "100000"); NULL = the form text is the stored text. 0, or -EINVAL with *err set to a
	 * user message.
	 */
	int (*from_form)(const struct node_field *f, const char *form, char *canon, size_t len,
			 const char **err);
	const char *const *choice_labels; /* ENUM: option labels (default: the choice text) */
	const char *datalist_id;          /* STR: e.g. the time zone presets */
};

/* Weak, no-op by default: extra Status tab HTML after the device table. */
void node_app_web_status(struct node_html *out);

/*
 * A button on the page: <button form=tk name=act value=<name>> (inside node_app_web_status(),
 * for example) posts act=<name> to /save with the CSRF token. The handler runs instead of a
 * save, nothing is stored, no restart; it returns the HTTP status (e.g. 204: the browser stays
 * on the page; 303: the browser loads the page again, on the same tab), the reply has no body.
 */
struct node_web_action {
	const char *name;
	int (*handler)(void);
};

#if defined(CONFIG_NODE_WEB)
#define NODE_WEB_ACTION_DEFINE(_id, _name, _handler)                                               \
	const STRUCT_SECTION_ITERABLE(node_web_action, _id) = {.name = (_name),                    \
							       .handler = (_handler)}
#else
/* Without the page: no entry; the handler still compiles (type-checked, then dropped). */
#define NODE_WEB_ACTION_DEFINE(_id, _name, _handler)                                               \
	static __unused int (*const _CONCAT(z_node_web_action_, _id))(void) = (_handler)
#endif

/* An HTTP API request, after the token check. */
struct node_api_req {
	enum http_method method; /* HTTP_GET, HTTP_POST, ... */
	const char *body;        /* NUL-terminated, "" without a body; at most 512 bytes */
	size_t body_len;
};

/*
 * Writes the JSON reply into out and returns the HTTP status (outside 100..599: 500). On an
 * error status (>= 400) with *err set the reply is {"error":"<err>"} instead; 204 and 304 carry
 * no body. Replies carry Cache-Control: no-store. Runs in the HTTP server thread (stack
 * CONFIG_HTTP_SERVER_STACK_SIZE, 4096 in the snippet), as do action handlers and the
 * on_change hooks of Fields saved from the page.
 */
typedef int (*node_api_handler_t)(const struct node_api_req *req, struct node_html *out,
				  const char **err);

struct node_api {
	const char *path;
	node_api_handler_t handler;
};

#define NODE_API_BODY_MAX 512

/*
 * One API route's request in progress (module-internal, one per NODE_API_DEFINE route): access
 * decided on the first piece, body gathered.
 */
struct node_api_state {
	char body[NODE_API_BODY_MAX + 1]; /* NUL-terminated when node_api_feed() returns 1 */
	size_t len;
	bool started, denied;
	int status;
};

/* What the HTTP resource of a route carries (user_data). */
struct node_api_route {
	const struct node_api *api;
	struct node_api_state *state;
};

#if defined(CONFIG_NODE_WEB)
/* The module's HTTP callback of every NODE_API_DEFINE route (user_data: its node_api_route). */
int node_api_http_cb(struct http_client_ctx *client, enum http_transaction_status status,
		     const struct http_request_ctx *req, struct http_response_ctx *rsp,
		     void *user_data);

#define Z_NODE_API_HTTP(_id, _path, _methods)                                                      \
	static struct node_api_state _CONCAT(node_api_state_, _id);                               \
	static const struct node_api_route _CONCAT(node_api_route_, _id) = {                      \
		.api = &_id,                                                                       \
		.state = &_CONCAT(node_api_state_, _id),                                           \
	};                                                                                         \
	static struct http_resource_detail_dynamic _CONCAT(node_api_detail_, _id) = {             \
		.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,                                     \
			   .bitmask_of_supported_http_methods = (_methods),                        \
			   .content_type = "application/json"},                                    \
		.cb = node_api_http_cb,                                                            \
		.user_data = (void *)&_CONCAT(node_api_route_, _id),                               \
	};                                                                                         \
	HTTP_RESOURCE_DEFINE(_CONCAT(node_api_res_, _id), node_http, _path,                       \
			     &_CONCAT(node_api_detail_, _id))
#endif

/*
 * An Application route on the module's HTTP service, e.g.
 *	NODE_API_DEFINE(api_light, "/api/light", BIT(HTTP_GET) | BIT(HTTP_POST), light_api);
 * Only with the API token (Authorization: Bearer <token>, made on the Access tab), never on the
 * setup AP; 5 wrong tokens pause the API for 60 s. Body at most 512 bytes (413).
 */
#if defined(CONFIG_NODE_WEB)
#define NODE_API_DEFINE(_id, _path, _methods, _handler)                                            \
	const STRUCT_SECTION_ITERABLE(node_api, _id) = {.path = (_path), .handler = (_handler)};   \
	Z_NODE_API_HTTP(_id, _path, _methods)
#else
/* Without the page: no route; the handler still compiles (type-checked, then dropped). */
#define NODE_API_DEFINE(_id, _path, _methods, _handler)                                            \
	static __unused const node_api_handler_t _CONCAT(z_node_api_, _id) = (_handler)
#endif

#ifdef __cplusplus
}
#endif

#endif /* NODE_WEB_H_ */
