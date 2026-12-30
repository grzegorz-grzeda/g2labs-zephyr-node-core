/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Wi-Fi network choice and Roaming by signal (SPEC-0003, ADR-0004): a pure decision table with
 * no driver calls. The Wi-Fi layer feeds it scan results and link events and carries out the
 * steps it returns. Time is passed in (uptime in ms), so tests script it.
 *
 * Only Candidates of Stored networks enter the table; the caller filters. With fewer than 2
 * Stored networks the caller keeps the old path (node_wifi_next()) and never calls this.
 */

#ifndef NODE_WIFI_ROAM_H_
#define NODE_WIFI_ROAM_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NODE_ROAM_SSID_MAX 32 /* IEEE 802.11, as WIFI_SSID_MAX_LEN */
#define NODE_ROAM_BSSID_LEN 6

#ifndef CONFIG_NODE_WIFI_CANDIDATES_MAX
#define CONFIG_NODE_WIFI_CANDIDATES_MAX 8
#endif

/* Roaming settings: the `node/roam*` Fields plus the Kconfig-only ones. */
struct node_roam_params {
	bool enable;           /* roam: Background scans and switches */
	int8_t threshold;      /* roam_rssi: switch only below this smoothed RSSI, dBm */
	uint8_t hysteresis;    /* roam_hyst: a Candidate must be this much stronger, dB */
	uint16_t scan_s;       /* roam_scan: Background scan interval */
	uint16_t hold_down_s;  /* roam_hold: minimum time between switches; failed-switch block */
	uint16_t fast_scan_s;  /* CONFIG_NODE_WIFI_ROAM_FAST_SCAN_S: interval while weak */
	uint8_t confirm_scans; /* CONFIG_NODE_WIFI_ROAM_CONFIRM_SCANS: scans in a row */
};

/* One visible access point of a Stored network; telemetry kept in RAM only. */
struct node_roam_cand {
	char ssid[NODE_ROAM_SSID_MAX + 1];
	uint8_t bssid[NODE_ROAM_BSSID_LEN];
	bool used;
	uint8_t channel;
	int8_t rssi;            /* last sample, dBm */
	int16_t ewma;           /* smoothed RSSI in 1/16 dBm */
	uint32_t gen;           /* scan generation it was last seen in */
	int64_t seen_ms;        /* uptime when last seen */
	int64_t blocked_until;  /* a failed switch to it: no switch to it before this */
	uint16_t fails;         /* failed connects */
	uint16_t switches;      /* Roaming switches to it */
	uint8_t better;         /* consecutive scans it met the switch rule */
};

struct node_roam {
	struct node_roam_cand c[CONFIG_NODE_WIFI_CANDIDATES_MAX];
	uint32_t gen;           /* current scan generation */
	int8_t cur;             /* connected Candidate, or -1 */
	int8_t prev;            /* during a switch: the Candidate we left, or -1 */
	int8_t target;          /* Candidate being connected, or -1 */
	bool switching;         /* target is a Roaming switch (failure returns to prev) */
	uint32_t tried;         /* bit per slot tried in this connect attempt */
	int64_t last_switch_ms; /* uptime of the last switch; INT64_MIN: none */
};

enum node_roam_action {
	NODE_ROAM_NONE,
	NODE_ROAM_CONNECT,     /* connect to Candidate idx (SSID + BSSID) */
	NODE_ROAM_SWITCH,      /* Roaming: disconnect, then connect to Candidate idx */
	NODE_ROAM_RETRY_LATER, /* no Candidate left: attempt again after NODE_WIFI_RETRY_MS */
};

struct node_roam_step {
	enum node_roam_action act;
	int idx;
};

void node_roam_init(struct node_roam *r);

/* A scan starts: results that follow belong to a new generation. */
void node_roam_scan_begin(struct node_roam *r);

/*
 * A scan result of a Stored network. Updates or adds its row; a full table replaces the oldest
 * row that is not connected or being connected. Returns the slot, or -1 (bad input, no slot).
 */
int node_roam_seen(struct node_roam *r, const char *ssid, size_t ssid_len, const uint8_t *bssid,
		   int8_t rssi, uint8_t channel, int64_t now);

/* RSSI of the connected link (interface status): smooths the current Candidate's signal. */
void node_roam_link_rssi(struct node_roam *r, int8_t rssi);

/*
 * Not connected, scan done: start a connect attempt. CONNECT the strongest Candidate seen in
 * this scan, or RETRY_LATER when none is.
 */
struct node_roam_step node_roam_attempt(struct node_roam *r);

/*
 * Connected, Background scan done: SWITCH to a Candidate when the rule holds (ADR-0004), else
 * NONE. A SWITCH counts as the switch (hold-down starts now).
 */
struct node_roam_step node_roam_scan_done(struct node_roam *r, const struct node_roam_params *p,
					  int64_t now);

/*
 * The connect to the target failed. A failed switch blocks the target for hold-down and
 * CONNECTs back to the previous Candidate; otherwise CONNECT the next untried Candidate of the
 * last scan, or RETRY_LATER.
 */
struct node_roam_step node_roam_failed(struct node_roam *r, const struct node_roam_params *p,
				       int64_t now);

/* The disconnect of a SWITCH could not be requested: still on the previous Candidate. */
void node_roam_switch_aborted(struct node_roam *r);

/* The connect to the target succeeded. */
void node_roam_connected(struct node_roam *r);

/*
 * Already connected to slot idx without node_roam_attempt() (a second network was added while
 * on the old path): Roaming starts from there. Ignored for a bad or unused slot.
 */
void node_roam_adopt(struct node_roam *r, int idx);

/* The link went down without a switch in progress. */
void node_roam_disconnected(struct node_roam *r);

/*
 * The Stored network was deleted: its rows go. Returns true when the connected Candidate was
 * one of them (the caller disconnects and selects again).
 */
bool node_roam_forget(struct node_roam *r, const char *ssid, size_t ssid_len);

/* Delay to the next Background scan: 0 = none (disabled or not connected). */
uint32_t node_roam_next_scan_ms(const struct node_roam *r, const struct node_roam_params *p);

/* Smoothed RSSI of a slot in dBm (rounded toward minus infinity). */
int node_roam_ewma_dbm(const struct node_roam_cand *c);

/* The `node/roam*` Fields, with Kconfig defaults (node_wifi_roam.c). */
struct node_roam_cfg {
	bool roam;
	int8_t roam_rssi;
	uint8_t roam_hyst;
	uint16_t roam_scan;
	uint16_t roam_hold;
};

extern struct node_roam_cfg node_roam_cfg;

/* The params from node_roam_cfg and Kconfig. */
void node_roam_params_get(struct node_roam_params *p);

#ifdef __cplusplus
}
#endif

#endif /* NODE_WIFI_ROAM_H_ */
