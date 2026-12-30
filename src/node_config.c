/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Field descriptors (ADR-0002): parse and format, the "app/" settings handler and the core
 * Fields. Values are stored as ASCII text without a NUL, as the Applications wrote them before
 * the module (ADR-0003); an empty optional STR is one NUL byte (ISSUE-0012). Stored values are
 * never logged: a Field may hold a secret.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <node/config.h>

#include "node_internal.h"
#include "tz.h"

LOG_MODULE_REGISTER(node, CONFIG_NODE_LOG_LEVEL);

#define KEY_MAX NODE_FIELD_KEY_MAX

/*
 * Serialises node_config_set/clear (and get). Held around settings_save_one()/settings_delete(),
 * which take the settings lock; settings_load() holds the settings lock while it calls app_set().
 * So cfg_lock is NEVER taken inside a settings handler (lock-order inversion = deadlock).
 */
static K_MUTEX_DEFINE(cfg_lock);

/* memset() the compiler may not drop as a dead store: the buffer may hold a secret. */
static void node_zeroize(void *p, size_t n)
{
	volatile uint8_t *v = p;

	while (n-- > 0) {
		*v++ = 0;
	}
}

/* --- parse / format --- */

/* Plain decimal, a leading '-' only if allowed; saturates far outside any int32 range. */
static int parse_num(const char *t, bool allow_neg, int64_t *out)
{
	bool neg = (*t == '-');
	int64_t v = 0;

	if (neg) {
		if (!allow_neg) {
			return -EINVAL;
		}
		t++;
	}
	if (*t == '\0') {
		return -EINVAL;
	}
	for (; *t != '\0'; t++) {
		if (*t < '0' || *t > '9') {
			return -EINVAL;
		}
		if (v < 10000000000LL) {
			v = v * 10 + (*t - '0');
		}
	}
	*out = neg ? -v : v;
	return 0;
}

/* strnlen() without needing POSIX from the host C library (native_sim). */
static size_t bounded_len(const char *s, size_t max)
{
	const char *z = memchr(s, '\0', max);

	return z != NULL ? (size_t)(z - s) : max;
}

static bool num_size_ok(const struct node_field *f)
{
	return f->size == 1 || f->size == 2 || f->size == 4;
}

/* Whether v is representable in the Field's storage type (size and signedness). */
static bool num_fits(const struct node_field *f, int64_t v)
{
	int bits = f->size * 8;

	if (f->type == NODE_FT_INT) {
		int64_t hi = ((int64_t)1 << (bits - 1)) - 1;

		return v >= -hi - 1 && v <= hi;
	}
	return v >= 0 && v <= (int64_t)((1ULL << bits) - 1);
}

static void store_num(const struct node_field *f, int64_t v)
{
	union {
		int8_t s8;
		int16_t s16;
		int32_t s32;
		uint8_t u8;
		uint16_t u16;
		uint32_t u32;
	} n;

	if (f->type == NODE_FT_INT) {
		if (f->size == 4) {
			n.s32 = (int32_t)v;
		} else if (f->size == 2) {
			n.s16 = (int16_t)v;
		} else {
			n.s8 = (int8_t)v;
		}
	} else {
		if (f->size == 4) {
			n.u32 = (uint32_t)v;
		} else if (f->size == 2) {
			n.u16 = (uint16_t)v;
		} else {
			n.u8 = (uint8_t)v;
		}
	}
	memcpy(f->ptr, &n, f->size);
}

static int64_t load_num(const struct node_field *f)
{
	union {
		int8_t s8;
		int16_t s16;
		int32_t s32;
		uint8_t u8;
		uint16_t u16;
		uint32_t u32;
	} n;

	memcpy(&n, f->ptr, f->size);
	if (f->type == NODE_FT_INT) {
		return f->size == 4 ? n.s32 : f->size == 2 ? n.s16 : n.s8;
	}
	return f->size == 4 ? n.u32 : f->size == 2 ? n.u16 : n.u8;
}

static int check(const struct node_field *f, const char *text)
{
	return (f->check != NULL && f->check(f, text) != 0) ? -EINVAL : 0;
}

