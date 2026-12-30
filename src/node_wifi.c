/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Auto-connect and Roaming (SPEC-0003, ADR-0004).
 *
 * 0 or 1 Stored network (zled wifi.c): on boot, and after any disconnect or failed attempt, ask
 * Zephyr's Wi-Fi management to connect to the stored networks; with none stored, open Setup
 * mode. Decisions: node_wifi_next(). No scans.
 *
 * 2 or more: each attempt scans, then connects by SSID + BSSID to the strongest Candidate;
 * while connected a Background scan feeds the switch rule. Decisions: <node/wifi_roam.h>.
 *
 * Every decision runs on the system work queue: the net_mgmt callback only stores scan results
 * and queues link events. `lock` guards the Candidate table and the mode, also for the page.
 * Lock order: lock, then scan_lock.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_credentials.h>
#include <zephyr/net/wifi_mgmt.h>
#include <node/wifi.h>
#include <node/wifi_roam.h>
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

/* Seconds the driver may take to associate with a Candidate. */
#define CONNECT_TIMEOUT_S 15

#define BSSID_FMT    "%02x:%02x:%02x:%02x:%02x:%02x"
#define BSSID_ARG(b) (b)[0], (b)[1], (b)[2], (b)[3], (b)[4], (b)[5]

enum link_ev {
	EV_CONNECT_OK,
	EV_CONNECT_FAIL,
	EV_DISCONNECT,
};

static struct net_mgmt_event_callback wifi_cb;
static void connect_handler(struct k_work *work);
static void bg_scan_handler(struct k_work *work);
static void scan_done_handler(struct k_work *work);
static void link_ev_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(connect_work, connect_handler);
static K_WORK_DELAYABLE_DEFINE(bg_scan_work, bg_scan_handler);
static K_WORK_DEFINE(scan_done_work, scan_done_handler);
static K_WORK_DEFINE(link_ev_work, link_ev_handler);
K_MSGQ_DEFINE(node_link_ev_q, sizeof(uint8_t), 8, 1);

static K_MUTEX_DEFINE(lock);
static struct node_roam roam;
static bool multi;           /* this link follows the Roaming path (2+ Stored networks) */
static bool connected;       /* the station is associated */
static bool attempt_pending; /* a connect attempt waits for the running scan */
static bool reselect;        /* the connected network was deleted: select again at once */

/* A memset() the compiler may not drop: the buffer held a password. */
static void wipe(void *p, size_t n)
{
	volatile uint8_t *v = p;

	while (n-- > 0) {
		*v++ = 0;
	}
}

/* --- scan results (net_mgmt thread writes, work queue and page read) --- */

static K_MUTEX_DEFINE(scan_lock);
static K_SEM_DEFINE(scan_sem, 0, 1);
static struct node_wifi_seen scan_buf[CONFIG_NODE_WIFI_SCAN_MAX];
static size_t scan_n, scan_fill;
static bool scanning;

/* Keeps the strongest CONFIG_NODE_WIFI_SCAN_MAX results, strongest first. */
static void scan_add(const struct wifi_scan_result *res)
{
	struct node_wifi_seen e = {0};
	size_t at;

	if (res->ssid_length == 0 || res->ssid_length > NODE_ROAM_SSID_MAX) {
		return; /* hidden network: nothing to connect to by name */
	}
	memcpy(e.ssid, res->ssid, res->ssid_length);
	memcpy(e.bssid, res->mac, MIN(res->mac_length, sizeof(e.bssid)));
	e.rssi = res->rssi;
	e.channel = res->channel;
	e.secured = res->security != WIFI_SECURITY_TYPE_NONE;

	k_mutex_lock(&scan_lock, K_FOREVER);
	for (at = 0; at < scan_fill && scan_buf[at].rssi >= e.rssi; at++) {
	}
	if (at < ARRAY_SIZE(scan_buf)) {
		size_t keep = MIN(scan_fill, ARRAY_SIZE(scan_buf) - 1);

		memmove(&scan_buf[at + 1], &scan_buf[at], (keep - at) * sizeof(scan_buf[0]));
		scan_buf[at] = e;
		if (scan_fill < ARRAY_SIZE(scan_buf)) {
			scan_fill++;
		}
	}
	k_mutex_unlock(&scan_lock);
}

