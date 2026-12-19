/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * MQTT and Home Assistant Discovery (CONFIG_NODE_MQTT).
 *
 * The core connects to the broker of the MQTT tab, publishes the base Discovery (diagnostic
 * sensors, Restart button, Firmware update entity), availability, diagnostics and the version,
 * and handles <base>/restart and <base>/update/install. An Application adds its entities and
 * topics with the macros below; <base> is "<topic prefix>/<Device ID>" (node_mqtt_base()).
 *
 * On every connection, in this order: subscriptions, Discovery of the NODE_ENTITY_DEFINE entities
 * (by id), the NODE_MQTT_DISCOVERY_DEFINE hooks (by id), the core Discovery, "online", the
 * diagnostics, the version, then every NODE_MQTT_PUBLISHER_DEFINE publisher (by id).
 *
 * Handlers, hooks and publishers run in the MQTT thread (4096-byte stack): keep them short.
 */

#ifndef NODE_MQTT_H_
#define NODE_MQTT_H_

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/iterable_sections.h>
#include <zephyr/sys/util.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Entity descriptor. Discovery topic <disc>/<component>/<uid>_<id>[_<suffix>]/config, payload
 * {"name":"<name>","unique_id":"<uid>_<id>[_<suffix>]",<extra>[,"command_topic":"<base>/<cmd>"]
 * [,"state_topic":"<base>/<state>"][,"value_template":"<vt>"],"availability_topic":
 * "<base>/status","device":<short|full>}. extra: raw ordered JSON without leading/trailing comma
 * (may be "" or NULL); cmd, state, value_template NULL = left out; suffix "" = no suffix.
 * Strings go into the JSON as they are (no escaping): constants only.
 * full_device: the first flagged entity carries the full device block (name, model, sw_version);
 * with none flagged, a Discovery hook may take it (node_mqtt_disc_device()), else the Firmware
 * entity carries it.
 */
struct node_entity {
	const char *component;
	const char *suffix;
	const char *name;
	const char *extra;
	const char *cmd;
	const char *state;
	const char *value_template;
	bool full_device;
};

/* Registers an entity (designated initialisers of struct node_entity); Discovery by id order. */
#define NODE_ENTITY_DEFINE(_id, ...)                                                               \
	const STRUCT_SECTION_ITERABLE(node_entity, _CONCAT(node_entity_, _id)) = {__VA_ARGS__}

struct node_mqtt_names;

/* A raw Discovery hook's context (valid inside the hook only). */
struct node_mqtt_disc {
	char *buf;       /* scratch buffer for the payload (the MQTT thread's payload buffer) */
	size_t len;      /* its size, NODE_MQTT_PAYLOAD_MAX (at least 1152) */
	bool full_taken; /* internal: the full device block is on an entity already */
	/* internal: names of the Node and the retained publish of a whole Discovery topic */
	const struct node_mqtt_names *names;
	int (*publish)(struct node_mqtt_disc *d, const char *topic, const char *json);
	/*
	 * internal: node_mqtt_disc_base()/_uid() text, per context (no shared buffer). Sizes from
	 * the build limits: prefix 31 + '/' + Device ID 12; uid prefix 15 + '_' + Device ID 12.
	 */
	char base_text[48];
	char uid_text[32];
};

struct node_mqtt_discovery {
	int (*fn)(struct node_mqtt_disc *d); /* 0 or a negative errno (drops the connection) */
};

/*
 * Registers a raw Discovery hook for entities the descriptors do not cover (zled's light). Hooks
 * run after the NODE_ENTITY_DEFINE entities, in id order, and publish with
 * node_mqtt_disc_publish().
 */
#define NODE_MQTT_DISCOVERY_DEFINE(_id, _fn)                                                       \
	const STRUCT_SECTION_ITERABLE(node_mqtt_discovery, _CONCAT(node_mqtt_disc_, _id)) = {     \
		.fn = (_fn)}

/*
 * Publishes json (retained) on <disc>/<component>/<uid>_<id>[_<suffix>]/config (suffix NULL or
 * "": none). json may be d->buf. 0 or a negative errno.
 */
int node_mqtt_disc_publish(struct node_mqtt_disc *d, const char *component, const char *suffix,
			   const char *json);

