/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * MQTT client and Home Assistant Discovery (zled mqtt_ha.c, CONFIG_NODE_MQTT).
 *
 *   <prefix>/<id>/status          online/offline (retained, last will)
 *   <prefix>/<id>/diag            node_diag_json(): on connect, every minute, after a clock change
 *   <prefix>/<id>/version         {"installed_version":..,"in_progress":..} (retained)
 *   <prefix>/<id>/update/install  "install" from HA: node_fota_start(NULL) (CONFIG_NODE_FOTA_HTTP)
 *   <prefix>/<id>/restart         "PRESS" from HA: node_reboot()
 *   <prefix>/latest               latest released version, published by HA (retained)
 *   <discovery>/...               core and Application Discovery (retained), node_mqtt_fmt.c
 *
 * One thread owns the client. Other threads only set atomic flags and wake it (an eventfd in its
 * poll set), so none of them ever blocks on MQTT. Host, port, user and the prefixes are read at
 * node_start(): a change applies after the restart, as in zled. The password is copied from its
 * Field for each CONNECT only.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/conn_mgr_monitor.h>
#include <zephyr/net/mqtt.h>
#include <zephyr/net/net_event.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/socket.h>
#include <zephyr/random/random.h>
#include <zephyr/zvfs/eventfd.h>
#if defined(CONFIG_NODE_HEALTH)
#include <zephyr/task_wdt/task_wdt.h>
#endif
#include <node/config.h>
#include <node/diag.h>
#include <node/fota.h>
#include <node/health.h>
#include <node/id.h>
#include <node/mqtt.h>
#include <node/node.h>
#include "node_internal.h"
#include "node_mqtt_fmt.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

#if __has_include(<zephyr/app_version.h>)
#include <zephyr/app_version.h>
#define APP_VERSION_TEXT APP_VERSION_STRING
#else
#define APP_VERSION_TEXT ""
#endif

/*
 * Worst-case names the Discovery budget is tested with (tests/mqtt, test_worst_case_base_
 * discovery_fits_1152): every payload then fits NODE_MQTT_PAYLOAD_MAX.
 */
BUILD_ASSERT(sizeof(CONFIG_NODE_UID_PREFIX) - 1 <= 15, "NODE_UID_PREFIX: at most 15 chars");
BUILD_ASSERT(sizeof(CONFIG_NODE_PRODUCT_NAME) - 1 <= 31, "NODE_PRODUCT_NAME: at most 31 chars");
BUILD_ASSERT(sizeof(CONFIG_NODE_DEVICE_MODEL) - 1 <= 47, "NODE_DEVICE_MODEL: at most 47 chars");
BUILD_ASSERT(sizeof(CONFIG_NODE_RELEASE_TITLE) - 1 <= 47, "NODE_RELEASE_TITLE: at most 47 chars");
BUILD_ASSERT(sizeof(CONFIG_NODE_RELEASE_URL) - 1 <= 125, "NODE_RELEASE_URL: at most 125 chars");
BUILD_ASSERT(sizeof(CONFIG_NODE_RELEASE_URL) > 1 && sizeof(CONFIG_NODE_RELEASE_TITLE) > 1 &&
		     sizeof(CONFIG_NODE_DEVICE_MODEL) > 1,
	     "CONFIG_NODE_MQTT: set NODE_RELEASE_URL, NODE_RELEASE_TITLE and NODE_DEVICE_MODEL");
BUILD_ASSERT(sizeof(APP_VERSION_TEXT) - 1 <= 30, "Application version: at most 30 chars");
BUILD_ASSERT(sizeof(node_cfg.prefix) - 1 <= 31 && sizeof(node_cfg.discovery) - 1 <= 31,
	     "topic and discovery prefix: at most 31 chars");
BUILD_ASSERT(NODE_MQTT_PAYLOAD_MAX >= NODE_DIAG_JSON_MAX);
/* node_mqtt_disc_base()/_uid() text: "<prefix 31>/<id 12>", "<uid prefix 15>_<id 12>". */
BUILD_ASSERT(sizeof(((struct node_mqtt_disc *)0)->base_text) >= 31 + 1 + 12 + 1);
BUILD_ASSERT(sizeof(((struct node_mqtt_disc *)0)->uid_text) >= 15 + 1 + 12 + 1);