static int parse_number(const struct node_field *f, const char *text, bool strict)
{
	int64_t v;
	int rc;

	if (!num_size_ok(f)) {
		return -EINVAL;
	}
	rc = parse_num(text, f->type == NODE_FT_INT, &v);
	if (rc == 0) {
		rc = check(f, text);
	}
	if (rc != 0) {
		return rc;
	}
	if (v < f->min || v > f->max) {
		if (strict || (f->flags & NODE_FF_LOAD_IGNORE)) {
			return -ERANGE;
		}
		v = CLAMP(v, f->min, f->max);
	}
	/* Defence in depth against a hand-written descriptor whose range exceeds its storage. */
	if (!num_fits(f, v)) {
		return -ERANGE;
	}
	store_num(f, v);
	return 0;
}

static int parse_string(const struct node_field *f, const char *text, bool strict)
{
	size_t n = bounded_len(text, f->size);

	if (n >= f->size) {
		return -E2BIG;
	}
	if (strict && (((f->flags & NODE_FF_REQUIRED) && n == 0) || n < (size_t)MAX(f->min, 0))) {
		return -EINVAL;
	}
	if (check(f, text) != 0) {
		return -EINVAL;
	}
	/* Zero the tail too: no bytes of an older (secret) value stay behind. */
	memset(f->ptr, 0, f->size);
	memcpy(f->ptr, text, n);
	return 0;
}

static int parse_bool(const struct node_field *f, const char *text, bool strict)
{
	if (f->size != sizeof(bool)) {
		return -EINVAL;
	}
	if (strict && strcmp(text, "0") != 0 && strcmp(text, "1") != 0) {
		return -EINVAL;
	}
	if (check(f, text) != 0) {
		return -EINVAL;
	}
	/* Load reads what zled wrote: "1" is on, anything else off. */
	*(bool *)f->ptr = (text[0] == '1');
	return 0;
}

static int parse_enum(const struct node_field *f, const char *text)
{
	if (!num_size_ok(f) || f->choices == NULL) {
		return -EINVAL;
	}
	for (uint8_t i = 0; i < f->n_choices; i++) {
		if (strcmp(text, f->choices[i]) == 0) {
			if (!num_fits(f, i)) {
				return -ERANGE;
			}
			if (check(f, text) != 0) {
				return -EINVAL;
			}
			store_num(f, i);
			return 0;
		}
	}
	return -EINVAL;
}

int node_field_parse(const struct node_field *f, const char *text, bool strict)
{
	if (f == NULL || text == NULL || f->ptr == NULL) {
		return -EINVAL;
	}
	switch (f->type) {
	case NODE_FT_STR:
	case NODE_FT_SECRET:
		return parse_string(f, text, strict);
	case NODE_FT_UINT:
	case NODE_FT_INT:
		return parse_number(f, text, strict);
	case NODE_FT_BOOL:
		return parse_bool(f, text, strict);
	case NODE_FT_ENUM:
		return parse_enum(f, text);
	default:
		return -EINVAL;
	}
}

static int put(size_t len, int n)
{
	return (n < 0 || (size_t)n >= len) ? -ENOSPC : n;
}

int node_field_format(const struct node_field *f, char *buf, size_t len)
{
	int64_t v;

	if (f == NULL || f->ptr == NULL || (buf == NULL && len > 0)) {
		return -EINVAL;
	}
	switch (f->type) {
	case NODE_FT_SECRET:
		return -EPERM;
	case NODE_FT_STR:
		return put(len, snprintf(buf, len, "%.*s", (int)bounded_len(f->ptr, f->size),
					 (const char *)f->ptr));
	case NODE_FT_UINT:
	case NODE_FT_INT:
		if (!num_size_ok(f)) {
			return -EINVAL;
		}
		return put(len, snprintf(buf, len, "%lld", (long long)load_num(f)));
	case NODE_FT_BOOL:
		return put(len, snprintf(buf, len, "%d", *(const bool *)f->ptr ? 1 : 0));
	case NODE_FT_ENUM:
		if (!num_size_ok(f) || f->choices == NULL) {
			return -EINVAL;
		}
		v = load_num(f);
		if (v < 0 || v >= f->n_choices) {
			return -EINVAL;
		}
		return put(len, snprintf(buf, len, "%s", f->choices[v]));
	default:
		return -EINVAL;
	}
}

