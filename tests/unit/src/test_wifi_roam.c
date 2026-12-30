/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Network choice and Roaming by signal (SPEC-0003 D2–D5, ADR-0004), with scripted scans. */

#include <string.h>
#include <zephyr/ztest.h>
#include <node/config.h>
#include <node/wifi_roam.h>

static struct node_roam r;
static struct node_roam_params p;

static const uint8_t A1[6] = {0xaa, 0, 0, 0, 0, 1};
static const uint8_t A2[6] = {0xaa, 0, 0, 0, 0, 2};
static const uint8_t B1[6] = {0xbb, 0, 0, 0, 0, 1};

static void before(void *f)
{
	ARG_UNUSED(f);
	node_roam_init(&r);
	p = (struct node_roam_params){
		.enable = true,
		.threshold = -70,
		.hysteresis = 8,
		.scan_s = 300,
		.hold_down_s = 600,
		.fast_scan_s = 60,
		.confirm_scans = 2,
	};
}

ZTEST_SUITE(node_wifi_roam, NULL, NULL, before, NULL, NULL);

static int seen(const char *ssid, const uint8_t *bssid, int8_t rssi, int64_t now)
{
	return node_roam_seen(&r, ssid, strlen(ssid), bssid, rssi, 6, now);
}

/* Not connected: scan, pick, connect. Returns the connected slot. */
static int connect_best(void)
{
	struct node_roam_step s = node_roam_attempt(&r);

	zassert_equal(s.act, NODE_ROAM_CONNECT);
	node_roam_connected(&r);
	return s.idx;
}

/* A Background scan where `cur` and `cand` show these RSSIs; returns the decision. */
static struct node_roam_step bg_scan(const uint8_t *cur, int8_t cur_rssi, const uint8_t *cand,
				     int8_t cand_rssi, int64_t now)
{
	node_roam_scan_begin(&r);
	seen("home", cur, cur_rssi, now);
	seen(cand == B1 ? "attic" : "home", cand, cand_rssi, now);
	return node_roam_scan_done(&r, &p, now);
}

ZTEST(node_wifi_roam, test_attempt_picks_the_strongest_candidate)
{
	node_roam_scan_begin(&r);
	int a = seen("home", A1, -75, 0);
	int b = seen("attic", B1, -50, 0);
	struct node_roam_step s = node_roam_attempt(&r);

	zassert_true(a >= 0 && b >= 0 && a != b);
	zassert_equal(s.act, NODE_ROAM_CONNECT);
	zassert_equal(s.idx, b);
}

ZTEST(node_wifi_roam, test_failed_connect_tries_the_next_then_retries_later)
{
	node_roam_scan_begin(&r);
	int a = seen("home", A1, -75, 0);
	int b = seen("attic", B1, -50, 0);
	struct node_roam_step s;

	s = node_roam_attempt(&r);
	zassert_equal(s.idx, b);
	s = node_roam_failed(&r, &p, 1000);
	zassert_equal(s.act, NODE_ROAM_CONNECT);
	zassert_equal(s.idx, a);
	s = node_roam_failed(&r, &p, 2000);
	zassert_equal(s.act, NODE_ROAM_RETRY_LATER);
	zassert_equal(r.c[a].fails, 1);
	zassert_equal(r.c[b].fails, 1);
}

ZTEST(node_wifi_roam, test_nothing_visible_retries_later)
{
	node_roam_scan_begin(&r);
	zassert_equal(node_roam_attempt(&r).act, NODE_ROAM_RETRY_LATER);
}

ZTEST(node_wifi_roam, test_only_candidates_of_the_last_scan_are_picked)
{
	node_roam_scan_begin(&r);
	seen("attic", B1, -40, 0);
	node_roam_scan_begin(&r);
	int a = seen("home", A1, -80, 1000);
	struct node_roam_step s = node_roam_attempt(&r);

	zassert_equal(s.idx, a, "B1 was not in the last scan");
}

ZTEST(node_wifi_roam, test_same_bssid_updates_its_row_and_smooths)
{
	node_roam_scan_begin(&r);
	int a = seen("home", A1, -60, 0);
	int a2 = seen("home", A1, -80, 10);

	zassert_equal(a, a2);
	zassert_equal(r.c[a].rssi, -80);
	/* first sample sets the average, then 1/4 of each step: -60 + (-20 / 4) = -65 */
	zassert_equal(node_roam_ewma_dbm(&r.c[a]), -65);
	zassert_equal(r.c[a].seen_ms, 10);
}

ZTEST(node_wifi_roam, test_two_aps_of_one_ssid_are_two_candidates)
{
	node_roam_scan_begin(&r);
	zassert_not_equal(seen("home", A1, -60, 0), seen("home", A2, -60, 0));
}