#define POLL_MS  1000
#define DIAG_MS  60000
/* Generous: DNS and TCP connect may block for tens of seconds. */
#define WDT_MS   300000
#define DOWN_MAX K_SECONDS(3)
/* Topics in the one SUBSCRIBE (the two core topics and the Application's), and their text. */
#define SUBS_MAX  24
#define SUBS_POOL 1024
/* Steps of one connection's Discovery plan: 9 core steps plus the Application's. */
#define PLAN_MAX 64

static struct mqtt_client client;
static uint8_t rx_buf[512];
static uint8_t tx_buf[1536];
static struct net_sockaddr_storage broker;
static struct mqtt_utf8 user_utf8, pass_utf8, will_msg;
static struct mqtt_topic will_topic;
static char host[sizeof(node_cfg.host)];
static char user[sizeof(node_cfg.user)];
static char pass[sizeof(node_cfg.pass)];
static uint16_t port;

static char t_base[64], t_status[96], t_diag[96], t_version[96];
static char prefix[sizeof(node_cfg.prefix)], discovery[sizeof(node_cfg.discovery)];
static struct node_mqtt_names names;
static char payload[NODE_MQTT_PAYLOAD_MAX];
static int wdt_ch = -1;
static int wake_fd = -1;

static K_SEM_DEFINE(kick, 0, 1); /* network up: may shorten the back-off (never below 5 s) */
static K_SEM_DEFINE(down_done, 0, 1);
static atomic_t online;
static atomic_t fota_pct = ATOMIC_INIT(-1);
static atomic_t version_dirty;
static atomic_t diag_dirty;
static atomic_t going_down; /* planned restart: say offline, then stay down */
static atomic_t tcp_up;     /* a TCP session exists: CONNECT sent, until the abort */
static bool connected, closed, in_session;

static void thread_main(void *p1, void *p2, void *p3);
K_THREAD_DEFINE(node_mqtt_tid, 4096, thread_main, NULL, NULL, NULL, 7, 0, SYS_FOREVER_MS);

/* memset() the compiler may not drop as a dead store. */
static void zeroize(void *p, size_t n)
{
	volatile uint8_t *v = p;

	while (n-- > 0) {
		*v++ = 0;
	}
}

static void wake(void)
{
	/* From an ISR only the flag is set: the thread sees it at its next poll (1 s). */
	if (wake_fd >= 0 && !k_is_in_isr()) {
		(void)zvfs_eventfd_write(wake_fd, 1);
	}
}

static void feed(void)
{
#if defined(CONFIG_NODE_HEALTH)
	if (wdt_ch >= 0) {
		task_wdt_feed(wdt_ch);
	}
#endif
}

static struct mqtt_utf8 utf8(const char *s)
{
	return (struct mqtt_utf8){.utf8 = (const uint8_t *)s, .size = strlen(s)};
}

static int publish(const char *topic, const char *msg, bool retain)
{
	struct mqtt_publish_param p = {
		.message.topic = {.topic = utf8(topic), .qos = MQTT_QOS_0_AT_MOST_ONCE},
		.message.payload = {.data = (uint8_t *)msg, .len = strlen(msg)},
		.message_id = sys_rand16_get(),
		.retain_flag = retain,
	};

	return mqtt_publish(&client, &p);
}

/* Offline first: a clean DISCONNECT suppresses the last will, so HA would not know. */
static void say_offline(void)
{
	if (in_session) {
		publish(t_status, "offline", true);
	}
	mqtt_disconnect(&client, NULL);
	LOG_INF("told the broker: offline");
}

/* --- Application API --- */

const char *node_mqtt_base(void)
{
	return t_base;
}

int node_mqtt_publish(const char *suffix, const char *msg, bool retain)
{
	char topic[NODE_MQTT_TOPIC_MAX];
	int rc;

	if (k_current_get() != node_mqtt_tid) {
		return -EPERM;
	}
	if (!in_session) {
		return -ENOTCONN;
	}
	rc = node_mqtt_fmt_topic(topic, sizeof(topic), t_base, suffix);
	return rc < 0 ? rc : publish(topic, msg, retain);
}