const struct node_field *node_field_find(const char *key)
{
	if (key == NULL) {
		return NULL;
	}
	STRUCT_SECTION_FOREACH(node_field_group, g) {
		for (size_t i = 0; i < g->count; i++) {
			if (strcmp(g->fields[i].key, key) == 0) {
				return &g->fields[i];
			}
		}
	}
	return NULL;
}

/* --- settings I/O --- */

const char *node_field_tree(const struct node_field *f)
{
	return (f->flags & NODE_FF_NODE_KEY) ? "node" : "app";
}

static int field_name(char *name, size_t size, const struct node_field *f)
{
	int n = snprintf(name, size, "%s/%s", node_field_tree(f), f->key);

	return (n < 0 || (size_t)n >= size) ? -ENAMETOOLONG : 0;
}

int node_config_set(const char *key, const char *text)
{
	/* Parse target, so storage changes only after the save succeeded. */
	static union {
		char s[NODE_FIELD_STR_MAX];
		uint32_t align;
	} scratch;
	const struct node_field *f = node_field_find(key);
	struct node_field tmp;
	char name[sizeof("node/") + KEY_MAX];
	char num[24];
	const char *value;
	int rc;

	if (f == NULL) {
		return -ENOENT;
	}
	if (text == NULL) {
		return -EINVAL;
	}
	if (f->size > sizeof(scratch)) {
		return -ENOTSUP;
	}
	rc = field_name(name, sizeof(name), f);
	if (rc != 0) {
		return rc;
	}

	k_mutex_lock(&cfg_lock, K_FOREVER);
	tmp = *f;
	tmp.ptr = &scratch;
	memcpy(&scratch, f->ptr, f->size);
	rc = node_field_parse(&tmp, text, true);
	if (rc != 0) {
		goto out;
	}
	if (f->type == NODE_FT_STR || f->type == NODE_FT_SECRET) {
		value = scratch.s;
	} else {
		rc = node_field_format(&tmp, num, sizeof(num));
		if (rc < 0) {
			goto out;
		}
		value = num;
	}
	/*
	 * As zled wrote it: the characters, no NUL. An empty STR is one NUL byte instead
	 * (ISSUE-0012): 0 bytes delete the key on NVS and the default would come back. zled's
	 * loader appends a NUL to what it reads, so a rollback reads "" as well. An empty
	 * SECRET keeps zled's 0 bytes (no key).
	 */
	if (f->type == NODE_FT_STR && value[0] == '\0') {
		rc = settings_save_one(name, "", 1);
	} else {
		rc = settings_save_one(name, value, strlen(value));
	}
	if (rc == 0) {
		memcpy(f->ptr, &scratch, f->size);
	}
out:
	node_zeroize(&scratch, sizeof(scratch));
	k_mutex_unlock(&cfg_lock);
	/* Outside cfg_lock: the hook may read Fields (node_config_get) or set others. */
	if (rc == 0 && f->on_change != NULL) {
		f->on_change(f);
	}
	return rc;
}

int node_config_get(const char *key, char *buf, size_t len)
{
	const struct node_field *f = node_field_find(key);
	int rc;

	if (f == NULL) {
		return -ENOENT;
	}
	k_mutex_lock(&cfg_lock, K_FOREVER);
	rc = node_field_format(f, buf, len);
	k_mutex_unlock(&cfg_lock);
	return rc;
}

int node_config_secret_copy(const char *key, char *buf, size_t len)
{
	const struct node_field *f = node_field_find(key);
	size_t n;
	int rc;

	if (f == NULL) {
		return -ENOENT;
	}
	if (f->type != NODE_FT_SECRET || len == 0) {
		return -EINVAL;
	}
	k_mutex_lock(&cfg_lock, K_FOREVER);
	n = bounded_len(f->ptr, f->size);
	if (n >= len) {
		buf[0] = '\0';
		rc = -ENOSPC;
	} else {
		memcpy(buf, f->ptr, n);
		buf[n] = '\0';
		rc = (int)n;
	}
	k_mutex_unlock(&cfg_lock);
	return rc;
}