ZTEST(node_wifi_roam, test_bad_input_is_refused)
{
	zassert_equal(node_roam_seen(&r, NULL, 0, A1, -60, 1, 0), -1);
	zassert_equal(node_roam_seen(&r, "x", 1, NULL, -60, 1, 0), -1);
	zassert_equal(node_roam_seen(&r, "x", 0, A1, -60, 1, 0), -1);
	zassert_equal(node_roam_seen(&r, "x", NODE_ROAM_SSID_MAX + 1, A1, -60, 1, 0), -1);
}

ZTEST(node_wifi_roam, test_full_table_replaces_the_oldest_unconnected_row)
{
	uint8_t b[6] = {0xcc, 0, 0, 0, 0, 0};
	int cur;

	node_roam_scan_begin(&r);
	seen("home", A1, -50, 0); /* oldest, but connected below */
	cur = connect_best();
	for (int i = 1; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		b[5] = i;
		zassert_true(seen("attic", b, -90, i) >= 0);
	}
	b[5] = 0xff;
	int n = seen("attic", b, -90, 100);

	zassert_true(n >= 0);
	zassert_not_equal(n, cur, "the connected row stays");
	zassert_true(r.c[cur].used);
	/* the replaced row was the oldest non-connected one: seen at 1 */
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		zassert_true(!r.c[i].used || r.c[i].seen_ms != 1);
	}
}

ZTEST(node_wifi_roam, test_strong_link_never_switches)
{
	node_roam_scan_begin(&r);
	seen("home", A1, -60, 0);
	connect_best();
	for (int i = 1; i <= 5; i++) {
		zassert_equal(bg_scan(A1, -60, B1, -30, i * 1000000LL).act, NODE_ROAM_NONE);
	}
}

ZTEST(node_wifi_roam, test_weak_link_switches_after_confirm_scans)
{
	struct node_roam_step s;
	int b;

	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	s = bg_scan(A1, -80, B1, -60, 1000000);
	zassert_equal(s.act, NODE_ROAM_NONE, "one scan is not enough");
	s = bg_scan(A1, -80, B1, -60, 1300000);
	zassert_equal(s.act, NODE_ROAM_SWITCH);
	b = s.idx;
	zassert_mem_equal(r.c[b].bssid, B1, 6);
	zassert_equal(r.c[b].switches, 1);
	node_roam_connected(&r);
	zassert_equal(r.cur, b);
}

ZTEST(node_wifi_roam, test_hysteresis_is_required)
{
	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	/* -73 is 7 dB better: below the 8 dB hysteresis */
	for (int i = 1; i <= 4; i++) {
		zassert_equal(bg_scan(A1, -80, B1, -73, i * 1000000LL).act, NODE_ROAM_NONE);
	}
	/* 20 dB better: the first scan starts the count, the second switches */
	zassert_equal(bg_scan(A1, -80, B1, -60, 5000000).act, NODE_ROAM_NONE);
	zassert_equal(bg_scan(A1, -80, B1, -60, 6000000).act, NODE_ROAM_SWITCH);
}

ZTEST(node_wifi_roam, test_a_scan_that_breaks_the_rule_resets_the_count)
{
	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	zassert_equal(bg_scan(A1, -80, B1, -60, 1000000).act, NODE_ROAM_NONE);
	node_roam_scan_begin(&r);
	seen("home", A1, -80, 1100000); /* B1 not seen */
	zassert_equal(node_roam_scan_done(&r, &p, 1100000).act, NODE_ROAM_NONE);
	zassert_equal(bg_scan(A1, -80, B1, -60, 1200000).act, NODE_ROAM_NONE);
	zassert_equal(bg_scan(A1, -80, B1, -60, 1300000).act, NODE_ROAM_SWITCH);
}

ZTEST(node_wifi_roam, test_hold_down_between_switches)
{
	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	bg_scan(A1, -80, B1, -60, 1000000);
	zassert_equal(bg_scan(A1, -80, B1, -60, 1060000).act, NODE_ROAM_SWITCH);
	node_roam_connected(&r);
	/* now on B1, which got weak; A1 strong again: wait 600 s after the switch */
	for (int i = 1; i <= 20; i++) {
		node_roam_scan_begin(&r);
		seen("attic", B1, -85, 1060000 + i * 20000);
		seen("home", A1, -50, 1060000 + i * 20000);
		zassert_equal(node_roam_scan_done(&r, &p, 1060000 + i * 20000).act,
			      NODE_ROAM_NONE, "scan %d inside hold-down", i);
	}
	node_roam_scan_begin(&r);
	seen("attic", B1, -85, 1660000);
	seen("home", A1, -50, 1660000);
	zassert_equal(node_roam_scan_done(&r, &p, 1660000).act, NODE_ROAM_SWITCH);
}