void node_mqtt_dirty(const struct node_mqtt_publisher *p)
{
	atomic_set(p->dirty, 1);
	wake();
}

/* --- core seams (node_internal.h) --- */

void node_mqtt_clock_changed(void)
{
	atomic_set(&diag_dirty, 1);
	wake();
}

void node_mqtt_fota_progress(int pct)
{
	atomic_set(&fota_pct, pct);
	atomic_set(&version_dirty, 1);
	wake();
}

void node_mqtt_going_down(void)
{
	atomic_set(&going_down, 1);
	wake();
	if (!atomic_get(&tcp_up)) {
		return;
	}
	if (k_current_get() == node_mqtt_tid) {
		say_offline(); /* from a command handled in the MQTT thread */
		return;
	}
	k_sem_take(&down_done, DOWN_MAX);
}

/* --- publishing --- */

static int publish_diag(void)
{
#if defined(CONFIG_NODE_DIAG)
	int rc = node_diag_json(payload, sizeof(payload));

	return rc < 0 ? 0 : publish(t_diag, payload, false); /* skipped, not a lost connection */
#else
	return 0;
#endif
}

static int publish_version(void)
{
	int rc = node_mqtt_fmt_version(payload, sizeof(payload), APP_VERSION_TEXT,
				       (int)atomic_get(&fota_pct));

	return rc < 0 ? rc : publish(t_version, payload, true);
}

/* node_mqtt_disc's publish: a whole Discovery topic, retained. */
static int disc_publish(struct node_mqtt_disc *d, const char *topic, const char *json)
{
	ARG_UNUSED(d);
	return publish(topic, json, true);
}

static int run_step(const struct node_mqtt_plan_step *s, struct node_mqtt_disc *d)
{
	char topic[NODE_MQTT_TOPIC_MAX];
	struct node_entity *e;
	struct node_mqtt_discovery *h;
	struct node_mqtt_publisher *p;
	int rc;

	switch (s->kind) {
	case NODE_MQTT_STEP_ENTITY:
		STRUCT_SECTION_GET(node_entity, s->index, &e);
		rc = node_mqtt_fmt_entity(&names, e, s->full, topic, sizeof(topic), payload,
					  sizeof(payload));
		if (rc < 0) {
			LOG_ERR("Discovery of %s: %d", e->suffix != NULL ? e->suffix : "", rc);
			return rc;
		}
		return publish(topic, payload, true);
	case NODE_MQTT_STEP_HOOK:
		STRUCT_SECTION_GET(node_mqtt_discovery, s->index, &h);
		return h->fn(d);
	case NODE_MQTT_STEP_UPDATE:
		/* The plan cannot know which hook asks for the full block: d tells. */
		rc = node_mqtt_fmt_update(&names, s->full && !d->full_taken, s->install, topic,
					  sizeof(topic), payload, sizeof(payload));
		return rc < 0 ? rc : publish(topic, payload, true);
	case NODE_MQTT_STEP_RESTART:
		rc = node_mqtt_fmt_restart(&names, topic, sizeof(topic), payload, sizeof(payload));
		return rc < 0 ? rc : publish(topic, payload, true);
	case NODE_MQTT_STEP_DIAG_SENSOR:
		rc = node_mqtt_fmt_diag_sensor(&names, s->index, topic, sizeof(topic), payload,
					       sizeof(payload));
		return rc < 0 ? rc : publish(topic, payload, true);
	case NODE_MQTT_STEP_ONLINE:
		return publish(t_status, "online", true);
	case NODE_MQTT_STEP_DIAG:
		atomic_clear(&diag_dirty);
		return publish_diag();
	case NODE_MQTT_STEP_VERSION:
		atomic_clear(&version_dirty);
		return publish_version();
	case NODE_MQTT_STEP_PUBLISHER:
		STRUCT_SECTION_GET(node_mqtt_publisher, s->index, &p);
		atomic_clear(p->dirty);
		return p->fn();
	default:
		return -EINVAL;
	}
}

