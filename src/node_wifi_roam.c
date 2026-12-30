/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Network choice and Roaming by signal (SPEC-0003, ADR-0004): pure decisions, no driver calls;
 * plus the `node/roam*` Fields. node_wifi.c carries the steps out.
 */

#include <string.h>
#include <zephyr/sys/util.h>
#include <node/config.h>
#include <node/wifi_roam.h>

BUILD_ASSERT(CONFIG_NODE_WIFI_CANDIDATES_MAX <= 32, "tried is a 32-bit mask");
BUILD_ASSERT(CONFIG_NODE_WIFI_CANDIDATES_MAX <= INT8_MAX, "slot indexes are int8_t");

/* Smoothing: each sample moves the average by 1/4 of the difference. */
#define EWMA_SCALE 16
#define EWMA_SHIFT_DIV 4

void node_roam_init(struct node_roam *r)
{
	memset(r, 0, sizeof(*r));
	r->cur = -1;
	r->prev = -1;
	r->target = -1;
	r->last_switch_ms = INT64_MIN;
}

void node_roam_scan_begin(struct node_roam *r)
{
	r->gen++;
}

static bool same_ssid(const struct node_roam_cand *c, const char *ssid, size_t len)
{
	return strlen(c->ssid) == len && memcmp(c->ssid, ssid, len) == 0;
}

static void smooth(struct node_roam_cand *c, int8_t rssi)
{
	c->ewma += (rssi * EWMA_SCALE - c->ewma) / EWMA_SHIFT_DIV;
}

/* A free slot, or the oldest one that is neither connected nor being connected. */
static int slot_for_new(const struct node_roam *r)
{
	int old = -1;

	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (!r->c[i].used) {
			return i;
		}
	}
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (i == r->cur || i == r->target || i == r->prev) {
			continue;
		}
		if (old < 0 || r->c[i].seen_ms < r->c[old].seen_ms) {
			old = i;
		}
	}
	return old;
}

int node_roam_seen(struct node_roam *r, const char *ssid, size_t ssid_len, const uint8_t *bssid,
		   int8_t rssi, uint8_t channel, int64_t now)
{
	struct node_roam_cand *c;
	int idx = -1;

	if (ssid == NULL || bssid == NULL || ssid_len == 0 || ssid_len > NODE_ROAM_SSID_MAX) {
		return -1;
	}
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (r->c[i].used && same_ssid(&r->c[i], ssid, ssid_len) &&
		    memcmp(r->c[i].bssid, bssid, NODE_ROAM_BSSID_LEN) == 0) {
			idx = i;
			break;
		}
	}
	if (idx < 0) {
		idx = slot_for_new(r);
		if (idx < 0) {
			return -1;
		}
		c = &r->c[idx];
		memset(c, 0, sizeof(*c));
		memcpy(c->ssid, ssid, ssid_len);
		memcpy(c->bssid, bssid, NODE_ROAM_BSSID_LEN);
		c->used = true;
		c->ewma = rssi * EWMA_SCALE;
	} else {
		c = &r->c[idx];
		smooth(c, rssi);
	}
	c->rssi = rssi;
	c->channel = channel;
	c->gen = r->gen;
	c->seen_ms = now;
	return idx;
}

void node_roam_link_rssi(struct node_roam *r, int8_t rssi)
{
	if (r->cur >= 0) {
		r->c[r->cur].rssi = rssi;
		smooth(&r->c[r->cur], rssi);
	}
}

int node_roam_ewma_dbm(const struct node_roam_cand *c)
{
	return c->ewma >= 0 ? c->ewma / EWMA_SCALE : -((-c->ewma + EWMA_SCALE - 1) / EWMA_SCALE);
}

static bool visible(const struct node_roam *r, int i)
{
	return r->c[i].used && r->c[i].gen == r->gen;
}

/* The strongest Candidate of the last scan not yet tried in this attempt; marks it target. */
static struct node_roam_step pick(struct node_roam *r)
{
	int best = -1;

	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (!visible(r, i) || (r->tried & BIT(i))) {
			continue;
		}
		if (best < 0 || r->c[i].ewma > r->c[best].ewma) {
			best = i;
		}
	}
	if (best < 0) {
		r->target = -1;
		return (struct node_roam_step){.act = NODE_ROAM_RETRY_LATER, .idx = -1};
	}
	r->tried |= BIT(best);
	r->target = best;
	return (struct node_roam_step){.act = NODE_ROAM_CONNECT, .idx = best};
}

struct node_roam_step node_roam_attempt(struct node_roam *r)
{
	r->cur = -1;
	r->prev = -1;
	r->switching = false;
	r->tried = 0;
	return pick(r);
}

static void reset_better(struct node_roam *r, int keep)
{
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (i != keep) {
			r->c[i].better = 0;
		}
	}
}