/* 0 started, -EINPROGRESS one is running (its results come), else the request failed. */
static int scan_start(void)
{
	struct net_if *iface = net_if_get_wifi_sta();
	int rc;

	if (iface == NULL) {
		return -ENODEV;
	}
	k_mutex_lock(&scan_lock, K_FOREVER);
	if (scanning) {
		k_mutex_unlock(&scan_lock);
		return -EINPROGRESS;
	}
	scanning = true;
	scan_fill = 0;
	k_sem_reset(&scan_sem);
	k_mutex_unlock(&scan_lock);
	rc = net_mgmt(NET_REQUEST_WIFI_SCAN, iface, NULL, 0);
	if (rc != 0) {
		k_mutex_lock(&scan_lock, K_FOREVER);
		scanning = false;
		k_mutex_unlock(&scan_lock);
		LOG_WRN("scan request failed (%d)", rc);
	}
	return rc;
}

static void scan_finished(void)
{
	k_mutex_lock(&scan_lock, K_FOREVER);
	scan_n = scan_fill;
	scanning = false;
	k_mutex_unlock(&scan_lock);
	k_sem_give(&scan_sem);
	k_work_submit(&scan_done_work);
}

int node_wifi_scan_request(void)
{
	int rc = scan_start();

	return rc == -EINPROGRESS ? 0 : rc;
}

bool node_wifi_scan_busy(void)
{
	bool b;

	k_mutex_lock(&scan_lock, K_FOREVER);
	b = scanning;
	k_mutex_unlock(&scan_lock);
	return b;
}

int node_wifi_scan_results(struct node_wifi_seen *out, size_t max)
{
	size_t n;

	k_mutex_lock(&scan_lock, K_FOREVER);
	n = MIN(scan_n, max);
	memcpy(out, scan_buf, n * sizeof(*out));
	k_mutex_unlock(&scan_lock);
	return (int)n;
}

int node_wifi_prescan(k_timeout_t timeout)
{
	int rc = scan_start();

	if (rc != 0 && rc != -EINPROGRESS) {
		return rc;
	}
	return k_sem_take(&scan_sem, timeout);
}

/* --- Stored networks --- */

struct stored_list {
	char ssid[CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES][NODE_ROAM_SSID_MAX + 1];
	size_t n;
};

static void stored_cb(void *arg, const char *ssid, size_t len)
{
	struct stored_list *l = arg;

	if (l->n < ARRAY_SIZE(l->ssid) && len <= NODE_ROAM_SSID_MAX) {
		memcpy(l->ssid[l->n], ssid, len);
		l->ssid[l->n][len] = '\0';
		l->n++;
	}
}

static void stored_get(struct stored_list *l)
{
	memset(l, 0, sizeof(*l));
	wifi_credentials_for_each_ssid(stored_cb, l);
}

static bool stored_has(const struct stored_list *l, const char *ssid)
{
	for (size_t i = 0; i < l->n; i++) {
		if (strcmp(l->ssid[i], ssid) == 0) {
			return true;
		}
	}
	return false;
}

int node_wifi_stored_count(void)
{
	struct stored_list l;

	stored_get(&l);
	return (int)l.n;
}

/* --- old path (0/1 Stored network) --- */

static void act(enum node_wifi_action a)
{
	switch (a) {
	case NODE_WIFI_PROVISION:
		LOG_INF("no stored network: setup mode (or shell: wifi cred add ...)");
		node_provision_start();
		break;
	case NODE_WIFI_CONNECT:
		if (net_mgmt(NET_REQUEST_WIFI_CONNECT_STORED, net_if_get_wifi_sta(), NULL, 0)) {
			LOG_WRN("connect request failed, retrying");
			act(node_wifi_next(true, NODE_WIFI_EV_REQUEST_FAILED));
		}
		break;
	case NODE_WIFI_RETRY_LATER:
		k_work_reschedule(&connect_work, K_MSEC(NODE_WIFI_RETRY_MS));
		break;
	default:
		break;
	}
}

/* --- Roaming path (callers hold lock) --- */