/* Adds "<base>/<suffix>" to the subscription list; its text goes into pool. */
static int add_sub(struct mqtt_topic *list, size_t *n, char *pool, size_t pool_len, size_t *used,
		   const char *suffix)
{
	int rc;

	if (*n >= SUBS_MAX) {
		return -ENOSPC;
	}
	rc = node_mqtt_fmt_topic(pool + *used, pool_len - *used, t_base, suffix);
	if (rc < 0) {
		return rc;
	}
	list[(*n)++] = (struct mqtt_topic){.topic = utf8(pool + *used),
					   .qos = MQTT_QOS_0_AT_MOST_ONCE};
	*used += (size_t)rc + 1;
	return 0;
}

/* One SUBSCRIBE with every topic, like zled. */
static int subscribe_all(void)
{
	static char pool[SUBS_POOL];
	static struct mqtt_topic list[SUBS_MAX];
	struct mqtt_subscription_list sl = {.list = list, .message_id = 1};
	size_t n = 0;
	size_t used = 0;
	int rc;

	rc = add_sub(list, &n, pool, sizeof(pool), &used, "restart");
	rc = rc ?: add_sub(list, &n, pool, sizeof(pool), &used, "update/install");
	STRUCT_SECTION_FOREACH(node_mqtt_sub, s) {
		rc = rc ?: add_sub(list, &n, pool, sizeof(pool), &used, s->filter);
	}
	if (rc < 0) {
		LOG_ERR("subscriptions: %d (at most %d topics, %d bytes)", rc, SUBS_MAX,
			SUBS_POOL);
		return rc;
	}
	sl.list_count = n;
	return mqtt_subscribe(&client, &sl);
}

/* Subscriptions, then the Discovery plan (node_mqtt_disc_plan()) step by step. */
static int on_connected(void)
{
	static struct node_mqtt_plan_step plan[PLAN_MAX];
	struct node_mqtt_plan_in in = {
		.full_hook = -1, /* decided while the hooks run (node_mqtt_disc_device/entity) */
		.fota_http = IS_ENABLED(CONFIG_NODE_FOTA_HTTP),
		.diag = IS_ENABLED(CONFIG_NODE_DIAG),
	};
	struct node_mqtt_disc d = {
		.buf = payload, .len = sizeof(payload), .names = &names, .publish = disc_publish};
	struct node_entity *first = NULL;
	size_t steps;
	int rc;

	STRUCT_SECTION_COUNT(node_entity, &in.entities);
	STRUCT_SECTION_COUNT(node_mqtt_discovery, &in.hooks);
	STRUCT_SECTION_COUNT(node_mqtt_publisher, &in.publishers);
	if (in.entities > 0) {
		STRUCT_SECTION_GET(node_entity, 0, &first);
	}
	in.full_entity = node_mqtt_full_device_index(first, in.entities);
	d.full_taken = in.full_entity >= 0;

	steps = node_mqtt_disc_plan(&in, plan, ARRAY_SIZE(plan));
	if (steps > ARRAY_SIZE(plan)) {
		LOG_ERR("Discovery plan: %zu steps, at most %d", steps, PLAN_MAX);
		return -ENOSPC;
	}
	rc = subscribe_all();
	for (size_t i = 0; rc == 0 && i < steps; i++) {
		rc = run_step(&plan[i], &d);
	}
	return rc < 0 ? rc : 0;
}

/* --- incoming --- */

static void core_command(int cmd)
{
	switch (cmd) {
	case NODE_MQTT_CMD_RESTART:
		node_reboot("requested over MQTT");
		break;
	case NODE_MQTT_CMD_INSTALL: {
		LOG_INF("install requested over MQTT");
#if defined(CONFIG_NODE_FOTA_HTTP)
		int rc = node_fota_start(NULL);

		if (rc == -EBUSY) {
			LOG_WRN("FOTA already running");
		} else if (rc != 0) {
			LOG_WRN("FOTA not started: %d", rc);
		}
#else
		LOG_WRN("no HTTP FOTA in this build");
#endif
		break;
	}
	default:
		break;
	}
}

