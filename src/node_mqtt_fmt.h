/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Pure MQTT / Home Assistant seams (no kernel, no MQTT library): topics, Discovery payloads
 * (byte-exact with zled and water-meter, ADR-0003), version JSON, wildcard match, reconnect
 * back-off, core command dispatch. Unit tested in tests/mqtt.
 *
 * Formatters return the length written, or -ENOSPC when the output does not fit (the buffers
 * then hold "": never a partial topic or payload), -EINVAL on a bad argument.
 */

#ifndef NODE_MQTT_FMT_H_
#define NODE_MQTT_FMT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zephyr/sys/util.h>
#include <node/diag.h>
#include <node/mqtt.h>

/* One payload buffer for Discovery (zled: 1152) and the diagnostics JSON. */
#define NODE_MQTT_PAYLOAD_MAX MAX(1152, NODE_DIAG_JSON_MAX)
/* Discovery topics: 31-char prefix, component, uid prefix, Device ID, suffix, "/config". */
#define NODE_MQTT_TOPIC_MAX   128

/* The core diagnostic sensors: rssi, ssid, ip, uptime, reset, synced (Discovery order). */
#define NODE_MQTT_DIAG_SENSORS 6

/* Everything the Discovery payloads name. */
struct node_mqtt_names {
	const char *uid;           /* CONFIG_NODE_UID_PREFIX, e.g. "zled" */
	const char *id;            /* Device ID */
	const char *prefix;        /* topic prefix Field */
	const char *disc;          /* Home Assistant discovery prefix Field */
	const char *product;       /* CONFIG_NODE_PRODUCT_NAME: device name "<product> <id>" */
	const char *model;         /* CONFIG_NODE_DEVICE_MODEL */
	const char *app_version;   /* Application version */
	const char *release_url;   /* CONFIG_NODE_RELEASE_URL */
	const char *release_title; /* CONFIG_NODE_RELEASE_TITLE */
};

/* "<prefix>/<id>" */
int node_mqtt_fmt_base(char *buf, size_t len, const char *prefix, const char *id);
/* "<host prefix>-<id>" */
int node_mqtt_fmt_client_id(char *buf, size_t len, const char *host_prefix, const char *id);
/* "<base>/<suffix>" */
int node_mqtt_fmt_topic(char *buf, size_t len, const char *base, const char *suffix);

/* {"identifiers":["<uid>_<id>"]} or, full, with name, model and sw_version. */
int node_mqtt_fmt_device(char *buf, size_t len, const struct node_mqtt_names *n, bool full);

/* Diagnostic sensor idx (0..NODE_MQTT_DIAG_SENSORS - 1): topic and payload. */
int node_mqtt_fmt_diag_sensor(const struct node_mqtt_names *n, int idx, char *topic,
			      size_t tlen, char *json, size_t jlen);
/*
 * Firmware update entity: topic object id <uid>_<id>, unique_id <uid>_<id>_fw. install false
 * (no CONFIG_NODE_FOTA_HTTP): no "command_topic" and no "payload_install".
 */
int node_mqtt_fmt_update(const struct node_mqtt_names *n, bool full_device, bool install,
			 char *topic, size_t tlen, char *json, size_t jlen);
/* Restart button. */
int node_mqtt_fmt_restart(const struct node_mqtt_names *n, char *topic, size_t tlen, char *json,
			  size_t jlen);
/* An Application entity from its descriptor. */
int node_mqtt_fmt_entity(const struct node_mqtt_names *n, const struct node_entity *e,
			 bool full_device, char *topic, size_t tlen, char *json, size_t jlen);
/* Discovery topic <disc>/<component>/<uid>_<id>[_<suffix>]/config (suffix NULL or "": none). */
int node_mqtt_fmt_disc_topic(const struct node_mqtt_names *n, const char *component,
			     const char *suffix, char *buf, size_t len);
/* Which entity carries the full device block: index of the first flagged one, -1 = update. */
int node_mqtt_full_device_index(const struct node_entity *ents, size_t count);

/* <base>/version: pct < 0 idle, else in progress at pct %. */
int node_mqtt_fmt_version(char *buf, size_t len, const char *app_version, int pct);

/* Topic (len bytes, not NUL-terminated) matches filter: '+' is exactly one level. */
bool node_mqtt_topic_match(const char *filter, const char *topic, size_t len);

/* Reconnect back-off: 5, 10, 20, 40, 60, 60 ... s. Zero-initialised = fresh. */
struct node_mqtt_backoff {
	uint32_t next_s;
};
uint32_t node_mqtt_backoff_next(struct node_mqtt_backoff *b);
void node_mqtt_backoff_reset(struct node_mqtt_backoff *b);