static int request_connect(int idx)
{
	static struct wifi_credentials_personal cred; /* work queue only; wiped after use */
	const struct node_roam_cand *c = &roam.c[idx];
	struct wifi_connect_req_params p = {0};
	int rc;

	rc = wifi_credentials_get_by_ssid_personal_struct(c->ssid, strlen(c->ssid), &cred);
	if (rc != 0) {
		return rc;
	}
	p.ssid = (const uint8_t *)c->ssid;
	p.ssid_length = strlen(c->ssid);
	if (cred.password_len > 0 && cred.password_len <= WIFI_PSK_MAX_LEN) {
		p.psk = (const uint8_t *)cred.password;
		p.psk_length = cred.password_len;
	}
	p.security = cred.header.type <= WIFI_SECURITY_TYPE_MAX ? cred.header.type
								: WIFI_SECURITY_TYPE_NONE;
	p.mfp = WIFI_MFP_OPTIONAL;
	p.channel = c->channel != 0 ? c->channel : WIFI_CHANNEL_ANY;
	p.band = (c->channel != 0 && c->channel <= 14) ? WIFI_FREQ_BAND_2_4_GHZ
						       : WIFI_FREQ_BAND_UNKNOWN;
	memcpy(p.bssid, c->bssid, sizeof(p.bssid));
	p.timeout = CONNECT_TIMEOUT_S;
	LOG_INF("connecting to \"%s\" " BSSID_FMT " (%d dBm)", c->ssid, BSSID_ARG(c->bssid),
		c->rssi);
	rc = net_mgmt(NET_REQUEST_WIFI_CONNECT, net_if_get_wifi_sta(), &p, sizeof(p));
	wipe(&cred, sizeof(cred));
	return rc;
}

static void bg_scan_reschedule(void)
{
	struct node_roam_params p;
	uint32_t ms = 0;

	node_roam_params_get(&p);
	if (multi && connected && p.enable) {
		/* not in the table yet (adopted link): the next scan finds it */
		ms = roam.cur >= 0 ? node_roam_next_scan_ms(&roam, &p) : p.scan_s * 1000U;
	}
	if (ms == 0) {
		k_work_cancel_delayable(&bg_scan_work);
	} else {
		k_work_reschedule(&bg_scan_work, K_MSEC(ms));
	}
}

static void do_step(struct node_roam_step s)
{
	struct node_roam_params p;

	node_roam_params_get(&p);
	/* Each failed request consumes one Candidate; the bound is a safety net. */
	for (int guard = 0; guard <= CONFIG_NODE_WIFI_CANDIDATES_MAX + 1; guard++) {
		switch (s.act) {
		case NODE_ROAM_CONNECT:
			if (request_connect(s.idx) == 0) {
				return;
			}
			LOG_WRN("connect request failed");
			s = node_roam_failed(&roam, &p, k_uptime_get());
			continue;
		case NODE_ROAM_SWITCH: {
			const struct node_roam_cand *from = &roam.c[roam.prev];
			const struct node_roam_cand *to = &roam.c[s.idx];

			LOG_INF("roaming \"%s\" " BSSID_FMT " (%d dBm) -> \"%s\" " BSSID_FMT
				" (%d dBm)",
				from->ssid, BSSID_ARG(from->bssid), node_roam_ewma_dbm(from),
				to->ssid, BSSID_ARG(to->bssid), node_roam_ewma_dbm(to));
			if (net_mgmt(NET_REQUEST_WIFI_DISCONNECT, net_if_get_wifi_sta(), NULL, 0)) {
				LOG_WRN("disconnect request failed, staying");
				node_roam_switch_aborted(&roam);
				bg_scan_reschedule();
			}
			return;
		}
		case NODE_ROAM_RETRY_LATER:
			LOG_INF("no stored network visible, retrying");
			k_work_reschedule(&connect_work, K_MSEC(NODE_WIFI_RETRY_MS));
			return;
		case NODE_ROAM_NONE:
		default:
			return;
		}
	}
}

/* Slot of the connected AP (by the interface's BSSID), or -1; *rssi: the link's RSSI. */
static int link_slot(int8_t *rssi)
{
	struct wifi_iface_status st = {0};

	if (net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, net_if_get_wifi_sta(), &st, sizeof(st))) {
		return -1;
	}
	*rssi = (int8_t)st.rssi;
	for (int i = 0; i < CONFIG_NODE_WIFI_CANDIDATES_MAX; i++) {
		if (roam.c[i].used && memcmp(roam.c[i].bssid, st.bssid, NODE_ROAM_BSSID_LEN) == 0) {
			return i;
		}
	}
	return -1;
}

