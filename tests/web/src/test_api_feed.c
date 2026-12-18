/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * node_api_feed(): one API request, piece by piece, in its own state. Access is decided on the
 * first piece (headers come with it only); the body is gathered up to NODE_API_BODY_MAX. Two
 * requests in flight on the two HTTP clients never mix.
 */

#include <string.h>
#include <zephyr/ztest.h>

#include "node_web.h"
#include "web_fields.h"

#define TOKEN SECRET_TOKEN
#define T0    1000000

static struct node_web_backoff b;
static struct node_api_state sa, sb;
static uint8_t big[600];

static const struct node_web_req ok_req = {.authorization = "Bearer " TOKEN, .now_ms = T0};
static const struct node_web_req bad_req = {.authorization = "Bearer nope", .now_ms = T0};
static const struct node_web_req no_req = {.authorization = NULL, .now_ms = T0};
static const struct node_web_req ap_req = {
	.setup = true, .from_setup_ap = true, .authorization = "Bearer " TOKEN, .now_ms = T0};

static int feed(struct node_api_state *s, const struct node_web_req *r, const char *chunk,
		bool final)
{
	return node_api_feed(s, r, TOKEN, &b, (const uint8_t *)chunk, chunk ? strlen(chunk) : 0,
			     final);
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(&b, 0, sizeof(b));
	memset(&sa, 0, sizeof(sa));
	memset(&sb, 0, sizeof(sb));
	memset(big, 'x', sizeof(big));
}

ZTEST(api_feed, test_authorised_body_in_pieces)
{
	zassert_equal(feed(&sa, &ok_req, "{\"on\":", false), 0, "need more");
	/* Later pieces carry no headers. */
	zassert_equal(feed(&sa, &no_req, "true}", true), 1, "ready");
	zassert_equal(sa.len, strlen("{\"on\":true}"));
	zassert_str_equal(sa.body, "{\"on\":true}");
}

ZTEST(api_feed, test_interleaved_requests_do_not_mix)
{
	zassert_equal(feed(&sa, &ok_req, "{\"brightness\":", false), 0);
	zassert_equal(feed(&sb, &bad_req, "{\"on\":", false), 0);
	zassert_equal(feed(&sa, &no_req, "42", false), 0);
	zassert_equal(feed(&sb, &no_req, "false}", true), 401, "B: wrong token");
	zassert_equal(feed(&sa, &no_req, "}", true), 1, "A: authorised on its first piece");
	zassert_str_equal(sa.body, "{\"brightness\":42}");
}

ZTEST(api_feed, test_interleaved_api_off_or_setup_ap_forbidden)
{
	zassert_equal(feed(&sa, &ok_req, "{", false), 0);
	zassert_equal(feed(&sb, &ap_req, "{}", true), 403, "never on the setup AP");
	zassert_equal(feed(&sa, &no_req, "}", true), 1);
	zassert_str_equal(sa.body, "{}");
	zassert_equal(node_api_feed(&sb, &ok_req, "", &b, (const uint8_t *)"{}", 2, true), 403,
		      "no token: API off");
}

ZTEST(api_feed, test_body_limit)
{
	zassert_equal(node_api_feed(&sa, &ok_req, TOKEN, &b, big, 512, true), 1, "512 fits");
	zassert_equal(sa.len, 512);
	zassert_equal(sa.body[512], '\0');

	zassert_equal(node_api_feed(&sb, &ok_req, TOKEN, &b, big, 500, false), 0);
	zassert_equal(node_api_feed(&sb, &no_req, TOKEN, &b, big, 13, true), 413, "513 bytes");
}

ZTEST(api_feed, test_denied_before_too_large)
{
	zassert_equal(node_api_feed(&sa, &bad_req, TOKEN, &b, big, sizeof(big), true), 401);
}

ZTEST(api_feed, test_empty_body_is_ready)
{
	zassert_equal(node_api_feed(&sa, &ok_req, TOKEN, &b, NULL, 0, true), 1, "a GET");
	zassert_equal(sa.len, 0);
	zassert_str_equal(sa.body, "");
}

ZTEST(api_feed, test_denial_resets_for_next_request)
{
	zassert_equal(feed(&sa, &bad_req, "{\"on\":", false), 0);
	zassert_equal(feed(&sa, &no_req, "true}", true), 401);
	zassert_equal(feed(&sa, &ok_req, "{}", true), 1, "a new request, checked afresh");
	zassert_str_equal(sa.body, "{}", "nothing of the denied body left");
}

ZTEST(api_feed, test_too_large_resets_for_next_request)
{
	zassert_equal(node_api_feed(&sa, &ok_req, TOKEN, &b, big, sizeof(big), true), 413);
	zassert_equal(feed(&sa, &ok_req, "{}", true), 1);
	zassert_str_equal(sa.body, "{}");
}

ZTEST(api_feed, test_each_request_checked_on_its_own)
{
	zassert_equal(feed(&sa, &ok_req, "{}", true), 1);
	zassert_equal(feed(&sa, &no_req, "{}", true), 401, "the next request has no token");
}

ZTEST(api_feed, test_wrong_tokens_pause_across_requests)
{
	for (int i = 0; i < 5; i++) {
		zassert_equal(feed(&sa, &bad_req, "{}", true), 401, "try %d", i + 1);
	}
	zassert_equal(feed(&sa, &ok_req, "{}", true), 429);
}

ZTEST_SUITE(api_feed, NULL, NULL, before, NULL, NULL);
