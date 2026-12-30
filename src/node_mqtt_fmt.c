/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Pure MQTT seams, see node_mqtt_fmt.h. The Discovery layouts are zled's and water-meter's
 * snprintf formats (ADR-0003); the Firmware entity adds the node_core attribute (SPEC-0001 D8).
 */

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "node_fota_state.h"
#include "node_mqtt_fmt.h"

/* A bounded string builder: once something does not fit, the result is -ENOSPC. */
struct out {
	char *buf;
	size_t len;
	size_t pos;
	bool over;
};

static void put(struct out *o, const char *fmt, ...)
{
	va_list ap;
	int n;

	if (o->over) {
		return;
	}
	va_start(ap, fmt);
	n = vsnprintf(o->buf + o->pos, o->len - o->pos, fmt, ap);
	va_end(ap);
	if (n < 0 || (size_t)n >= o->len - o->pos) {
		o->over = true;
		return;
	}
	o->pos += (size_t)n;
}

static void clear(char *buf, size_t len)
{
	if (buf != NULL && len > 0) {
		buf[0] = '\0';
	}
}

/* Length, or -ENOSPC with buf "" (never a partial string). */
static int done(struct out *o)
{
	if (o->over) {
		clear(o->buf, o->len);
		return -ENOSPC;
	}
	return (int)o->pos;
}

/* Topic and payload as one result: both or neither. */
static int pair(int trc, char *topic, size_t tlen, int jrc, char *json, size_t jlen)
{
	if (trc < 0 || jrc < 0) {
		clear(topic, tlen);
		clear(json, jlen);
		return trc < 0 ? trc : jrc;
	}
	return jrc;
}

static bool usable(const char *buf, size_t len)
{
	return buf != NULL && len > 0;
}

int node_mqtt_fmt_base(char *buf, size_t len, const char *prefix, const char *id)
{
	struct out o = {buf, len};

	if (!usable(buf, len)) {
		return -EINVAL;
	}
	put(&o, "%s/%s", prefix, id);
	return done(&o);
}

int node_mqtt_fmt_client_id(char *buf, size_t len, const char *host_prefix, const char *id)
{
	struct out o = {buf, len};

	if (!usable(buf, len)) {
		return -EINVAL;
	}
	put(&o, "%s-%s", host_prefix, id);
	return done(&o);
}

int node_mqtt_fmt_topic(char *buf, size_t len, const char *base, const char *suffix)
{
	struct out o = {buf, len};

	if (!usable(buf, len)) {
		return -EINVAL;
	}
	put(&o, "%s/%s", base, suffix);
	return done(&o);
}

static void put_device(struct out *o, const struct node_mqtt_names *n, bool full)
{
	if (full) {
		put(o, "{\"identifiers\":[\"%s_%s\"],\"name\":\"%s %s\",\"model\":\"%s\","
		       "\"sw_version\":\"%s\"}",
		    n->uid, n->id, n->product, n->id, n->model, n->app_version);
	} else {
		put(o, "{\"identifiers\":[\"%s_%s\"]}", n->uid, n->id);
	}
}

int node_mqtt_fmt_device(char *buf, size_t len, const struct node_mqtt_names *n, bool full)
{
	struct out o = {buf, len};

	if (!usable(buf, len) || n == NULL) {
		return -EINVAL;
	}
	put_device(&o, n, full);
	return done(&o);
}

int node_mqtt_fmt_disc_topic(const struct node_mqtt_names *n, const char *component,
			     const char *suffix, char *buf, size_t len)
{
	struct out o = {buf, len};

	if (!usable(buf, len) || n == NULL || component == NULL) {
		return -EINVAL;
	}
	put(&o, "%s/%s/%s_%s", n->disc, component, n->uid, n->id);
	if (suffix != NULL && suffix[0] != '\0') {
		put(&o, "_%s", suffix);
	}
	put(&o, "/config");
	return done(&o);
}

/* zled sensors[] (mqtt_ha.c:185-198): key, name, extra (ends with ','). */
static const struct {
	const char *key, *name, *extra;
} diag_sensors[NODE_MQTT_DIAG_SENSORS] = {
	{"rssi", "Wi-Fi signal",
	 "\"device_class\":\"signal_strength\",\"unit_of_measurement\":\"dBm\","
	 "\"state_class\":\"measurement\","},
	{"ssid", "Wi-Fi network", "\"icon\":\"mdi:wifi\","},
	{"ip", "IP address", "\"icon\":\"mdi:ip-network\","},
	{"uptime", "Uptime", "\"device_class\":\"duration\",\"unit_of_measurement\":\"s\","},
	{"reset", "Last reset", "\"icon\":\"mdi:restart\","},
	{"synced", "Last time sync", "\"device_class\":\"timestamp\","},
};