/* Core commands: <base>/restart "PRESS", <base>/update/install "install" (exact payloads). */
enum node_mqtt_core_cmd {
	NODE_MQTT_CMD_NONE,
	NODE_MQTT_CMD_RESTART,
	NODE_MQTT_CMD_INSTALL,
};
enum node_mqtt_core_cmd node_mqtt_core_cmd(const char *base, const char *topic, size_t tlen,
					   const char *payload, size_t plen);

/* After on_connected returned rc: confirm the image now (node_confirm_due(true, …, rc == 0))? */
bool node_mqtt_confirm_now(int rc);

/* Inbound message routing. Topics of 128 bytes or more and payloads of 256 or more: DROP. */
#define NODE_MQTT_RX_TOPIC_MAX   128
#define NODE_MQTT_RX_PAYLOAD_MAX 256

enum node_mqtt_route_kind {
	NODE_MQTT_ROUTE_DROP,
	NODE_MQTT_ROUTE_CORE, /* core_cmd says which */
	NODE_MQTT_ROUTE_SUB,  /* sub_index: the first matching subscription */
};

struct node_mqtt_route {
	enum node_mqtt_route_kind kind;
	int core_cmd; /* enum node_mqtt_core_cmd */
	int sub_index;
};

/* topic (tlen) and payload (plen) not NUL-terminated; sub_suffixes: filters under <base>/. */
struct node_mqtt_route node_mqtt_route(const char *base, const char *topic, size_t tlen,
				       const char *payload, size_t plen,
				       const char *const *sub_suffixes, size_t n_subs);

/* Discovery plan of one connection: what is published, in which order, which gets full. */
struct node_mqtt_plan_in {
	size_t entities;  /* NODE_ENTITY_DEFINE count */
	int full_entity;  /* node_mqtt_full_device_index(), -1 = none */
	size_t hooks;     /* NODE_MQTT_DISCOVERY_DEFINE count */
	/*
	 * The hook that asks for the full block, -1 = none. node_mqtt.c passes -1: which hook asks
	 * is only known while the hooks run, so there the UPDATE step's full is checked against
	 * node_mqtt_disc.full_taken.
	 */
	int full_hook;
	bool fota_http;   /* CONFIG_NODE_FOTA_HTTP: update entity installs */
	bool diag;        /* CONFIG_NODE_DIAG: diagnostic sensors and <base>/diag */
	size_t publishers; /* NODE_MQTT_PUBLISHER_DEFINE count */
};

enum node_mqtt_step_kind {
	NODE_MQTT_STEP_ENTITY,
	NODE_MQTT_STEP_HOOK,
	NODE_MQTT_STEP_UPDATE,
	NODE_MQTT_STEP_RESTART,
	NODE_MQTT_STEP_DIAG_SENSOR,
	NODE_MQTT_STEP_ONLINE,
	NODE_MQTT_STEP_DIAG,
	NODE_MQTT_STEP_VERSION,
	NODE_MQTT_STEP_PUBLISHER,
};

struct node_mqtt_plan_step {
	enum node_mqtt_step_kind kind;
	int index;    /* entity, hook, diag sensor or publisher index; 0 otherwise */
	bool full;    /* this step publishes the full device block */
	bool install; /* UPDATE: with command_topic and payload_install */
};

/* Fills out (at most max steps); returns the number of steps the plan has. */
size_t node_mqtt_disc_plan(const struct node_mqtt_plan_in *in, struct node_mqtt_plan_step *out,
			   size_t max);

/*
 * Connection attempts. Zero-initialised: the first attempt is immediate. After a result the
 * next delay backs off 5, 10, 20, 40, 60 s; it resets only after a session whose on_connected
 * returned 0. A kick (network up) may shorten the wait but never below 5 s after an attempt.
 */
struct node_mqtt_conn_policy {
	struct node_mqtt_backoff b;
	bool attempted;
	uint32_t delay_ms;
};

uint32_t node_mqtt_conn_next_delay_ms(struct node_mqtt_conn_policy *p, bool kicked);
void node_mqtt_conn_result(struct node_mqtt_conn_policy *p, bool tcp_ok, int on_connected_rc);

/*
 * The offline wait ended without a network-up event (kicked false) while the link is ready:
 * the event was lost (the net_mgmt event queue drops events), so the client goes online.
 */
bool node_mqtt_link_missed(bool kicked, bool link_ready);

/* PINGREQs without a PINGRESP after which a session is dead (the broker gives up at 1.5). */
#define NODE_MQTT_PINGS_LOST 2

bool node_mqtt_ping_lost(int unacked);

#endif /* NODE_MQTT_FMT_H_ */
