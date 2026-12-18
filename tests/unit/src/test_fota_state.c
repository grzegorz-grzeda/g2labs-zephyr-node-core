/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * FOTA seams added by the module (ISSUE-0005): the run state behind node_fota_status() and the
 * Firmware tab, the image URL check before a pull, and when the running image is confirmed.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/fota.h>

#include "node_fota_state.h"

ZTEST_SUITE(fota_state, NULL, NULL, NULL, NULL, NULL);
ZTEST_SUITE(fota_url, NULL, NULL, NULL, NULL, NULL);
ZTEST_SUITE(fota_confirm, NULL, NULL, NULL, NULL, NULL);

static struct node_fota_status get(const struct node_fota_state *s)
{
	struct node_fota_status st;

	memset(&st, 0xa5, sizeof(st)); /* nothing left over from the caller */
	node_fota_state_get(s, &st);
	return st;
}

/* ---- run state ---- */

ZTEST(fota_state, test_fresh_state_is_idle_at_zero_without_error)
{
	struct node_fota_state s = {0};
	struct node_fota_status st = get(&s);

	zassert_equal(st.state, NODE_FOTA_IDLE);
	zassert_equal(st.pct, 0);
	zassert_str_equal(st.err, "");
}

ZTEST(fota_state, test_start_makes_it_busy_and_second_start_is_ebusy)
{
	struct node_fota_state s = {0};

	zassert_ok(node_fota_state_start(&s));
	zassert_equal(get(&s).state, NODE_FOTA_DOWNLOADING);
	zassert_equal(get(&s).pct, 0);
	zassert_equal(node_fota_state_start(&s), -EBUSY, "one pull at a time");
	zassert_equal(get(&s).state, NODE_FOTA_DOWNLOADING, "the running pull goes on");
}

ZTEST(fota_state, test_progress_counts_up_and_never_back)
{
	struct node_fota_state s = {0};

	zassert_ok(node_fota_state_start(&s));
	node_fota_state_progress(&s, 10);
	zassert_equal(get(&s).pct, 10);
	node_fota_state_progress(&s, 55);
	zassert_equal(get(&s).pct, 55);
	node_fota_state_progress(&s, 40);
	zassert_equal(get(&s).pct, 55, "a lower value is ignored");
	node_fota_state_progress(&s, -3);
	zassert_equal(get(&s).pct, 55, "a negative value is ignored");
	node_fota_state_progress(&s, 250);
	zassert_equal(get(&s).pct, 100, "clamped to 100");
	zassert_equal(get(&s).state, NODE_FOTA_DOWNLOADING, "100 %% is not done yet");
}

ZTEST(fota_state, test_progress_outside_a_run_is_ignored)
{
	struct node_fota_state s = {0};

	node_fota_state_progress(&s, 30);
	zassert_equal(get(&s).state, NODE_FOTA_IDLE);
	zassert_equal(get(&s).pct, 0);
}

ZTEST(fota_state, test_failure_keeps_error_text_and_frees_the_slot)
{
	struct node_fota_state s = {0};
	struct node_fota_status st;

	zassert_ok(node_fota_state_start(&s));
	node_fota_state_progress(&s, 20);
	node_fota_state_fail(&s, "HTTP 404");
	st = get(&s);
	zassert_equal(st.state, NODE_FOTA_FAILED);
	zassert_str_equal(st.err, "HTTP 404");

	/* Not busy any more: the owner may try again; the new run starts clean. */
	zassert_ok(node_fota_state_start(&s));
	st = get(&s);
	zassert_equal(st.state, NODE_FOTA_DOWNLOADING);
	zassert_equal(st.pct, 0, "a new run counts from 0");
	zassert_str_equal(st.err, "", "the old error is gone");
}

ZTEST(fota_state, test_long_error_text_is_cut_and_terminated)
{
	struct node_fota_state s = {0};
	char longer[NODE_FOTA_ERR_MAX + 20];
	struct node_fota_status st;

	memset(longer, 'e', sizeof(longer) - 1);
	longer[sizeof(longer) - 1] = '\0';
	zassert_ok(node_fota_state_start(&s));
	node_fota_state_fail(&s, longer);
	st = get(&s);
	zassert_equal(st.state, NODE_FOTA_FAILED);
	zassert_equal(strlen(st.err), NODE_FOTA_ERR_MAX - 1);
	zassert_equal(strncmp(st.err, longer, NODE_FOTA_ERR_MAX - 1), 0);
}

ZTEST(fota_state, test_failure_without_text_has_empty_error)
{
	struct node_fota_state s = {0};

	zassert_ok(node_fota_state_start(&s));
	node_fota_state_fail(&s, NULL);
	zassert_equal(get(&s).state, NODE_FOTA_FAILED);
	zassert_str_equal(get(&s).err, "");
}

