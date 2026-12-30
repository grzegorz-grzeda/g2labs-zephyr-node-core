/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/config.h>
#include <node/web.h>

#include "web_fields.h"

struct web_app_cfg web_app;
int web_fx_render_calls;
int web_note_calls;

static const char *const boot_choices[] = {"off", "on", "last"};
static const char *const mode_choices[] = {"off", "on"};
static const char *const mode_labels[] = {"Off", "On"};

/* zled's fx_reverse select, as its own render callback. */
static void fx_render(const struct node_field *f, struct node_html *out)
{
	bool rev = *(const bool *)f->ptr;

	web_fx_render_calls++;
	node_html_printf(out,
			 "<label>Effect direction<select name=fx_reverse>"
			 "<option value=0%s>From the start</option>"
			 "<option value=1%s>From the end</option></select></label>",
			 rev ? "" : " selected", rev ? " selected" : "");
}

static const struct node_field_ui fx_ui = {.render = fx_render};
static const struct node_field_ui mode_ui = {.choice_labels = mode_labels};

/* water-meter's litres per revolution: "0.000001".."10" litres, at most 6 decimals -> µL. */
static int lpr_from_form(const struct node_field *f, const char *form, char *canon, size_t len,
			 const char **err)
{
	uint64_t ul = 0;
	int frac = -1;
	const char *p = form;

	ARG_UNUSED(f);
	if (!*p) {
		goto bad;
	}
	for (; *p; p++) {
		if (*p == '.' && frac < 0) {
			frac = 0;
			continue;
		}
		if (*p < '0' || *p > '9' || frac >= 6 || ul > 100000000ULL) {
			goto bad;
		}
		ul = ul * 10 + (uint64_t)(*p - '0');
		if (frac >= 0) {
			frac++;
		}
	}
	for (int i = frac < 0 ? 0 : frac; i < 6; i++) {
		ul *= 10;
	}
	if (ul < 1 || ul > 10000000ULL) {
		goto bad;
	}
	snprintf(canon, len, "%u", (unsigned int)ul);
	return 0;
bad:
	*err = "0.000001 to 10";
	return -EINVAL;
}

static const struct node_field_ui lpr_ui = {.from_form = lpr_from_form};

NODE_FIELDS_DEFINE(app_g50_light, "Light", "Light",
		   {.key = "max_bri",
		    .label = "Maximum output",
		    .hint = "Caps the LEDs; Home Assistant still shows 0-100 %.",
		    .ptr = &web_app.max_bri,
		    .size = sizeof(web_app.max_bri),
		    .type = NODE_FT_UINT,
		    .min = 1,
		    .max = 100},
		   {.key = "t_offset",
		    .label = "Temperature offset",
		    .hint = "Added to the reading; a sensor near the board reads warm.",
		    .ptr = &web_app.t_offset,
		    .size = sizeof(web_app.t_offset),
		    .type = NODE_FT_INT,
		    .flags = NODE_FF_TENTHS,
		    .min = -100,
		    .max = 100},
		   NODE_FIELD_ENUM("led_boot", "At power-on", web_app.led_boot, boot_choices, 0),
		   {.key = "fx_reverse",
		    .label = "Effect direction",
		    .ptr = &web_app.fx_reverse,
		    .size = sizeof(web_app.fx_reverse),
		    .type = NODE_FT_BOOL,
		    .max = 1,
		    .ui = &fx_ui},
		   {.key = "mode",
		    .label = "Mode",
		    .ptr = &web_app.mode,
		    .size = sizeof(web_app.mode),
		    .type = NODE_FT_ENUM,
		    .max = 1,
		    .choices = mode_choices,
		    .n_choices = 2,
		    .ui = &mode_ui},
		   {.key = "lpr",
		    .label = "Litres per revolution",
		    .ptr = &web_app.lpr,
		    .size = sizeof(web_app.lpr),
		    .type = NODE_FT_UINT,
		    .flags = NODE_FF_REBOOT,
		    .min = 1,
		    .max = 10000000,
		    .ui = &lpr_ui},
		   NODE_FIELD_INT("offset", "Offset", web_app.offset, -5, 5, 0),
		   NODE_FIELD_UINT("big", "Big", web_app.big, 0, 2147483647, 0),
		   NODE_FIELD_SECRET("apikey", "API key", web_app.apikey, 0));

/* zled's relay card: a second card on the Light tab, two columns. */
NODE_FIELDS_DEFINE_EX(app_g55_relay, "Light", "Relay 1", NODE_FG_GRID,
		      {.key = "relay1_auto",
		       .label = "Auto-off (s)",
		       .hint = "0 = never",
		       .ptr = &web_app.relay1_auto,
		       .size = sizeof(web_app.relay1_auto),
		       .type = NODE_FT_UINT,
		       .min = 0,
		       .max = 86400});

/* zled web.c:355-365: the sensor card says whether the SHT3x answered at boot. */
static void sensor_note(struct node_html *out)
{
	web_note_calls++;
	node_html_printf(out, "<p>SHT3x found.</p>");
}

NODE_FIELDS_DEFINE_NOTE(app_g57_sensor, "Light", "Temperature and humidity", NODE_FG_GRID,
			sensor_note,
			NODE_FIELD_UINT("th_interval", "Read every (s)", web_app.th_interval, 10,
					3600, 0));

/* A one-column card with a note. */
static void plain_note(struct node_html *out)
{
	web_note_calls++;
	node_html_printf(out, "<p>Plain note.</p>");
}

