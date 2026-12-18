/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Who may open the page and the API (zled web.c check_access(), deny(), api_check(),
 * api_light_cb()), with the back-off state and the time passed in. Plus the /alive boot ID.
 * Messages and headers are zled's; the realm is CONFIG_NODE_HOST_PREFIX ("zled" here).
 */

#include <string.h>
#include <zephyr/ztest.h>

#include "node_web.h"
#include "web_fields.h"

#define ADMIN     SECRET_ADMIN
#define AUTH_OK   "Basic YWRtaW46QWRtMW4tc2VjcmV0" /* admin:Adm1n-secret */
#define AUTH_BAD  "Basic YWRtaW46d3JvbmctcGFzcw==" /* admin:wrong-pass */
#define AUTH_USER "Basic cm9vdDpBZG0xbi1zZWNyZXQ=" /* root:Adm1n-secret */
#define AUTH_CASE "Basic YWRtaW46QWRtMW4tc2VjcmVU" /* admin:Adm1n-secreT */
#define T0        1000000

static struct node_web_backoff b;

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(&b, 0, sizeof(b));
}

static int page(bool setup, bool ap, const char *auth, int64_t now, const char *admin)
{
	struct node_web_req r = {
		.setup = setup, .from_setup_ap = ap, .authorization = auth, .now_ms = now};

	return node_web_access(&b, &r, admin);
}

static int home(const char *auth, int64_t now)
{
	return page(false, false, auth, now, ADMIN);
}

ZTEST(web_access, test_setup_ap_open_only_without_password)
{
	zassert_equal(page(true, true, NULL, T0, ""), 0, "new device: open on the setup AP");
	zassert_equal(page(true, true, NULL, T0, ADMIN), 401,
		      "password set: the setup AP asks like everyone else");
	zassert_equal(page(true, true, AUTH_BAD, T0, ADMIN), 401);
	zassert_equal(page(true, true, AUTH_OK, T0, ADMIN), 0);
}

ZTEST(web_access, test_no_password_off_the_setup_ap_is_forbidden)
{
	zassert_equal(page(false, false, NULL, T0, ""), 403, "home network");
	zassert_equal(page(false, true, NULL, T0, ""), 403, "AP subnet, Setup mode over");
	zassert_equal(page(true, false, NULL, T0, ""), 403, "Setup mode, home network peer");
	zassert_equal(page(false, false, AUTH_OK, T0, ""), 403, "no password to match");
}

ZTEST(web_access, test_forbidden_text_and_no_challenge)
{
	struct node_web_denial d;

	node_web_denial(403, &d);
	zassert_not_null(d.body);
	zassert_str_equal(d.body, "Set an admin password first: shell `node web pass <password>`, "
				  "or a factory reset and setup mode.\n");
	zassert_is_null(d.www_authenticate);
}

ZTEST(web_access, test_right_password_opens)
{
	zassert_equal(home(AUTH_OK, T0), 0);
}

ZTEST(web_access, test_wrong_or_missing_login_asks_with_realm)
{
	struct node_web_denial d;

	zassert_equal(home(NULL, T0), 401);
	zassert_equal(home(AUTH_BAD, T0), 401);
	zassert_equal(home(AUTH_USER, T0), 401, "user must be admin");
	zassert_equal(home(AUTH_CASE, T0), 401);
	zassert_equal(home("Basic !!!not-base64", T0), 401);
	zassert_equal(home("Bearer " SECRET_TOKEN, T0), 401);
	node_web_denial(401, &d);
	zassert_not_null(d.body);
	zassert_str_equal(d.body, "Login required\n");
	zassert_not_null(d.www_authenticate);
	zassert_str_equal(d.www_authenticate, "Basic realm=\"zled\", charset=\"UTF-8\"");
}

ZTEST(web_access, test_five_wrong_passwords_pause_sixty_seconds)
{
	struct node_web_denial d;

	for (int i = 0; i < 5; i++) {
		zassert_equal(home(AUTH_BAD, T0 + i), 401, "try %d", i + 1);
	}
	zassert_equal(home(AUTH_OK, T0 + 5), 429, "paused: even the right password");
	zassert_equal(home(AUTH_OK, T0 + 4 + 59999), 429, "still within 60 s of the 5th");
	zassert_equal(home(AUTH_OK, T0 + 4 + 60000), 0, "pause over");
	node_web_denial(429, &d);
	zassert_not_null(d.body);
	zassert_str_equal(d.body, "Too many wrong passwords, try again in a minute\n");
	zassert_is_null(d.www_authenticate);
}