ZTEST(node_wifi_roam, test_failed_switch_returns_and_blocks_the_target)
{
	struct node_roam_step s;
	int a, b;

	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	a = connect_best();
	bg_scan(A1, -80, B1, -60, 1000000);
	s = bg_scan(A1, -80, B1, -60, 1060000);
	zassert_equal(s.act, NODE_ROAM_SWITCH);
	b = s.idx;
	s = node_roam_failed(&r, &p, 1070000);
	zassert_equal(s.act, NODE_ROAM_CONNECT);
	zassert_equal(s.idx, a, "back to the previous Candidate");
	node_roam_connected(&r);
	zassert_equal(r.c[b].blocked_until, 1070000 + 600000);
	/* hold-down has passed (switch at 1060 s), but B1 is blocked until 1670 s */
	bg_scan(A1, -80, B1, -60, 1665000);
	zassert_equal(bg_scan(A1, -80, B1, -60, 1666000).act, NODE_ROAM_NONE);
	bg_scan(A1, -80, B1, -60, 1670000);
	zassert_equal(bg_scan(A1, -80, B1, -60, 1671000).act, NODE_ROAM_SWITCH);
}

ZTEST(node_wifi_roam, test_failed_return_after_a_failed_switch_tries_the_others)
{
	struct node_roam_step s;

	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	bg_scan(A1, -80, B1, -60, 1000000);
	s = bg_scan(A1, -80, B1, -60, 1060000);
	zassert_equal(s.act, NODE_ROAM_SWITCH);
	s = node_roam_failed(&r, &p, 1070000); /* back to A1 */
	zassert_equal(s.act, NODE_ROAM_CONNECT);
	s = node_roam_failed(&r, &p, 1080000); /* A1 failed too; B1 tried already */
	zassert_equal(s.act, NODE_ROAM_RETRY_LATER);
}

ZTEST(node_wifi_roam, test_a_blocked_candidate_is_still_used_to_reconnect)
{
	struct node_roam_step s;
	int b;

	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	bg_scan(A1, -80, B1, -60, 1000000);
	s = bg_scan(A1, -80, B1, -60, 1060000);
	b = s.idx;
	node_roam_failed(&r, &p, 1070000);
	node_roam_connected(&r);
	node_roam_disconnected(&r);
	node_roam_scan_begin(&r);
	seen("attic", B1, -60, 1100000);
	s = node_roam_attempt(&r);
	zassert_equal(s.act, NODE_ROAM_CONNECT);
	zassert_equal(s.idx, b, "blocking only stops switches");
}

ZTEST(node_wifi_roam, test_aborted_switch_stays_on_the_previous_candidate)
{
	struct node_roam_step s;
	int a;

	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	a = connect_best();
	bg_scan(A1, -80, B1, -60, 1000000);
	s = bg_scan(A1, -80, B1, -60, 1060000);
	zassert_equal(s.act, NODE_ROAM_SWITCH);
	node_roam_switch_aborted(&r);
	zassert_equal(r.cur, a);
	zassert_false(r.switching);
	zassert_equal(r.target, -1);
	node_roam_switch_aborted(&r); /* no switch: nothing changes */
	zassert_equal(r.cur, a);
}

ZTEST(node_wifi_roam, test_adopt_starts_roaming_from_an_existing_link)
{
	int a;

	node_roam_adopt(&r, 0); /* unused slot: ignored */
	zassert_equal(r.cur, -1);
	node_roam_adopt(&r, CONFIG_NODE_WIFI_CANDIDATES_MAX);
	zassert_equal(r.cur, -1);
	node_roam_scan_begin(&r);
	a = seen("home", A1, -80, 0);
	seen("attic", B1, -60, 0);
	node_roam_adopt(&r, a);
	zassert_equal(r.cur, a);
	zassert_equal(node_roam_scan_done(&r, &p, 1000).act, NODE_ROAM_NONE);
	zassert_equal(bg_scan(A1, -80, B1, -60, 2000).act, NODE_ROAM_SWITCH);
}

ZTEST(node_wifi_roam, test_disabled_never_scans_or_switches)
{
	p.enable = false;
	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	connect_best();
	zassert_equal(node_roam_next_scan_ms(&r, &p), 0);
	bg_scan(A1, -80, B1, -40, 1000000);
	zassert_equal(bg_scan(A1, -80, B1, -40, 2000000).act, NODE_ROAM_NONE);
}