/*
 * The "device" object for a hook's payload: {"identifiers":["<uid>_<id>"]}, or, when full is
 * asked and no entity has taken it, the full block (the Firmware entity then gets the short
 * one). Valid until the next call.
 */
const char *node_mqtt_disc_device(struct node_mqtt_disc *d, bool full);

/*
 * For a hook's raw payload: "<topic prefix>/<Device ID>" (the topic base) and "<uid prefix>_<Device
 * ID>" (unique_id / object id without suffix). "" without an MQTT client (d->names NULL). The
 * text lives in d itself: valid while d is. disc_base equals node_mqtt_base().
 */
const char *node_mqtt_disc_base(struct node_mqtt_disc *d);
const char *node_mqtt_disc_uid(struct node_mqtt_disc *d);

/*
 * Publishes a descriptor's Discovery from a hook (same output as NODE_ENTITY_DEFINE). It gets the
 * full device block when e->full_device is set and no entity has taken it. 0 or a negative errno.
 */
int node_mqtt_disc_entity(struct node_mqtt_disc *d, const struct node_entity *e);

/* An Application subscription: topic <base>/<filter>, '+' = exactly one level (no '#'). */
struct node_mqtt_sub {
	const char *filter;
	/*
	 * In the MQTT thread: topic_suffix is the topic after "<base>/", payload the message of
	 * len bytes; both NUL-terminated. Messages over 255 bytes are dropped.
	 */
	void (*handler)(const char *topic_suffix, const char *payload, size_t len);
};

/* Registers a subscription; a message goes to the first matching one (by id). */
#define NODE_MQTT_SUB_DEFINE(_id, _filter, _handler)                                               \
	const STRUCT_SECTION_ITERABLE(node_mqtt_sub, _CONCAT(node_mqtt_sub_, _id)) = {           \
		.filter = (_filter), .handler = (_handler)}

/* An Application publisher: fn() publishes its state with node_mqtt_publish(). */
struct node_mqtt_publisher {
	int (*fn)(void); /* 0 or a negative errno (drops the connection) */
	atomic_t *dirty;
};

/*
 * Registers publisher _id: called on every connection and after node_mqtt_dirty(&_id). Other
 * files reach it after NODE_MQTT_PUBLISHER_DECLARE(_id).
 */
#define NODE_MQTT_PUBLISHER_DEFINE(_id, _fn)                                                       \
	static atomic_t _CONCAT(_id, _dirty);                                                      \
	const STRUCT_SECTION_ITERABLE(node_mqtt_publisher, _id) = {.fn = (_fn),                   \
								   .dirty = &_CONCAT(_id, _dirty)}

#define NODE_MQTT_PUBLISHER_DECLARE(_id) extern const struct node_mqtt_publisher _id

#if defined(CONFIG_NODE_MQTT)
/* The publisher's state changed: any thread (not an ISR), never blocks; wakes the MQTT thread. */
void node_mqtt_dirty(const struct node_mqtt_publisher *p);

/*
 * Publishes payload on <base>/<suffix> (QoS 0). MQTT thread only (publishers, handlers, hooks):
 * -EPERM from any other thread, -ENOTCONN without a broker connection.
 */
int node_mqtt_publish(const char *suffix, const char *payload, bool retain);

/* "<topic prefix>/<Device ID>", fixed from node_start() until the restart. */
const char *node_mqtt_base(void);
#else
/* Without CONFIG_NODE_MQTT: the descriptors stay in ROM unused; these do nothing. */
static inline void node_mqtt_dirty(const struct node_mqtt_publisher *p)
{
	ARG_UNUSED(p);
}

static inline int node_mqtt_publish(const char *suffix, const char *payload, bool retain)
{
	ARG_UNUSED(suffix);
	ARG_UNUSED(payload);
	ARG_UNUSED(retain);
	return -ENOTSUP;
}

static inline const char *node_mqtt_base(void)
{
	return "";
}
#endif

/*
 * Whole number from an MQTT payload of len bytes (not NUL-terminated). HA sends floats: "300"
 * and "300.0" are 300. 0, or a negative errno (no digits, fraction, junk, out of int32 range).
 */
int node_mqtt_number(const char *payload, size_t len, int32_t *out);

#ifdef __cplusplus
}
#endif

#endif /* NODE_MQTT_H_ */