static void on_publish(struct mqtt_client *c, const struct mqtt_publish_param *p)
{
	static char topic[NODE_MQTT_RX_TOPIC_MAX];
	static char buf[NODE_MQTT_RX_PAYLOAD_MAX];
	static const char *filters[SUBS_MAX];
	uint32_t len = p->message.payload.len;
	size_t tlen = p->message.topic.topic.size;
	struct node_mqtt_route r;
	struct node_mqtt_sub *s;
	size_t n = 0;

	/* The topic first: it sits in rx_buf, which reading the payload reuses. */
	if (tlen < sizeof(topic)) {
		memcpy(topic, p->message.topic.topic.utf8, tlen);
		topic[tlen] = '\0';
	}
	/* Always drain the payload; keep it only if it fits. */
	for (uint32_t left = len; left > 0;) {
		uint32_t chunk = MIN(left, sizeof(buf) - 1);

		if (mqtt_readall_publish_payload(c, (uint8_t *)buf, chunk) != 0) {
			return;
		}
		left -= chunk;
	}
	if (tlen >= sizeof(topic) || len >= sizeof(buf)) {
		LOG_WRN("message too long (topic %u, payload %u bytes): dropped",
			(unsigned int)tlen, (unsigned int)len);
		return;
	}
	buf[len] = '\0';
	STRUCT_SECTION_FOREACH(node_mqtt_sub, sub) {
		if (n < ARRAY_SIZE(filters)) {
			filters[n++] = sub->filter;
		}
	}
	r = node_mqtt_route(t_base, topic, tlen, buf, len, filters, n);
	if (r.kind == NODE_MQTT_ROUTE_CORE) {
		core_command(r.core_cmd);
	} else if (r.kind == NODE_MQTT_ROUTE_SUB) {
		STRUCT_SECTION_GET(node_mqtt_sub, r.sub_index, &s);
		s->handler(topic + strlen(t_base) + 1, buf, len);
	}
}

static void mqtt_evt(struct mqtt_client *c, const struct mqtt_evt *evt)
{
	switch (evt->type) {
	case MQTT_EVT_CONNACK:
		if (evt->result == 0) {
			connected = true;
		} else {
			LOG_WRN("broker refused: %d", evt->result);
			closed = true;
		}
		break;
	case MQTT_EVT_DISCONNECT:
		closed = true;
		break;
	case MQTT_EVT_PUBLISH:
		on_publish(c, &evt->param.publish);
		break;
	default:
		break;
	}
}

/* --- connection --- */

static int resolve(void)
{
	struct zsock_addrinfo hints = {.ai_family = NET_AF_INET, .ai_socktype = NET_SOCK_STREAM};
	struct zsock_addrinfo *res;
	char port_text[6];
	int rc;

	snprintf(port_text, sizeof(port_text), "%u", port);
	rc = zsock_getaddrinfo(host, port_text, &hints, &res);
	if (rc != 0) {
		LOG_WRN("can't resolve %s: %d", host, rc);
		return -EHOSTUNREACH;
	}
	memcpy(&broker, res->ai_addr, MIN(res->ai_addrlen, sizeof(broker)));
	zsock_freeaddrinfo(res);
	return 0;
}

static int connect_broker(void)
{
	static char client_id[32];
	int rc;

	rc = node_mqtt_fmt_client_id(client_id, sizeof(client_id), node_host_prefix(),
				     node_device_id());
	if (rc < 0) {
		return rc;
	}
	mqtt_client_init(&client);
	client.broker = &broker;
	client.evt_cb = mqtt_evt;
	client.client_id = utf8(client_id);
	client.protocol_version = MQTT_VERSION_3_1_1;
	client.transport.type = MQTT_TRANSPORT_NON_SECURE;
	client.rx_buf = rx_buf;
	client.rx_buf_size = sizeof(rx_buf);
	client.tx_buf = tx_buf;
	client.tx_buf_size = sizeof(tx_buf);
	client.clean_session = 1;
	if (user[0] != '\0') {
		user_utf8 = utf8(user);
		client.user_name = &user_utf8;
	}
	if (node_config_secret_copy("pass", pass, sizeof(pass)) > 0) {
		pass_utf8 = utf8(pass);
		client.password = &pass_utf8;
	}
	will_topic = (struct mqtt_topic){.topic = utf8(t_status), .qos = MQTT_QOS_0_AT_MOST_ONCE};
	will_msg = utf8("offline");
	client.will_topic = &will_topic;
	client.will_message = &will_msg;
	client.will_retain = 1;

	connected = false;
	closed = false;
	rc = mqtt_connect(&client);
	/* CONNECT is encoded and handed to TCP (or failed): drop the client's copies. */
	zeroize(pass, sizeof(pass));
	zeroize(&pass_utf8, sizeof(pass_utf8));
	zeroize(tx_buf, sizeof(tx_buf));
	client.password = NULL;
	if (rc == 0) {
		atomic_set(&tcp_up, 1);
	}
	return rc;
}