ZTEST(node_wifi_roam, test_scan_interval_normal_fast_and_none)
{
	zassert_equal(node_roam_next_scan_ms(&r, &p), 0, "not connected");
	node_roam_scan_begin(&r);
	seen("home", A1, -60, 0);
	connect_best();
	zassert_equal(node_roam_next_scan_ms(&r, &p), 300000);
	node_roam_link_rssi(&r, -90);
	node_roam_link_rssi(&r, -90);
	node_roam_link_rssi(&r, -90);
	node_roam_link_rssi(&r, -90);
	zassert_true(node_roam_ewma_dbm(&r.c[r.cur]) < -70);
	zassert_equal(node_roam_next_scan_ms(&r, &p), 60000);
	node_roam_disconnected(&r);
	zassert_equal(node_roam_next_scan_ms(&r, &p), 0);
}

ZTEST(node_wifi_roam, test_forget_drops_rows_and_reports_the_connected_one)
{
	int b;

	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	seen("home", A2, -85, 0);
	b = seen("attic", B1, -60, 0);
	zassert_equal(connect_best(), b);
	zassert_false(node_roam_forget(&r, "home", 4));
	zassert_false(r.c[0].used && !strcmp(r.c[0].ssid, "home"));
	zassert_true(node_roam_forget(&r, "attic", 5));
	zassert_equal(r.cur, -1);
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		zassert_false(r.c[i].used);
	}
}

ZTEST(node_wifi_roam, test_ssid_compare_is_exact)
{
	node_roam_scan_begin(&r);
	seen("home", A1, -80, 0);
	zassert_false(node_roam_forget(&r, "hom", 3));
	zassert_true(r.c[0].used);
}

/* --- Fields (SPEC-0003 D7, R3) --- */

ZTEST(node_wifi_roam, test_fields_have_kconfig_defaults_and_ranges)
{
	struct node_roam_params q;

	node_roam_params_get(&q);
	zassert_equal(q.enable, IS_ENABLED(CONFIG_NODE_WIFI_ROAM));
	zassert_equal(q.threshold, CONFIG_NODE_WIFI_ROAM_THRESHOLD);
	zassert_equal(q.hysteresis, CONFIG_NODE_WIFI_ROAM_HYSTERESIS);
	zassert_equal(q.scan_s, CONFIG_NODE_WIFI_ROAM_SCAN_S);
	zassert_equal(q.hold_down_s, CONFIG_NODE_WIFI_ROAM_HOLD_DOWN_S);
	zassert_equal(q.fast_scan_s, CONFIG_NODE_WIFI_ROAM_FAST_SCAN_S);
	zassert_equal(q.confirm_scans, CONFIG_NODE_WIFI_ROAM_CONFIRM_SCANS);

	zassert_equal(CONFIG_NODE_WIFI_ROAM_THRESHOLD, -70);
	zassert_equal(CONFIG_NODE_WIFI_ROAM_HYSTERESIS, 8);
	zassert_equal(CONFIG_NODE_WIFI_ROAM_SCAN_S, 300);
	zassert_equal(CONFIG_NODE_WIFI_ROAM_HOLD_DOWN_S, 600);
	zassert_equal(CONFIG_NODE_WIFI_ROAM_FAST_SCAN_S, 60);
	zassert_equal(CONFIG_NODE_WIFI_ROAM_CONFIRM_SCANS, 2);

	static const struct {
		const char *key;
		int32_t min, max;
	} want[] = {
		{"roam_rssi", -90, -50},
		{"roam_hyst", 3, 20},
		{"roam_scan", 60, 3600},
		{"roam_hold", 60, 3600},
	};
	for (size_t i = 0; i < ARRAY_SIZE(want); i++) {
		const struct node_field *f = node_field_find(want[i].key);

		zassert_not_null(f, "%s", want[i].key);
		zassert_equal(f->min, want[i].min, "%s", want[i].key);
		zassert_equal(f->max, want[i].max, "%s", want[i].key);
		zassert_true(f->flags & NODE_FF_SMP_WRITABLE, "%s", want[i].key);
		zassert_true(f->flags & NODE_FF_NODE_KEY, "%s", want[i].key);
	}
	zassert_not_null(node_field_find("roam"));
	zassert_true(node_field_find("roam")->flags & NODE_FF_NODE_KEY);
}

ZTEST(node_wifi_roam, test_set_reaches_the_params)
{
	struct node_roam_params q;

	zassert_ok(node_config_set("roam_rssi", "-75"));
	zassert_ok(node_config_set("roam", "0"));
	node_roam_params_get(&q);
	zassert_equal(q.threshold, -75);
	zassert_false(q.enable);
	zassert_equal(node_config_set("roam_rssi", "-49"), -ERANGE);
	zassert_ok(node_config_set("roam_rssi", "-70"));
	zassert_ok(node_config_set("roam", "1"));
}