ZTEST(fota_state, test_failure_when_idle_is_ignored)
{
	struct node_fota_state s = {0};

	node_fota_state_fail(&s, "late");
	zassert_equal(get(&s).state, NODE_FOTA_IDLE);
	zassert_str_equal(get(&s).err, "");
}

/* The image is written and the Node restarts: no second pull in that window. */
ZTEST(fota_state, test_done_is_full_and_refuses_a_new_start)
{
	struct node_fota_state s = {0};

	zassert_ok(node_fota_state_start(&s));
	node_fota_state_progress(&s, 97);
	node_fota_state_done(&s);
	zassert_equal(get(&s).state, NODE_FOTA_DONE);
	zassert_equal(get(&s).pct, 100);
	zassert_str_equal(get(&s).err, "");
	zassert_equal(node_fota_state_start(&s), -EBUSY);
	node_fota_state_fail(&s, "late");
	zassert_equal(get(&s).state, NODE_FOTA_DONE, "a late failure does not undo it");
}

/* ---- image URL check ---- */

static void url_ok(const char *url)
{
	const char *err = "untouched";

	zassert_ok(node_fota_url_check(url, &err), "%s: %s", url, err);
}

/* Rejected with a message that contains `word`. */
static void url_bad(const char *url, const char *word)
{
	const char *err = NULL;

	zassert_equal(node_fota_url_check(url, &err), -EINVAL, "%s", url ? url : "(null)");
	zassert_not_null(err, "%s: no message", url ? url : "(null)");
	zassert_true(err[0] != '\0', "empty message");
	zassert_not_null(strstr(err, word), "%s: \"%s\" lacks \"%s\"", url ? url : "(null)",
			 err, word);
}

ZTEST(fota_url, test_plain_http_urls_pass)
{
	url_ok("http://ha.home.arpa:8123/local/zled.bin");
	url_ok("http://10.0.20.2/a/b/c.bin");
	url_ok("http://host");
}

ZTEST(fota_url, test_empty_or_missing_url_is_rejected)
{
	url_bad("", "URL");
	url_bad(NULL, "URL");
}

/* No TLS in the module: say so, not just "invalid". */
ZTEST(fota_url, test_https_is_rejected_naming_tls)
{
	url_bad("https://ha.home.arpa/local/zled.bin", "TLS");
}

ZTEST(fota_url, test_other_schemes_and_missing_host_are_rejected)
{
	url_bad("ftp://host/x.bin", "http://");
	url_bad("ha.home.arpa/local/zled.bin", "http://");
	url_bad("http:///x.bin", "host");
}

/* The fw_url Field holds 127 chars: one more cannot have come from it. */
ZTEST(fota_url, test_url_length_limit_is_the_field_size)
{
	char u[130];

	memcpy(u, "http://h/", 9);
	memset(u + 9, 'p', 127 - 9);
	u[127] = '\0';
	zassert_equal(strlen(u), 127);
	url_ok(u);
	u[127] = 'p';
	u[128] = '\0';
	url_bad(u, "long");
}

/* ---- image confirmation ---- */

ZTEST(fota_confirm, test_confirmation_policy_table)
{
	static const struct {
		bool mqtt, wifi, broker, due;
	} cases[] = {
		/* With MQTT: the first broker connection confirms (zled ADR-0004). */
		{true, false, false, false},
		{true, true, false, false}, /* Wi-Fi alone is not enough */
		{true, true, true, true},
		{true, false, true, true},  /* broker up implies the network works */
		/* Without MQTT: Wi-Fi up (L4 connected) confirms. */
		{false, false, false, false},
		{false, true, false, true},
		{false, false, true, false}, /* no MQTT: a broker flag means nothing */
		{false, true, true, true},
	};

	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		zassert_equal(node_confirm_due(cases[i].mqtt, cases[i].wifi, cases[i].broker),
			      cases[i].due, "case %zu: mqtt %d wifi %d broker %d", i,
			      cases[i].mqtt, cases[i].wifi, cases[i].broker);
	}
}

/* Review round 1: an already confirmed image is never written again; a failed write keeps the
 * revert timer armed (else a broken confirm leaves an unconfirmed image with no rollback). */
ZTEST(fota_confirm, test_confirmation_action_table)
{
	static const struct {
		bool confirmed, due;
		enum node_confirm_action want;
	} cases[] = {
		{false, false, NODE_CONFIRM_NONE},
		{false, true, NODE_CONFIRM_WRITE},
		{true, false, NODE_CONFIRM_NONE},
		{true, true, NODE_CONFIRM_NONE}, /* already confirmed: no flash write */
	};

	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		zassert_equal(node_confirm_action(cases[i].confirmed, cases[i].due),
			      cases[i].want, "case %zu: confirmed %d due %d", i,
			      cases[i].confirmed, cases[i].due);
	}
}