int node_mqtt_fmt_diag_sensor(const struct node_mqtt_names *n, int idx, char *topic,
			      size_t tlen, char *json, size_t jlen)
{
	struct out o = {json, jlen};
	int trc;

	if (idx < 0 || idx >= NODE_MQTT_DIAG_SENSORS || n == NULL || !usable(json, jlen)) {
		clear(topic, tlen);
		clear(json, jlen);
		return -EINVAL;
	}
	trc = node_mqtt_fmt_disc_topic(n, "sensor", diag_sensors[idx].key, topic, tlen);
	put(&o, "{\"name\":\"%s\",\"unique_id\":\"%s_%s_%s\",%s\"entity_category\":\"diagnostic\","
		"\"state_topic\":\"%s/%s/diag\",\"value_template\":\"{{ value_json.%s }}\","
		"\"availability_topic\":\"%s/%s/status\",\"device\":",
	    diag_sensors[idx].name, n->uid, n->id, diag_sensors[idx].key, diag_sensors[idx].extra,
	    n->prefix, n->id, diag_sensors[idx].key, n->prefix, n->id);
	put_device(&o, n, false);
	put(&o, "}");
	return pair(trc, topic, tlen, done(&o), json, jlen);
}

int node_mqtt_fmt_update(const struct node_mqtt_names *n, bool full_device, bool install,
			 char *topic, size_t tlen, char *json, size_t jlen)
{
	struct out o = {json, jlen};
	int trc;

	if (n == NULL || !usable(json, jlen)) {
		clear(topic, tlen);
		clear(json, jlen);
		return -EINVAL;
	}
	trc = node_mqtt_fmt_disc_topic(n, "update", NULL, topic, tlen);
	put(&o, "{\"name\":\"Firmware\",\"unique_id\":\"%s_%s_fw\","
		"\"entity_category\":\"diagnostic\",\"device_class\":\"firmware\","
		"\"state_topic\":\"%s/%s/version\",\"latest_version_topic\":\"%s/latest\","
		"\"release_url\":\"%s\",\"title\":\"%s\",",
	    n->uid, n->id, n->prefix, n->id, n->prefix, n->release_url, n->release_title);
	if (install) {
		put(&o, "\"command_topic\":\"%s/%s/update/install\","
			"\"payload_install\":\"install\",",
		    n->prefix, n->id);
	}
	put(&o, "\"json_attributes_topic\":\"%s/%s/diag\",\"json_attributes_template\":"
		"\"{{ {'node_core': value_json.node} | tojson }}\","
		"\"availability_topic\":\"%s/%s/status\",\"device\":",
	    n->prefix, n->id, n->prefix, n->id);
	put_device(&o, n, full_device);
	put(&o, "}");
	return pair(trc, topic, tlen, done(&o), json, jlen);
}

int node_mqtt_fmt_restart(const struct node_mqtt_names *n, char *topic, size_t tlen, char *json,
			  size_t jlen)
{
	struct out o = {json, jlen};
	int trc;

	if (n == NULL || !usable(json, jlen)) {
		clear(topic, tlen);
		clear(json, jlen);
		return -EINVAL;
	}
	trc = node_mqtt_fmt_disc_topic(n, "button", "restart", topic, tlen);
	put(&o, "{\"name\":\"Restart\",\"unique_id\":\"%s_%s_restart\","
		"\"entity_category\":\"config\",\"device_class\":\"restart\","
		"\"command_topic\":\"%s/%s/restart\",\"availability_topic\":\"%s/%s/status\","
		"\"device\":",
	    n->uid, n->id, n->prefix, n->id, n->prefix, n->id);
	put_device(&o, n, false);
	put(&o, "}");
	return pair(trc, topic, tlen, done(&o), json, jlen);
}