NODE_FIELDS_DEFINE_NOTE(app_g58_note, "Light", "Noted", 0, plain_note,
			NODE_FIELD_UINT("note_a", "Note A", web_app.note_a, 0, 9, 0));

/* A note that has nothing to say this time: the card is as without a note. */
static void empty_note(struct node_html *out)
{
	ARG_UNUSED(out);
	web_note_calls++;
}

NODE_FIELDS_DEFINE_NOTE(app_g59_empty, "Light", "Quiet", 0, empty_note,
			NODE_FIELD_UINT("note_b", "Note B", web_app.note_b, 0, 9, 0));

/* A Field set only over the shell/SMP: no tab, so not on the page, not validated, not saved. */
NODE_FIELDS_DEFINE(app_g70_hidden, NULL, NULL,
		   NODE_FIELD_UINT("hidden", "Hidden", web_app.hidden, 1, 1000, 0));

void web_set(const char *key, const char *text)
{
	const struct node_field *f = node_field_find(key);

	zassert_not_null(f, "no Field %s", key);
	zassert_ok(node_field_parse(f, text, true), "%s=%s refused", key, text);
}

void web_clear(const char *key)
{
	const struct node_field *f = node_field_find(key);

	if (f) {
		memset(f->ptr, 0, f->size);
	}
}

void web_reset(void)
{
	web_app = (struct web_app_cfg){
		.max_bri = 80, .t_offset = -15, .led_boot = 2, .fx_reverse = false, .mode = 1,
		.lpr = 100000, .offset = 0, .big = 7, .relay1_auto = 0, .hidden = 3,
		.th_interval = 60, .note_a = 1, .note_b = 2};
	web_set("host", "homeassistant.local");
	web_set("port", "1883");
	web_clear("user");
	web_clear("pass");
	web_set("prefix", "zled");
	web_set("discovery", "homeassistant");
	web_clear("fw_url");
	web_set("ntp", "pool.ntp.org");
	web_set("tz", "CET-1CEST,M3.5.0,M10.5.0/3");
	web_clear("admin");
	web_clear("api_token");
	web_set("apikey", "stored-key");
	web_fx_render_calls = 0;
	web_note_calls = 0;
}

/* The valid base form, in page order; the admin password field is empty (keep). */
static const char *const base[][2] = {
	{"csrf", "0123456789abcdef0123456789abcdef"},
	{"ssid", "HomeNet"},
	{"wpass", ""},
	{"roam", "1"},
	{"roam_rssi", "-70"},
	{"roam_hyst", "8"},
	{"roam_scan", "300"},
	{"roam_hold", "600"},
	{"host", "broker.lan"},
	{"port", "1883"},
	{"user", "ha"},
	{"mpass", ""},
	{"prefix", "zled"},
	{"discovery", "homeassistant"},
	{"max_bri", "80"},
	{"t_offset", "-1.5"},
	{"led_boot", "last"},
	{"fx_reverse", "1"},
	{"mode", "on"},
	{"lpr", "0.1"},
	{"offset", "0"},
	{"big", "7"},
	{"apikey", "k3y-value"},
	{"relay1_auto", "0"},
	{"th_interval", "60"},
	{"note_a", "1"},
	{"note_b", "2"},
	{"ntp", "pool.ntp.org"},
	{"tz", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"fw_url", "http://ha.lan/local/zled.bin"},
	{"admin", ""},
};

const char *const web_form_keys[] = {
	"ssid",   "wpass", "roam", "roam_rssi", "roam_hyst", "roam_scan", "roam_hold",
	"host",   "port",        "user", "mpass", "prefix",
	"discovery", "max_bri", "t_offset", "led_boot", "fx_reverse", "mode", "lpr",
	"offset", "big",   "apikey", "relay1_auto", "th_interval", "note_a", "note_b",
	"ntp",  "tz",    "fw_url",
	"admin",  NULL,
};

static char body[2048];

void web_formv(struct form *f, const char *const (*kv)[2], size_t nkv)
{
	bool used[16] = {false};
	size_t n = 0;

	zassert_true(nkv <= ARRAY_SIZE(used));
	body[0] = '\0';
	for (size_t i = 0; i < ARRAY_SIZE(base); i++) {
		const char *k = base[i][0], *v = base[i][1];

		for (size_t j = 0; j < nkv; j++) {
			if (kv[j][0] && !strcmp(k, kv[j][0])) {
				v = kv[j][1];
				used[j] = true;
				break;
			}
		}
		if (!v) {
			continue;
		}
		n += snprintf(body + n, sizeof(body) - n, "%s%s=%s", n ? "&" : "", k, v);
		zassert_true(n < sizeof(body));
	}
	/* Keys not in the base form (e.g. api_token) are added at the end. */
	for (size_t j = 0; j < nkv; j++) {
		if (kv[j][0] && !used[j] && kv[j][1]) {
			n += snprintf(body + n, sizeof(body) - n, "&%s=%s", kv[j][0], kv[j][1]);
		}
	}
	zassert_true(n < sizeof(body));
	form_parse(f, body);
}

void web_form2(struct form *f, const char *k1, const char *v1, const char *k2, const char *v2)
{
	const char *const kv[2][2] = {{k1, v1}, {k2, v2}};

	web_formv(f, kv, 2);
}

void web_form(struct form *f, const char *key, const char *val)
{
	web_form2(f, key, val, NULL, NULL);
}