/* One session: on_connected's result, or -ENOTCONN when it never got that far. */
static int session(void)
{
	struct zsock_pollfd fds[2] = {
		{.events = ZSOCK_POLLIN},
		{.fd = wake_fd, .events = ZSOCK_POLLIN},
	};
	int64_t next_diag = 0;
	int result = -ENOTCONN;
	bool ready = false;

	while (!closed && atomic_get(&online)) {
		int ka = mqtt_keepalive_time_left(&client);
		int rc = 0;
		int n;

		feed();
		if (atomic_get(&going_down)) {
			say_offline();
			k_sem_give(&down_done);
			break;
		}
		fds[0].fd = client.transport.tcp.sock;
		n = zsock_poll(fds, wake_fd >= 0 ? 2 : 1, ka >= 0 ? MIN(POLL_MS, ka) : POLL_MS);
		if (n > 0 && (fds[1].revents & ZSOCK_POLLIN) != 0) {
			zvfs_eventfd_t v;

			(void)zvfs_eventfd_read(wake_fd, &v);
		}
		if (n > 0 && fds[0].revents != 0) {
			rc = mqtt_input(&client);
		}
		if (rc == 0 && !closed) {
			rc = mqtt_live(&client);
			rc = rc == -EAGAIN ? 0 : rc;
		}
		if (rc == 0 && node_mqtt_ping_lost(client.unacked_ping)) {
			LOG_WRN("broker silent: %d pings unanswered", client.unacked_ping);
			rc = -ETIMEDOUT;
		}
		if (rc == 0 && connected && !ready) {
			LOG_INF("connected to %s:%u", host, port);
			in_session = true;
			rc = on_connected();
			result = rc;
			ready = true;
#if defined(CONFIG_NODE_HEALTH)
			if (node_mqtt_confirm_now(rc)) {
				node_health_image_ok();
			}
#endif
			next_diag = k_uptime_get() + DIAG_MS;
		}
		if (rc == 0 && ready && IS_ENABLED(CONFIG_NODE_DIAG) &&
		    (atomic_cas(&diag_dirty, 1, 0) || k_uptime_get() >= next_diag)) {
			rc = publish_diag();
			next_diag = k_uptime_get() + DIAG_MS;
		}
		if (rc == 0 && ready && atomic_cas(&version_dirty, 1, 0)) {
			rc = publish_version();
		}
		STRUCT_SECTION_FOREACH(node_mqtt_publisher, p) {
			if (rc == 0 && ready && atomic_cas(p->dirty, 1, 0)) {
				rc = p->fn();
			}
		}
		if (rc != 0) {
			LOG_WRN("connection error: %d", rc);
			break;
		}
	}
	in_session = false;
	return result;
}

/* The station (or default) interface is up with an IPv4 address, as L4_CONNECTED reports. */
static bool link_ready(void)
{
#if defined(CONFIG_NODE_WIFI)
	struct net_if *iface = net_if_get_wifi_sta(); /* not the Setup mode AP */
#else
	struct net_if *iface = net_if_get_default();
#endif

	return iface != NULL && net_if_is_up(iface) &&
	       net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED) != NULL;
}

/*
 * The connect policy's delay. Network up (kick) shortens it to the policy's kicked delay: 0 for
 * the first attempt, else never below 5 s. kicked: the kick came during the offline wait.
 */
static void back_off(struct node_mqtt_conn_policy *policy, bool kicked)
{
	uint32_t delay = node_mqtt_conn_next_delay_ms(policy, kicked);
	int64_t start = k_uptime_get();

	if (kicked) {
		k_sleep(K_MSEC(delay));
		return;
	}
	if (delay > 0 && k_sem_take(&kick, K_MSEC(delay)) == 0) {
		uint32_t short_ms = node_mqtt_conn_next_delay_ms(policy, true);
		int64_t spent = k_uptime_get() - start;

		if (spent < (int64_t)short_ms) {
			k_sleep(K_MSEC(short_ms - (uint32_t)spent));
		}
	}
}