int node_mqtt_fmt_entity(const struct node_mqtt_names *n, const struct node_entity *e,
			 bool full_device, char *topic, size_t tlen, char *json, size_t jlen)
{
	struct out o = {json, jlen};
	int trc;

	if (n == NULL || e == NULL || e->component == NULL || e->name == NULL ||
	    !usable(json, jlen)) {
		clear(topic, tlen);
		clear(json, jlen);
		return -EINVAL;
	}
	trc = node_mqtt_fmt_disc_topic(n, e->component, e->suffix, topic, tlen);
	put(&o, "{\"name\":\"%s\",\"unique_id\":\"%s_%s", e->name, n->uid, n->id);
	if (e->suffix != NULL && e->suffix[0] != '\0') {
		put(&o, "_%s", e->suffix);
	}
	put(&o, "\",");
	if (e->extra != NULL && e->extra[0] != '\0') {
		put(&o, "%s,", e->extra);
	}
	if (e->cmd != NULL) {
		put(&o, "\"command_topic\":\"%s/%s/%s\",", n->prefix, n->id, e->cmd);
	}
	if (e->state != NULL) {
		put(&o, "\"state_topic\":\"%s/%s/%s\",", n->prefix, n->id, e->state);
	}
	if (e->value_template != NULL) {
		put(&o, "\"value_template\":\"%s\",", e->value_template);
	}
	put(&o, "\"availability_topic\":\"%s/%s/status\",\"device\":", n->prefix, n->id);
	put_device(&o, n, full_device);
	put(&o, "}");
	return pair(trc, topic, tlen, done(&o), json, jlen);
}

int node_mqtt_full_device_index(const struct node_entity *ents, size_t count)
{
	for (size_t i = 0; ents != NULL && i < count; i++) {
		if (ents[i].full_device) {
			return (int)i;
		}
	}
	return -1;
}

int node_mqtt_fmt_version(char *buf, size_t len, const char *app_version, int pct)
{
	struct out o = {buf, len};

	if (!usable(buf, len)) {
		return -EINVAL;
	}
	if (pct < 0) {
		put(&o, "{\"installed_version\":\"%s\",\"in_progress\":false}", app_version);
	} else {
		put(&o, "{\"installed_version\":\"%s\",\"in_progress\":true,"
			"\"update_percentage\":%d}",
		    app_version, pct);
	}
	return done(&o);
}

bool node_mqtt_topic_match(const char *filter, const char *topic, size_t len)
{
	size_t i = 0;

	if (filter == NULL || topic == NULL) {
		return false;
	}
	for (const char *f = filter; *f != '\0'; f++) {
		if (*f == '+') {
			while (i < len && topic[i] != '/') {
				i++;
			}
		} else if (i < len && topic[i] == *f) {
			i++;
		} else {
			return false;
		}
	}
	return i == len;
}

#define BACKOFF_FIRST_S 5U
#define BACKOFF_MAX_S   60U

uint32_t node_mqtt_backoff_next(struct node_mqtt_backoff *b)
{
	uint32_t now = b->next_s != 0U ? b->next_s : BACKOFF_FIRST_S;

	b->next_s = MIN(now * 2U, BACKOFF_MAX_S);
	return now;
}

void node_mqtt_backoff_reset(struct node_mqtt_backoff *b)
{
	b->next_s = 0U;
}

/* topic (tlen bytes) is exactly "<base>/<suffix>" */
static bool is_topic(const char *base, const char *suffix, const char *topic, size_t tlen)
{
	size_t blen = strlen(base);
	size_t slen = strlen(suffix);

	return tlen == blen + 1 + slen && memcmp(topic, base, blen) == 0 && topic[blen] == '/' &&
	       memcmp(topic + blen + 1, suffix, slen) == 0;
}

static bool is_payload(const char *want, const char *payload, size_t plen)
{
	return plen == strlen(want) && memcmp(payload, want, plen) == 0;
}

enum node_mqtt_core_cmd node_mqtt_core_cmd(const char *base, const char *topic, size_t tlen,
					   const char *payload, size_t plen)
{
	if (base == NULL || topic == NULL || (payload == NULL && plen > 0)) {
		return NODE_MQTT_CMD_NONE;
	}
	if (is_topic(base, "restart", topic, tlen) && is_payload("PRESS", payload, plen)) {
		return NODE_MQTT_CMD_RESTART;
	}
	if (is_topic(base, "update/install", topic, tlen) && is_payload("install", payload, plen)) {
		return NODE_MQTT_CMD_INSTALL;
	}
	return NODE_MQTT_CMD_NONE;
}

