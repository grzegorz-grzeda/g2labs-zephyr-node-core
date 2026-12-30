/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Diagnostics JSON and reset cause names: pure, no kernel calls (unit tested on native_sim).
 * The JSON is byte for byte zled's diag_json() (Home Assistant value_templates read it,
 * ADR-0003), with two deliberate changes: string values are JSON-escaped (a network name is
 * untrusted text), and "app"/"node" versions are appended last.
 */

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/sys/util.h>
#include <node/diag.h>

/* Bounded writer: counts every byte, stores only what fits before the NUL slot. */
struct out {
	char *buf;
	size_t len;
	size_t pos;
};

static void put_c(struct out *o, char c)
{
	if (o->pos + 1 < o->len) {
		o->buf[o->pos] = c;
	}
	o->pos++;
}

static void put_raw(struct out *o, const char *s)
{
	if (s == NULL) {
		return;
	}
	while (*s != '\0') {
		put_c(o, *s++);
	}
}

/* `"` `\` \n \r \t short, other control chars \u00XX, bytes >= 0x80 (UTF-8) unchanged. */
static void put_esc(struct out *o, const char *s)
{
	static const char hex[] = "0123456789abcdef";

	if (s == NULL) {
		return;
	}
	for (; *s != '\0'; s++) {
		unsigned char c = (unsigned char)*s;

		switch (c) {
		case '"':
		case '\\':
			put_c(o, '\\');
			put_c(o, (char)c);
			break;
		case '\n':
			put_raw(o, "\\n");
			break;
		case '\r':
			put_raw(o, "\\r");
			break;
		case '\t':
			put_raw(o, "\\t");
			break;
		default:
			if (c < 0x20) {
				put_raw(o, "\\u00");
				put_c(o, hex[c >> 4]);
				put_c(o, hex[c & 0x0f]);
			} else {
				put_c(o, (char)c);
			}
			break;
		}
	}
}

/* ,"key":"escaped value" */
static void put_str(struct out *o, const char *key, const char *val)
{
	put_raw(o, ",\"");
	put_raw(o, key);
	put_raw(o, "\":\"");
	put_esc(o, val);
	put_c(o, '"');
}

static void put_num(struct out *o, const char *key, const char *fmt, ...)
{
	char num[24];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(num, sizeof(num), fmt, ap);
	va_end(ap);
	put_raw(o, ",\"");
	put_raw(o, key);
	put_raw(o, "\":");
	put_raw(o, num);
}

int node_diag_format(char *buf, size_t len, const struct node_diag_values *v)
{
	struct out o = {.buf = buf, .len = len};
	char num[24];

	if (buf == NULL || v == NULL) {
		return -EINVAL;
	}
	snprintf(num, sizeof(num), "%d", v->rssi);
	put_raw(&o, "{\"rssi\":");
	put_raw(&o, num);
	put_str(&o, "ssid", v->ssid);
	put_num(&o, "channel", "%u", v->channel);
	if (v->bssid != NULL) {
		put_str(&o, "bssid", v->bssid);
		put_num(&o, "networks", "%u", v->networks);
	}
	put_str(&o, "ip", v->ip);
	put_num(&o, "uptime", "%u", (unsigned int)v->uptime_s);
	put_str(&o, "reset", v->reset);
	put_raw(&o, v->extra);
	if (v->time != NULL && v->synced != NULL) {
		put_str(&o, "time", v->time);
		put_str(&o, "synced", v->synced);
	} else {
		put_raw(&o, ",\"time\":null,\"synced\":null");
	}
	put_str(&o, "app", v->app_version);
	put_str(&o, "node", v->node_version);
	if (v->devkey) {
		put_raw(&o, ",\"devkey\":true");
	}
	put_c(&o, '}');

	if (o.pos >= len || o.pos > INT_MAX) {
		if (len > 0) {
			buf[0] = '\0'; /* never a partial document */
		}
		return -ENOSPC;
	}
	buf[o.pos] = '\0';
	return (int)o.pos;
}

const char *node_reset_cause_name(uint32_t hwinfo_flags)
{
	/* zled's order: the first match wins. */
	static const struct {
		uint32_t bit;
		const char *name;
	} names[] = {
		{RESET_WATCHDOG, "watchdog"}, {RESET_BROWNOUT, "brownout"},
		{RESET_CPU_LOCKUP, "lockup"}, {RESET_SOFTWARE, "software"},
		{RESET_POR, "power-on"},      {RESET_PIN, "pin"},
		{RESET_DEBUG, "debug"},       {RESET_LOW_POWER_WAKE, "wake"},
	};

	for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
		if ((hwinfo_flags & names[i].bit) != 0) {
			return names[i].name;
		}
	}
	return "unknown";
}