ZTEST(fota_confirm, test_failed_confirm_write_keeps_revert_timer)
{
	zassert_false(node_confirm_keep_timer(0), "written: the timer goes");
	zassert_true(node_confirm_keep_timer(-EIO));
	zassert_true(node_confirm_keep_timer(-EINVAL));
	zassert_true(node_confirm_keep_timer(1), "any non-zero rc is a failure");
}

/* ---- download completion ---- */

ZTEST_SUITE(fota_finish, NULL, NULL, NULL, NULL, NULL);

#define HDR 24 /* MCUboot image header bytes checked before writing (magic .. version) */

static void finish_bad(size_t hdr, size_t done, size_t clen, size_t total)
{
	const char *why = NULL;

	zassert_equal(node_fota_finish_check(hdr, done, clen, total, &why), -EIO,
		      "hdr %zu done %zu clen %zu total %zu", hdr, done, clen, total);
	zassert_not_null(why, "no reason");
	zassert_true(why[0] != '\0', "empty reason");
}

static void finish_ok(size_t hdr, size_t done, size_t clen, size_t total)
{
	const char *why = NULL;

	zassert_ok(node_fota_finish_check(hdr, done, clen, total, &why),
		   "hdr %zu done %zu clen %zu total %zu: %s", hdr, done, clen, total,
		   why ? why : "");
}

ZTEST(fota_finish, test_body_shorter_than_header_fails)
{
	finish_bad(0, 0, 0, 0);    /* empty body */
	finish_bad(10, 10, 10, 0); /* short body, even if it matches its Content-Length */
	finish_bad(HDR - 1, HDR - 1, 0, 0);
}

ZTEST(fota_finish, test_early_close_with_content_length_fails)
{
	finish_bad(HDR, 400000, 500000, 0);
	finish_bad(HDR, 400000, 500000, 500000);
}

ZTEST(fota_finish, test_short_of_image_total_fails)
{
	finish_bad(HDR, 300000, 0, 500000); /* no Content-Length: the header's size counts */
}

ZTEST(fota_finish, test_no_content_length_but_full_image_passes)
{
	finish_ok(HDR, 500000, 0, 500000);
	finish_ok(HDR, 500100, 0, 500000); /* trailing bytes past the image: still whole */
}

ZTEST(fota_finish, test_exact_length_passes)
{
	finish_ok(HDR, 500000, 500000, 500000);
	finish_ok(HDR, 500000, 500000, 0); /* image size unknown, Content-Length met */
}

ZTEST(fota_finish, test_more_than_content_length_fails)
{
	finish_bad(HDR, 500001, 500000, 0); /* done must equal the Content-Length */
}

/* ---- HTTP pull vs SMP upload ---- */

ZTEST(fota_state, test_smp_upload_blocks_http_start_and_shows_its_phase)
{
	struct node_fota_state s = {0};

	node_fota_state_smp(&s, true);
	zassert_equal(get(&s).state, NODE_FOTA_SMP_UPLOAD);
	zassert_equal(node_fota_state_start(&s), -EBUSY, "no HTTP pull during an SMP upload");
	zassert_equal(get(&s).state, NODE_FOTA_SMP_UPLOAD);

	node_fota_state_smp(&s, false);
	zassert_equal(get(&s).state, NODE_FOTA_IDLE, "back to idle when SMP stops");
	zassert_ok(node_fota_state_start(&s), "a pull may start again");
}

ZTEST(fota_state, test_smp_stop_after_failed_pull_returns_to_idle)
{
	struct node_fota_state s = {0};

	zassert_ok(node_fota_state_start(&s));
	node_fota_state_fail(&s, "HTTP 404");
	node_fota_state_smp(&s, true);
	zassert_equal(get(&s).state, NODE_FOTA_SMP_UPLOAD);
	node_fota_state_smp(&s, false);
	zassert_equal(get(&s).state, NODE_FOTA_IDLE);
}

ZTEST(fota_state, test_smp_not_allowed_while_http_downloads)
{
	struct node_fota_state s = {0};

	zassert_true(node_fota_state_smp_allowed(&s), "idle: SMP may start");
	zassert_ok(node_fota_state_start(&s));
	zassert_false(node_fota_state_smp_allowed(&s), "a pull is writing the slot");
	node_fota_state_fail(&s, "timeout");
	zassert_true(node_fota_state_smp_allowed(&s), "failed pull: slot free again");
}