bool node_mqtt_confirm_now(int rc)
{
	return node_confirm_due(true, true, rc == 0);
}

int node_mqtt_number(const char *payload, size_t len, int32_t *out)
{
	/* Magnitude of INT32_MIN; one more digit can not overflow int64 from here. */
	const int64_t limit = (int64_t)INT32_MAX + 1;
	size_t i = 0;
	bool neg = false;
	int64_t v = 0;

	if (payload == NULL || out == NULL) {
		return -EINVAL;
	}
	if (i < len && payload[i] == '-') {
		neg = true;
		i++;
	}
	if (i >= len || payload[i] < '0' || payload[i] > '9') {
		return -EINVAL;
	}
	for (; i < len && payload[i] >= '0' && payload[i] <= '9'; i++) {
		v = v * 10 + (payload[i] - '0');
		if (v > limit) {
			return -ERANGE;
		}
	}
	if (i < len) {
		/* HA's float form: ".0", ".00", ...; any other fraction or text is refused. */
		if (payload[i] != '.' || i + 1 >= len) {
			return -EINVAL;
		}
		for (i++; i < len; i++) {
			if (payload[i] != '0') {
				return -EINVAL;
			}
		}
	}
	if (neg) {
		v = -v;
	}
	if (v > INT32_MAX || v < INT32_MIN) {
		return -ERANGE;
	}
	*out = (int32_t)v;
	return 0;
}

/* ---- routing, Discovery plan, connect policy, hook helpers ---- */

struct node_mqtt_route node_mqtt_route(const char *base, const char *topic, size_t tlen,
				       const char *payload, size_t plen,
				       const char *const *sub_suffixes, size_t n_subs)
{
	struct node_mqtt_route r = {.kind = NODE_MQTT_ROUTE_DROP, .sub_index = -1};
	size_t blen;

	if (base == NULL || topic == NULL || tlen >= NODE_MQTT_RX_TOPIC_MAX ||
	    plen >= NODE_MQTT_RX_PAYLOAD_MAX || (payload == NULL && plen > 0)) {
		return r;
	}
	blen = strlen(base);
	if (tlen <= blen + 1 || memcmp(topic, base, blen) != 0 || topic[blen] != '/') {
		return r;
	}
	r.core_cmd = node_mqtt_core_cmd(base, topic, tlen, payload, plen);
	if (r.core_cmd != NODE_MQTT_CMD_NONE) {
		r.kind = NODE_MQTT_ROUTE_CORE;
		return r;
	}
	/* The core's own topics never reach a subscription, whatever the payload. */
	if (is_topic(base, "restart", topic, tlen) ||
	    is_topic(base, "update/install", topic, tlen)) {
		return r;
	}
	for (size_t i = 0; sub_suffixes != NULL && i < n_subs; i++) {
		if (node_mqtt_topic_match(sub_suffixes[i], topic + blen + 1, tlen - blen - 1)) {
			r.kind = NODE_MQTT_ROUTE_SUB;
			r.sub_index = (int)i;
			return r;
		}
	}
	return r;
}

static void step(struct node_mqtt_plan_step *out, size_t max, size_t *n,
		 enum node_mqtt_step_kind kind, int index, bool full, bool install)
{
	if (*n < max) {
		out[*n] = (struct node_mqtt_plan_step){
			.kind = kind, .index = index, .full = full, .install = install};
	}
	(*n)++;
}