static void scan_done_handler(struct k_work *work)
{
	static struct node_wifi_seen buf[CONFIG_NODE_WIFI_SCAN_MAX]; /* work queue only */
	static struct stored_list l;                                  /* work queue only */
	struct node_roam_params p;
	int64_t now = k_uptime_get();
	int8_t rssi = 0;
	int n;

	ARG_UNUSED(work);
	n = node_wifi_scan_results(buf, ARRAY_SIZE(buf));
	stored_get(&l);
	node_roam_params_get(&p);

	k_mutex_lock(&lock, K_FOREVER);
	node_roam_scan_begin(&roam);
	for (int i = 0; i < n; i++) {
		if (stored_has(&l, buf[i].ssid)) {
			node_roam_seen(&roam, buf[i].ssid, strlen(buf[i].ssid), buf[i].bssid,
				       buf[i].rssi, buf[i].channel, now);
		}
	}
	if (attempt_pending && !connected) {
		attempt_pending = false;
		do_step(node_roam_attempt(&roam));
	} else if (multi && connected) {
		struct node_roam_step s;

		if (roam.cur < 0) {
			node_roam_adopt(&roam, link_slot(&rssi));
		} else if (roam.c[roam.cur].gen != roam.gen && link_slot(&rssi) == roam.cur) {
			node_roam_link_rssi(&roam, rssi);
		}
		s = node_roam_scan_done(&roam, &p, now);
		if (s.act == NODE_ROAM_NONE) {
			bg_scan_reschedule();
		} else {
			do_step(s);
		}
	}
	k_mutex_unlock(&lock);
}

static void bg_scan_handler(struct k_work *work)
{
	int rc;

	ARG_UNUSED(work);
	rc = scan_start();
	if (rc != 0 && rc != -EINPROGRESS) {
		k_mutex_lock(&lock, K_FOREVER);
		bg_scan_reschedule();
		k_mutex_unlock(&lock);
	}
}

static void connect_handler(struct k_work *work)
{
	int stored = node_wifi_stored_count();
	int rc;

	ARG_UNUSED(work);
	k_mutex_lock(&lock, K_FOREVER);
	multi = stored >= 2;
	attempt_pending = multi;
	k_mutex_unlock(&lock);
	if (!multi) {
		act(node_wifi_next(stored > 0, NODE_WIFI_EV_ATTEMPT));
		return;
	}
	/* 0: our scan's results come; -EINPROGRESS: the running scan's results serve too. */
	rc = scan_start();
	if (rc != 0 && rc != -EINPROGRESS) {
		k_mutex_lock(&lock, K_FOREVER);
		attempt_pending = false;
		k_mutex_unlock(&lock);
		k_work_reschedule(&connect_work, K_MSEC(NODE_WIFI_RETRY_MS));
	}
}

static enum node_wifi_event old_ev(uint8_t ev)
{
	switch (ev) {
	case EV_CONNECT_OK:
		return NODE_WIFI_EV_CONNECTED;
	case EV_CONNECT_FAIL:
		return NODE_WIFI_EV_CONNECT_FAILED;
	default:
		return NODE_WIFI_EV_DISCONNECTED;
	}
}

static void link_ev_handler(struct k_work *work)
{
	struct node_roam_params p;
	uint8_t ev;

	ARG_UNUSED(work);
	node_roam_params_get(&p);
	while (k_msgq_get(&node_link_ev_q, &ev, K_NO_WAIT) == 0) {
		k_mutex_lock(&lock, K_FOREVER);
		connected = ev == EV_CONNECT_OK;
		if (!multi) {
			reselect = false;
			k_mutex_unlock(&lock);
			/* Credentials matter only for an attempt; the retry re-checks them. */
			act(node_wifi_next(true, old_ev(ev)));
			continue;
		}
		switch (ev) {
		case EV_CONNECT_OK:
			node_roam_connected(&roam);
			bg_scan_reschedule();
			break;
		case EV_CONNECT_FAIL:
			do_step(node_roam_failed(&roam, &p, k_uptime_get()));
			break;
		case EV_DISCONNECT:
		default:
			k_work_cancel_delayable(&bg_scan_work);
			if (roam.switching && roam.target >= 0) {
				/* the disconnect of a switch: now the target */
				if (request_connect(roam.target) != 0) {
					do_step(node_roam_failed(&roam, &p, k_uptime_get()));
				}
				break;
			}
			node_roam_disconnected(&roam);
			k_work_reschedule(&connect_work,
					  reselect ? K_SECONDS(1) : K_MSEC(NODE_WIFI_RETRY_MS));
			reselect = false;
			break;
		}
		k_mutex_unlock(&lock);
	}
}