bool node_config_is_set(const char *key)
{
	const struct node_field *f = node_field_find(key);

	if (f == NULL) {
		return false;
	}
	if (f->type == NODE_FT_STR || f->type == NODE_FT_SECRET) {
		return ((const char *)f->ptr)[0] != '\0';
	}
	return true;
}

int node_config_clear(const char *key)
{
	const struct node_field *f = node_field_find(key);
	char name[sizeof("node/") + KEY_MAX];
	int rc;

	if (f == NULL) {
		return -ENOENT;
	}
	if (f->type != NODE_FT_SECRET) {
		return -EINVAL;
	}
	rc = field_name(name, sizeof(name), f);
	if (rc != 0) {
		return rc;
	}
	k_mutex_lock(&cfg_lock, K_FOREVER);
	rc = settings_delete(name);
	if (rc == 0) {
		memset(f->ptr, 0, f->size);
	}
	k_mutex_unlock(&cfg_lock);
	if (rc == 0 && f->on_change != NULL) {
		f->on_change(f);
	}
	return rc;
}

/*
 * Loads one stored Field of `tree` ("app" or "node"): every key there is a Field of that tree.
 * Logs keys, never values. Runs under the settings lock: takes no cfg_lock (see there).
 */
static int load_field(const char *tree, const char *key, size_t len, settings_read_cb read_cb,
		      void *cb_arg)
{
	const struct node_field *f = node_field_find(key);
	char text[NODE_FIELD_STR_MAX];
	ssize_t n;
	int rc;

	if (f == NULL || strcmp(node_field_tree(f), tree) != 0) {
		LOG_WRN("%s/%s: unknown key ignored", tree, key ? key : "");
		rc = -ENOENT;
		goto out;
	}
	if (len >= sizeof(text)) {
		LOG_WRN("%s/%s: stored value too long, default kept", tree, key);
		rc = -E2BIG;
		goto out;
	}
	n = read_cb(cb_arg, text, len);
	if (n < 0) {
		LOG_WRN("%s/%s: read failed (%d)", tree, key, (int)n);
		rc = (int)n;
		goto out;
	}
	/* Exactly the bytes read; a NUL inside is not text we wrote. */
	text[n] = '\0';
	/*
	 * One NUL byte is an empty optional STR (ISSUE-0012). Load parses non-strict, so a
	 * REQUIRED STR or one with a minimum length is excluded here (node_config_set never
	 * writes the marker for them) and falls through to "not text" below.
	 */
	if (n == 1 && text[0] == '\0' && f->type == NODE_FT_STR &&
	    !(f->flags & NODE_FF_REQUIRED) && f->min <= 0) {
		n = 0;
	}
	if (strlen(text) != (size_t)n) {
		LOG_WRN("%s/%s: stored value not text, default kept", tree, key);
		rc = -EINVAL;
		goto out;
	}
	rc = node_field_parse(f, text, false);
	if (rc == -ERANGE && (f->flags & NODE_FF_LOAD_IGNORE)) {
		LOG_WRN("%s/%s: stored value out of range, default kept", tree, key);
		rc = 0;
	} else if (rc != 0) {
		LOG_WRN("%s/%s: stored value refused (%d), default kept", tree, key, rc);
	}
out:
	node_zeroize(text, sizeof(text));
	return rc;
}

/* The only handler of "app/": the Applications' Fields and the module's first ones. */
static int app_set(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	return load_field("app", key, len, read_cb, cb_arg);
}

SETTINGS_STATIC_HANDLER_DEFINE(node_app, "app", NULL, app_set, NULL, NULL);

/* "node/": module Fields added after v0.1 (NODE_FF_NODE_KEY, ADR-0003). */
static int node_set(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	return load_field("node", key, len, read_cb, cb_arg);
}

SETTINGS_STATIC_HANDLER_DEFINE(node_node, "node", NULL, node_set, NULL, NULL);

/* --- core Fields --- */

struct node_config node_cfg = {
	.host = CONFIG_NODE_MQTT_HOST,
	.port = CONFIG_NODE_MQTT_PORT,
	.prefix = CONFIG_NODE_MQTT_TOPIC_PREFIX,
	.discovery = CONFIG_NODE_HA_DISCOVERY_PREFIX,
	.fw_url = CONFIG_NODE_FW_URL,
	.ntp = CONFIG_NODE_NTP_SERVER,
	.tz = CONFIG_NODE_TZ,
};