size_t node_mqtt_disc_plan(const struct node_mqtt_plan_in *in, struct node_mqtt_plan_step *out,
			   size_t max)
{
	bool ent_full = in->full_entity >= 0 && (size_t)in->full_entity < in->entities;
	bool hook_full = !ent_full && in->full_hook >= 0 && (size_t)in->full_hook < in->hooks;
	size_t n = 0;

	if (out == NULL) {
		max = 0;
	}
	for (size_t i = 0; i < in->entities; i++) {
		bool full = ent_full && (int)i == in->full_entity;

		step(out, max, &n, NODE_MQTT_STEP_ENTITY, (int)i, full, false);
	}
	for (size_t i = 0; i < in->hooks; i++) {
		bool full = hook_full && (int)i == in->full_hook;

		step(out, max, &n, NODE_MQTT_STEP_HOOK, (int)i, full, false);
	}
	step(out, max, &n, NODE_MQTT_STEP_UPDATE, 0, !ent_full && !hook_full, in->fota_http);
	step(out, max, &n, NODE_MQTT_STEP_RESTART, 0, false, false);
	for (int i = 0; in->diag && i < NODE_MQTT_DIAG_SENSORS; i++) {
		step(out, max, &n, NODE_MQTT_STEP_DIAG_SENSOR, i, false, false);
	}
	step(out, max, &n, NODE_MQTT_STEP_ONLINE, 0, false, false);
	if (in->diag) {
		step(out, max, &n, NODE_MQTT_STEP_DIAG, 0, false, false);
	}
	step(out, max, &n, NODE_MQTT_STEP_VERSION, 0, false, false);
	for (size_t i = 0; i < in->publishers; i++) {
		step(out, max, &n, NODE_MQTT_STEP_PUBLISHER, (int)i, false, false);
	}
	return n;
}

#define KICK_MIN_MS (BACKOFF_FIRST_S * 1000U)

uint32_t node_mqtt_conn_next_delay_ms(struct node_mqtt_conn_policy *p, bool kicked)
{
	if (!p->attempted) {
		return 0;
	}
	return kicked ? MIN(p->delay_ms, KICK_MIN_MS) : p->delay_ms;
}

void node_mqtt_conn_result(struct node_mqtt_conn_policy *p, bool tcp_ok, int on_connected_rc)
{
	p->attempted = true;
	if (tcp_ok && on_connected_rc == 0) {
		node_mqtt_backoff_reset(&p->b);
	}
	p->delay_ms = node_mqtt_backoff_next(&p->b) * 1000U;
}

bool node_mqtt_link_missed(bool kicked, bool link_ready)
{
	return !kicked && link_ready;
}

bool node_mqtt_ping_lost(int unacked)
{
	return unacked >= NODE_MQTT_PINGS_LOST;
}

int node_mqtt_disc_publish(struct node_mqtt_disc *d, const char *component, const char *suffix,
			   const char *json)
{
	char topic[NODE_MQTT_TOPIC_MAX];
	int rc;

	if (d == NULL || d->publish == NULL || d->names == NULL) {
		return -ENOTSUP; /* no MQTT client (CONFIG_NODE_MQTT=n) */
	}
	rc = node_mqtt_fmt_disc_topic(d->names, component, suffix, topic, sizeof(topic));
	return rc < 0 ? rc : d->publish(d, topic, json);
}

const char *node_mqtt_disc_device(struct node_mqtt_disc *d, bool full)
{
	static char dev[256];
	bool give_full;

	if (d == NULL || d->names == NULL) {
		return "";
	}
	give_full = full && !d->full_taken;
	if (node_mqtt_fmt_device(dev, sizeof(dev), d->names, give_full) < 0) {
		return "";
	}
	if (give_full) {
		d->full_taken = true;
	}
	return dev;
}

int node_mqtt_disc_entity(struct node_mqtt_disc *d, const struct node_entity *e)
{
	char topic[NODE_MQTT_TOPIC_MAX];
	bool full;
	int rc;

	if (d == NULL || d->publish == NULL || d->names == NULL) {
		return -ENOTSUP;
	}
	full = e != NULL && e->full_device && !d->full_taken;
	rc = node_mqtt_fmt_entity(d->names, e, full, topic, sizeof(topic), d->buf, d->len);
	if (rc < 0) {
		return rc;
	}
	rc = d->publish(d, topic, d->buf);
	if (rc == 0 && full) {
		d->full_taken = true;
	}
	return rc < 0 ? rc : 0;
}

const char *node_mqtt_disc_base(struct node_mqtt_disc *d)
{
	if (d == NULL || d->names == NULL ||
	    node_mqtt_fmt_base(d->base_text, sizeof(d->base_text), d->names->prefix,
			       d->names->id) < 0) {
		return "";
	}
	return d->base_text;
}

const char *node_mqtt_disc_uid(struct node_mqtt_disc *d)
{
	struct out o;

	if (d == NULL || d->names == NULL) {
		return "";
	}
	o = (struct out){d->uid_text, sizeof(d->uid_text)};
	put(&o, "%s_%s", d->names->uid, d->names->id);
	return done(&o) < 0 ? "" : d->uid_text;
}