ZTEST(web_access, test_pause_starts_a_fresh_count)
{
	for (int i = 0; i < 5; i++) {
		(void)home(AUTH_BAD, T0);
	}
	int64_t t = T0 + 60000;

	for (int i = 0; i < 4; i++) {
		zassert_equal(home(AUTH_BAD, t), 401, "try %d after the pause", i + 1);
	}
	zassert_equal(home(AUTH_OK, t), 0, "4 wrong since the pause: no new pause");
}

ZTEST(web_access, test_success_resets_the_count)
{
	for (int i = 0; i < 4; i++) {
		zassert_equal(home(AUTH_BAD, T0), 401);
	}
	zassert_equal(home(AUTH_OK, T0), 0);
	for (int i = 0; i < 4; i++) {
		zassert_equal(home(AUTH_BAD, T0), 401);
	}
	zassert_equal(home(AUTH_OK, T0), 0, "4 + 4 wrong around a success: no pause");
}

ZTEST(web_access, test_no_credentials_do_not_count)
{
	for (int i = 0; i < 10; i++) {
		zassert_equal(home(NULL, T0), 401);
	}
	zassert_equal(home(AUTH_OK, T0), 0, "the browser's first request carries no login");
}

ZTEST_SUITE(web_access, NULL, NULL, before, NULL, NULL);

/* ---- API token ---- */

#define TOKEN SECRET_TOKEN

static int api(bool setup, bool ap, const char *auth, int64_t now, const char *token)
{
	struct node_web_req r = {
		.setup = setup, .from_setup_ap = ap, .authorization = auth, .now_ms = now};

	return node_web_api_access(&b, &r, token);
}

static int api_home(const char *auth, int64_t now)
{
	return api(false, false, auth, now, TOKEN);
}

ZTEST(web_api, test_right_token_opens_any_scheme_case)
{
	zassert_equal(api_home("Bearer " TOKEN, T0), 0);
	zassert_equal(api_home("bearer " TOKEN, T0), 0);
	zassert_equal(api_home("BEARER " TOKEN, T0), 0);
}

ZTEST(web_api, test_never_on_the_setup_ap)
{
	zassert_equal(api(true, true, "Bearer " TOKEN, T0, TOKEN), 403);
}

ZTEST(web_api, test_no_token_means_api_off)
{
	struct node_web_denial d;

	zassert_equal(api(false, false, "Bearer " TOKEN, T0, ""), 403);
	node_web_api_denial(403, &d);
	zassert_not_null(d.body);
	zassert_str_equal(d.body, "API off: make a token on the Access tab");
	zassert_is_null(d.www_authenticate);
}

ZTEST(web_api, test_bad_or_missing_bearer_asks)
{
	struct node_web_denial d;

	zassert_equal(api_home(NULL, T0), 401);
	zassert_equal(api_home("Bearer fedcba9876543210fedcba9876543210", T0), 401);
	zassert_equal(api_home("Bearer " TOKEN "0", T0), 401, "longer");
	zassert_equal(api_home("Basic " TOKEN, T0), 401, "wrong scheme");
	node_web_api_denial(401, &d);
	zassert_not_null(d.body);
	zassert_str_equal(d.body, "API token required: Authorization: Bearer <token>");
	zassert_not_null(d.www_authenticate);
	zassert_str_equal(d.www_authenticate, "Bearer realm=\"zled\"");
}

ZTEST(web_api, test_five_wrong_tokens_pause_sixty_seconds)
{
	struct node_web_denial d;

	for (int i = 0; i < 5; i++) {
		zassert_equal(api_home("Bearer nope", T0), 401, "try %d", i + 1);
	}
	zassert_equal(api_home("Bearer " TOKEN, T0 + 59999), 429);
	zassert_equal(api_home("Bearer " TOKEN, T0 + 60000), 0);
	node_web_api_denial(429, &d);
	zassert_not_null(d.body);
	zassert_str_equal(d.body, "too many wrong tokens, try again in a minute");
}

ZTEST(web_api, test_missing_header_does_not_count)
{
	for (int i = 0; i < 10; i++) {
		zassert_equal(api_home(NULL, T0), 401);
	}
	zassert_equal(api_home("Bearer " TOKEN, T0), 0);
}