BUILD_ASSERT(sizeof(CONFIG_NODE_MQTT_HOST) <= sizeof(node_cfg.host), "NODE_MQTT_HOST too long");
BUILD_ASSERT(sizeof(CONFIG_NODE_MQTT_TOPIC_PREFIX) <= sizeof(node_cfg.prefix),
	     "NODE_MQTT_TOPIC_PREFIX too long");
BUILD_ASSERT(sizeof(CONFIG_NODE_HA_DISCOVERY_PREFIX) <= sizeof(node_cfg.discovery),
	     "NODE_HA_DISCOVERY_PREFIX too long");
BUILD_ASSERT(sizeof(CONFIG_NODE_FW_URL) <= sizeof(node_cfg.fw_url), "NODE_FW_URL too long");
BUILD_ASSERT(sizeof(CONFIG_NODE_NTP_SERVER) <= sizeof(node_cfg.ntp), "NODE_NTP_SERVER too long");
BUILD_ASSERT(sizeof(CONFIG_NODE_TZ) <= sizeof(node_cfg.tz), "NODE_TZ too long");

/* A new zone or server applies at once (node_clock); without the clock nothing uses them. */
#if defined(CONFIG_NODE_CLOCK)
#define TZ_ON_CHANGE  node_clock_tz_changed
#define NTP_ON_CHANGE node_clock_ntp_changed
#else
#define TZ_ON_CHANGE  NULL
#define NTP_ON_CHANGE NULL
#endif

/* The page's time zone presets (node_web_page.c). */
#if defined(CONFIG_NODE_WEB_PAGE)
#define TZ_UI (&node_web_tz_ui)
#else
#define TZ_UI NULL
#endif

static int tz_check(const struct node_field *f, const char *text)
{
	struct tz z;

	ARG_UNUSED(f);
	return tz_parse(text, &z);
}

/*
 * Core groups: ranked before every Application group, in the order of the page. MQTT reads host,
 * port, user and the prefixes at node_start() (NODE_FF_REBOOT: the shell says so); the password
 * is read for each connection.
 */
Z_NODE_FIELDS_DEFINE(0_, g10_mqtt, "MQTT", "MQTT broker", NODE_FG_GRID, NULL,
		     NODE_FIELD_STR("host", "Host", node_cfg.host,
				    NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE | NODE_FF_REBOOT),
		     NODE_FIELD_UINT("port", "Port", node_cfg.port, 1, 65535,
				     NODE_FF_SMP_WRITABLE | NODE_FF_REBOOT),
		     NODE_FIELD_STR("user", "User", node_cfg.user,
				    NODE_FF_SMP_WRITABLE | NODE_FF_REBOOT),
		     NODE_FIELD_SECRET("pass", "Password", node_cfg.pass, NODE_FF_KEEP_EMPTY));

Z_NODE_FIELDS_DEFINE(0_, g11_topics, "MQTT", "Topics", 0, NULL,
		     {.key = "prefix",
		      .label = "Topic prefix",
		      .hint = "The device ID is appended: prefix/<id>/…",
		      .ptr = node_cfg.prefix,
		      .size = sizeof(node_cfg.prefix),
		      .type = NODE_FT_STR,
		      .flags = NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE | NODE_FF_REBOOT},
		     NODE_FIELD_STR("discovery", "Home Assistant discovery prefix",
				    node_cfg.discovery,
				    NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE | NODE_FF_REBOOT));

Z_NODE_FIELDS_DEFINE(0_, g20_firmware, "Firmware", "Firmware update", 0, NULL,
		     {.key = "fw_url",
		      .label = "Image URL",
		      .hint = "Plain http://, e.g. Home Assistant's /local/. Used by Install in "
			      "Home Assistant.",
		      .ptr = node_cfg.fw_url,
		      .size = sizeof(node_cfg.fw_url),
		      .type = NODE_FT_STR,
		      .flags = NODE_FF_SMP_WRITABLE});