static void thread_main(void *p1, void *p2, void *p3)
{
	struct node_mqtt_conn_policy policy = {0};
	bool kicked = false;

	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
#if defined(CONFIG_NODE_HEALTH)
	wdt_ch = node_wdt_add(WDT_MS, "mqtt");
#endif
	for (;;) {
		bool tcp_ok;
		int rc = -ENOTCONN;

		feed();
		if (atomic_get(&going_down)) {
			k_sleep(K_SECONDS(1)); /* the restart is coming */
			continue;
		}
		if (!atomic_get(&online)) {
			/* A network-up kick is kept for the back-off below. */
			bool got = k_sem_take(&kick, K_SECONDS(60)) == 0;

			if (node_mqtt_link_missed(got, link_ready())) {
				LOG_WRN("network up without its event: connecting");
				atomic_set(&online, 1);
				got = true;
			}
			kicked = got || kicked;
			continue;
		}
		back_off(&policy, kicked); /* at most 60 s: well inside the watchdog */
		kicked = false;
		if (atomic_get(&going_down) || !atomic_get(&online)) {
			continue;
		}
		tcp_ok = resolve() == 0 && connect_broker() == 0;
		if (tcp_ok) {
			rc = session();
			mqtt_abort(&client);
			atomic_clear(&tcp_up);
			LOG_INF("disconnected");
		}
		node_mqtt_conn_result(&policy, tcp_ok, rc);
	}
}

/* --- start --- */

static struct net_mgmt_event_callback l4_cb;

static void l4_event(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);
	if (event == NET_EVENT_L4_CONNECTED) {
		LOG_INF("network up");
		atomic_set(&online, 1);
		k_sem_give(&kick);
	} else if (event == NET_EVENT_L4_DISCONNECTED) {
		LOG_INF("network down");
		atomic_set(&online, 0);
		wake();
	}
}

int node_mqtt_start(void)
{
	const char *id = node_device_id();
	int rc;

	/* Broker and topics are fixed until the restart (zled): changes apply after it. */
	if (node_config_get("host", host, sizeof(host)) < 0) {
		host[0] = '\0';
	}
	if (node_config_get("user", user, sizeof(user)) < 0) {
		user[0] = '\0';
	}
	port = node_cfg.port;
	if (node_config_get("prefix", prefix, sizeof(prefix)) < 0) {
		prefix[0] = '\0';
	}
	if (node_config_get("discovery", discovery, sizeof(discovery)) < 0) {
		discovery[0] = '\0';
	}
	names = (struct node_mqtt_names){
		.uid = node_uid_prefix(),
		.id = id,
		.prefix = prefix,
		.disc = discovery,
		.product = CONFIG_NODE_PRODUCT_NAME,
		.model = CONFIG_NODE_DEVICE_MODEL,
		.app_version = APP_VERSION_TEXT,
		.release_url = CONFIG_NODE_RELEASE_URL,
		.release_title = CONFIG_NODE_RELEASE_TITLE,
	};
	rc = node_mqtt_fmt_base(t_base, sizeof(t_base), prefix, id);
	rc = rc < 0 ? rc : node_mqtt_fmt_topic(t_status, sizeof(t_status), t_base, "status");
	rc = rc < 0 ? rc : node_mqtt_fmt_topic(t_diag, sizeof(t_diag), t_base, "diag");
	rc = rc < 0 ? rc : node_mqtt_fmt_topic(t_version, sizeof(t_version), t_base, "version");
	if (rc < 0) {
		LOG_ERR("MQTT topics: %d", rc);
		return rc;
	}
	wake_fd = zvfs_eventfd(0, ZVFS_EFD_NONBLOCK);
	if (wake_fd < 0) {
		LOG_WRN("MQTT eventfd: %d (state changes wait for the poll)", errno);
	}
	net_mgmt_init_event_callback(&l4_cb, l4_event,
				     NET_EVENT_L4_CONNECTED | NET_EVENT_L4_DISCONNECTED);
	net_mgmt_add_event_callback(&l4_cb);
	conn_mgr_mon_resend_status();
	k_thread_start(node_mqtt_tid);
	return 0;
}