static void link_ev(uint8_t ev)
{
	if (k_msgq_put(&node_link_ev_q, &ev, K_NO_WAIT) != 0) {
		LOG_WRN("Wi-Fi event dropped");
	}
	k_work_submit(&link_ev_work);
}

static void wifi_event(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface)
{
	const struct wifi_status *status = cb->info;

	ARG_UNUSED(iface);
	switch (event) {
	case NET_EVENT_WIFI_SCAN_RESULT:
		if (cb->info != NULL) {
			scan_add(cb->info);
		}
		break;
	case NET_EVENT_WIFI_SCAN_DONE:
		scan_finished();
		break;
	case NET_EVENT_WIFI_CONNECT_RESULT:
		if (status != NULL && status->status != 0) {
			LOG_WRN("connect failed (%d)", status->status);
			link_ev(EV_CONNECT_FAIL);
		} else {
			LOG_INF("connected");
			link_ev(EV_CONNECT_OK);
		}
		break;
	case NET_EVENT_WIFI_DISCONNECT_RESULT:
		LOG_INF("disconnected");
		link_ev(EV_DISCONNECT);
		break;
	default:
		break;
	}
}

/* --- for the Configuration page --- */

void node_wifi_networks_changed(void)
{
	int stored = node_wifi_stored_count();

	k_mutex_lock(&lock, K_FOREVER);
	if (connected && !multi && stored >= 2) {
		/* a second network: Roaming starts from this link at the next scan */
		multi = true;
		node_roam_init(&roam);
		k_work_reschedule(&bg_scan_work, K_SECONDS(2));
	}
	k_mutex_unlock(&lock);
}

int node_wifi_forget(const char *ssid)
{
	struct wifi_iface_status st = {0};
	bool was_cur = false;
	int rc;

	if (ssid == NULL || ssid[0] == '\0') {
		return -EINVAL;
	}
	rc = wifi_credentials_delete_by_ssid(ssid, strlen(ssid));
	if (rc != 0) {
		return rc;
	}
	k_mutex_lock(&lock, K_FOREVER);
	if (multi && node_roam_forget(&roam, ssid, strlen(ssid))) {
		was_cur = true;
	}
	/* any path: the link's SSID tells whether this network is in use */
	if (!was_cur && connected &&
	    net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, net_if_get_wifi_sta(), &st, sizeof(st)) == 0) {
		st.ssid[sizeof(st.ssid) - 1] = '\0';
		was_cur = strcmp(st.ssid, ssid) == 0;
	}
	if (node_wifi_stored_count() < 2) {
		multi = false;
		k_work_cancel_delayable(&bg_scan_work);
	}
	if (was_cur) {
		LOG_INF("connected network deleted: selecting again");
		reselect = true;
		(void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, net_if_get_wifi_sta(), NULL, 0);
	}
	k_mutex_unlock(&lock);
	return 0;
}

void node_wifi_roam_snapshot(struct node_roam *out, bool *roaming)
{
	k_mutex_lock(&lock, K_FOREVER);
	*out = roam;
	*roaming = multi;
	k_mutex_unlock(&lock);
}

void node_wifi_start(void)
{
	node_roam_init(&roam);
	net_mgmt_init_event_callback(&wifi_cb, wifi_event,
				     NET_EVENT_WIFI_CONNECT_RESULT |
					     NET_EVENT_WIFI_DISCONNECT_RESULT |
					     NET_EVENT_WIFI_SCAN_RESULT | NET_EVENT_WIFI_SCAN_DONE);
	net_mgmt_add_event_callback(&wifi_cb);
	k_work_reschedule(&connect_work, K_SECONDS(1));
}