ZTEST(web_api, test_success_resets_the_count)
{
	for (int i = 0; i < 4; i++) {
		(void)api_home("Bearer nope", T0);
	}
	zassert_equal(api_home("Bearer " TOKEN, T0), 0);
	for (int i = 0; i < 4; i++) {
		zassert_equal(api_home("Bearer nope", T0), 401);
	}
	zassert_equal(api_home("Bearer " TOKEN, T0), 0);
}

ZTEST(web_api, test_basic_header_neither_passes_nor_counts)
{
	for (int i = 0; i < 5; i++) {
		zassert_equal(api_home(AUTH_OK, T0), 401, "Basic %d", i + 1);
	}
	zassert_equal(api_home("Basic " TOKEN, T0), 401);
	zassert_equal(api_home("Bearer " TOKEN, T0), 0, "6 Basic headers: no pause");
}

ZTEST_SUITE(web_api, NULL, NULL, before, NULL, NULL);

/* ---- /alive ---- */

ZTEST(web_alive, test_boot_id_is_16_hex)
{
	char id[17];

	memset(id, 'X', sizeof(id));
	node_web_boot_id(id, sizeof(id), 0xdeadbeefU, 0x2aU);
	zassert_str_equal(id, "deadbeef0000002a");
	node_web_boot_id(id, sizeof(id), 0U, 0xFFFFFFFFU);
	zassert_str_equal(id, "00000000ffffffff");
}

ZTEST_SUITE(web_alive, NULL, NULL, NULL, NULL, NULL);

/* ---- review round 1: setup AP by address, API JSON errors, handler statuses ---- */

ZTEST(web_alive, test_setup_ap_needs_ap_local_address)
{
	static const uint8_t ap[4] = {192, 168, 4, 1};
	static const uint8_t lan[4] = {192, 168, 10, 5};
	static const uint8_t phone[4] = {192, 168, 4, 20};
	static const uint8_t other[4] = {192, 168, 5, 20};

	zassert_true(node_web_from_setup_ap(phone, ap));
	zassert_false(node_web_from_setup_ap(phone, lan), "a home LAN that is 192.168.4.0/24");
	zassert_false(node_web_from_setup_ap(other, ap));
	zassert_false(node_web_from_setup_ap(ap, lan));
}

ZTEST(web_alive, test_json_error_is_json_escaped)
{
	char buf[96];

	zassert_true(node_web_json_error(buf, sizeof(buf), "Bearer <token> \"x\"\\") > 0);
	zassert_str_equal(buf, "{\"error\":\"Bearer <token> \\\"x\\\"\\\\\"}");
	zassert_equal(node_web_json_error(buf, sizeof(buf), "a\nb\x01"),
		      (int)strlen("{\"error\":\"a\\nb\\u0001\"}"));
	zassert_str_equal(buf, "{\"error\":\"a\\nb\\u0001\"}");
}

ZTEST(web_alive, test_json_error_too_small_is_bounded)
{
	static struct {
		char b[8];
		unsigned char post[8];
	} w;

	memset(&w, 0x5A, sizeof(w));
	zassert_true(node_web_json_error(w.b, sizeof(w.b), "too long a message") < 0);
	zassert_true(strlen(w.b) < sizeof(w.b));
	for (size_t i = 0; i < sizeof(w.post); i++) {
		zassert_equal(w.post[i], 0x5A);
	}
}

ZTEST(web_alive, test_handler_status_normalised)
{
	zassert_equal(node_web_status_norm(200), 200);
	zassert_equal(node_web_status_norm(204), 204);
	zassert_equal(node_web_status_norm(100), 100);
	zassert_equal(node_web_status_norm(599), 599);
	zassert_equal(node_web_status_norm(600), 500);
	zassert_equal(node_web_status_norm(99), 500);
	zassert_equal(node_web_status_norm(0), 500);
	zassert_equal(node_web_status_norm(-5), 500, "a negative errno");
}

ZTEST(web_alive, test_status_body)
{
	zassert_false(node_web_status_has_body(204));
	zassert_false(node_web_status_has_body(304));
	zassert_true(node_web_status_has_body(200));
	zassert_true(node_web_status_has_body(401));
	zassert_true(node_web_status_has_body(500));
}