Z_NODE_FIELDS_DEFINE(0_, g30_time, "Time", "Clock", NODE_FG_GRID, NULL,
		     {.key = "ntp",
		      .label = "NTP server",
		      .hint = "Asked when the router offers none by DHCP. Empty: the router's only.",
		      .ptr = node_cfg.ntp,
		      .size = sizeof(node_cfg.ntp),
		      .type = NODE_FT_STR,
		      .flags = NODE_FF_SMP_WRITABLE,
		      .on_change = NTP_ON_CHANGE},
		     {.key = "tz",
		      .label = "Time zone",
		      .hint = "POSIX TZ string; pick one or type your own.",
		      .ptr = node_cfg.tz,
		      .size = sizeof(node_cfg.tz),
		      .type = NODE_FT_STR,
		      .flags = NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE,
		      .check = tz_check,
		      .on_change = TZ_ON_CHANGE,
		      .ui = TZ_UI});

/* --- messages of a failed set (Configuration page, shell, SMP) --- */

void node_tenths_fmt(char *buf, size_t size, int32_t v)
{
	uint32_t a = v < 0 ? 0U - (uint32_t)v : (uint32_t)v;

	snprintf(buf, size, "%s%u.%u", v < 0 ? "-" : "", (unsigned int)(a / 10),
		 (unsigned int)(a % 10));
}

void node_field_range(const struct node_field *f, char *buf, size_t len)
{
	if (f->type == NODE_FT_INT && (f->flags & NODE_FF_TENTHS)) {
		char lo[16], hi[16];

		node_tenths_fmt(lo, sizeof(lo), f->min);
		node_tenths_fmt(hi, sizeof(hi), f->max);
		snprintf(buf, len, "%s to %s", lo, hi);
	} else if (f->type == NODE_FT_INT) {
		snprintf(buf, len, "%d to %d", (int)f->min, (int)f->max);
	} else {
		snprintf(buf, len, "%u-%u", (unsigned int)f->min, (unsigned int)f->max);
	}
}

/* "not a, b or c" of an ENUM's choices, cut to len. */
static void choices_msg(const struct node_field *f, char *buf, size_t len)
{
	size_t n = 0;

	n += snprintf(buf, len, "not ");
	for (uint8_t i = 0; i < f->n_choices && n < len; i++) {
		const char *sep = i == 0 ? "" : (i + 1 == f->n_choices ? " or " : ", ");

		n += snprintf(buf + n, len - n, "%s%s", sep, f->choices[i]);
	}
}

const char *node_config_errmsg_buf(const struct node_field *f, int rc, char *buf, size_t len)
{
	if (f == NULL || rc == -ENOENT) {
		return "no such key";
	}
	if (rc == -E2BIG) {
		return "value too long";
	}
	if (rc != -EINVAL && rc != -ERANGE) {
		return "storing failed";
	}
	switch (f->type) {
	case NODE_FT_UINT:
	case NODE_FT_INT:
		if (len < sizeof("not ")) {
			return "out of range";
		}
		strcpy(buf, "not ");
		node_field_range(f, buf + 4, len - 4);
		return buf;
	case NODE_FT_BOOL:
		return "not 0 or 1";
	case NODE_FT_ENUM:
		if (f->choices == NULL || f->n_choices == 0 || len == 0) {
			return "invalid";
		}
		choices_msg(f, buf, len);
		return buf;
	case NODE_FT_STR:
	case NODE_FT_SECRET:
		/*
		 * -EINVAL of a string: its check(), else REQUIRED empty, else too short. The text
		 * is not known here, so a check() failure wins over REQUIRED (an empty tz is "not
		 * a POSIX TZ string").
		 */
		if (f->check == tz_check) {
			return "not a POSIX TZ string";
		}
		if (f->check != NULL) {
			return "invalid";
		}
		if (f->min > 0 && len > 0) {
			snprintf(buf, len, "at least %d characters", (int)f->min);
			return buf;
		}
		return "required";
	default:
		return "invalid";
	}
}

#if defined(CONFIG_ZTEST)
/* Test seam only: one static buffer, not for concurrent callers (node_internal.h). */
const char *node_config_errmsg(const struct node_field *f, int rc)
{
	static char buf[NODE_CONFIG_ERRMSG_MAX];

	return node_config_errmsg_buf(f, rc, buf, sizeof(buf));
}
#endif