struct node_roam_step node_roam_scan_done(struct node_roam *r, const struct node_roam_params *p,
					  int64_t now)
{
	const struct node_roam_step none = {.act = NODE_ROAM_NONE, .idx = -1};
	int32_t cur_e, need;
	int best = -1;

	if (!p->enable || r->cur < 0 || r->target >= 0) {
		reset_better(r, -1);
		return none;
	}
	cur_e = r->c[r->cur].ewma;
	if (cur_e >= p->threshold * EWMA_SCALE) {
		reset_better(r, -1);
		return none;
	}
	need = cur_e + p->hysteresis * EWMA_SCALE;
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (i == r->cur || !visible(r, i) || now < r->c[i].blocked_until ||
		    r->c[i].ewma < need) {
			continue;
		}
		if (best < 0 || r->c[i].ewma > r->c[best].ewma) {
			best = i;
		}
	}
	reset_better(r, best);
	if (best < 0) {
		return none;
	}
	if (r->c[best].better < UINT8_MAX) {
		r->c[best].better++;
	}
	/* The count goes on during hold-down: the rule held for all those scans. */
	if (r->c[best].better < p->confirm_scans ||
	    (r->last_switch_ms != INT64_MIN &&
	     now - r->last_switch_ms < (int64_t)p->hold_down_s * 1000)) {
		return none;
	}
	r->c[best].better = 0;
	r->c[best].switches++;
	r->last_switch_ms = now;
	r->prev = r->cur;
	r->cur = -1;
	r->target = best;
	r->switching = true;
	r->tried = BIT(r->prev) | BIT(best);
	return (struct node_roam_step){.act = NODE_ROAM_SWITCH, .idx = best};
}

struct node_roam_step node_roam_failed(struct node_roam *r, const struct node_roam_params *p,
				       int64_t now)
{
	if (r->target >= 0 && r->c[r->target].fails < UINT16_MAX) {
		r->c[r->target].fails++;
	}
	if (r->switching && r->target >= 0 && r->prev >= 0) {
		r->c[r->target].blocked_until = now + (int64_t)p->hold_down_s * 1000;
		r->switching = false;
		r->target = r->prev;
		r->prev = -1;
		return (struct node_roam_step){.act = NODE_ROAM_CONNECT, .idx = r->target};
	}
	r->switching = false;
	r->prev = -1;
	return pick(r);
}

void node_roam_switch_aborted(struct node_roam *r)
{
	if (!r->switching) {
		return;
	}
	r->target = r->prev;
	node_roam_connected(r);
}

void node_roam_connected(struct node_roam *r)
{
	r->cur = r->target;
	r->target = -1;
	r->prev = -1;
	r->switching = false;
	r->tried = 0;
}

void node_roam_adopt(struct node_roam *r, int idx)
{
	if (idx < 0 || idx >= CONFIG_NODE_WIFI_CANDIDATES_MAX || !r->c[idx].used) {
		return;
	}
	r->target = idx;
	node_roam_connected(r);
}

void node_roam_disconnected(struct node_roam *r)
{
	/* The disconnect of a switch is expected: the switch's connect result decides. */
	if (r->switching) {
		return;
	}
	r->cur = -1;
	r->target = -1;
	r->prev = -1;
}

bool node_roam_forget(struct node_roam *r, const char *ssid, size_t ssid_len)
{
	bool was_cur = false;

	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (!r->c[i].used || !same_ssid(&r->c[i], ssid, ssid_len)) {
			continue;
		}
		if (i == r->cur) {
			was_cur = true;
			r->cur = -1;
		}
		if (i == r->target) {
			r->target = -1;
			r->switching = false;
		}
		if (i == r->prev) {
			r->prev = -1;
		}
		memset(&r->c[i], 0, sizeof(r->c[i]));
	}
	return was_cur;
}

uint32_t node_roam_next_scan_ms(const struct node_roam *r, const struct node_roam_params *p)
{
	if (!p->enable || r->cur < 0) {
		return 0;
	}
	if (r->c[r->cur].ewma < p->threshold * EWMA_SCALE) {
		return (uint32_t)p->fast_scan_s * 1000U;
	}
	return (uint32_t)p->scan_s * 1000U;
}

/* --- Fields (SPEC-0003 D7) --- */

struct node_roam_cfg node_roam_cfg = {
	.roam = IS_ENABLED(CONFIG_NODE_WIFI_ROAM),
	.roam_rssi = CONFIG_NODE_WIFI_ROAM_THRESHOLD,
	.roam_hyst = CONFIG_NODE_WIFI_ROAM_HYSTERESIS,
	.roam_scan = CONFIG_NODE_WIFI_ROAM_SCAN_S,
	.roam_hold = CONFIG_NODE_WIFI_ROAM_HOLD_DOWN_S,
};

void node_roam_params_get(struct node_roam_params *p)
{
	*p = (struct node_roam_params){
		.enable = node_roam_cfg.roam,
		.threshold = node_roam_cfg.roam_rssi,
		.hysteresis = node_roam_cfg.roam_hyst,
		.scan_s = node_roam_cfg.roam_scan,
		.hold_down_s = node_roam_cfg.roam_hold,
		.fast_scan_s = CONFIG_NODE_WIFI_ROAM_FAST_SCAN_S,
		.confirm_scans = CONFIG_NODE_WIFI_ROAM_CONFIRM_SCANS,
	};
}

#define ROAM_FF (NODE_FF_SMP_WRITABLE | NODE_FF_NODE_KEY)

/* Not on the page yet (tab NULL): shell and SMP only. */
Z_NODE_FIELDS_DEFINE(0_, g12_roam, NULL, "Roaming", NODE_FG_GRID, NULL,
		     NODE_FIELD_BOOL("roam", "Roaming", node_roam_cfg.roam, ROAM_FF),
		     NODE_FIELD_INT("roam_rssi", "Switch below (dBm)", node_roam_cfg.roam_rssi,
				    -90, -50, ROAM_FF),
		     NODE_FIELD_UINT("roam_hyst", "Stronger by (dB)", node_roam_cfg.roam_hyst, 3,
				     20, ROAM_FF),
		     NODE_FIELD_UINT("roam_scan", "Scan every (s)", node_roam_cfg.roam_scan, 60,
				     3600, ROAM_FF),
		     NODE_FIELD_UINT("roam_hold", "Hold-down (s)", node_roam_cfg.roam_hold, 60,
				     3600, ROAM_FF));
