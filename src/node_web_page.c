/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Pure parts of the Configuration page (ISSUE-0004), ported from zled's web.c: the bounded
 * HTML writer, Field and page rendering, form validation, the save plan, the page and API access
 * decisions and the /alive boot ID. No kernel calls, so the unit tests build them; the HTTP
 * server side is node_web.c.
 *
 * The core tabs are byte-identical to zled's page for the same values. Secrets are never
 * written to the page: a password field shows only "set / not set".
 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/sys/base64.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include "node_internal.h"
#include "node_web.h"
#include "tz.h"

#define SSID_MAX      32 /* WIFI_SSID_MAX_LEN */
#define PSK_MAX       64 /* WIFI_PSK_MAX_LEN */
#define PSK_MIN       8
#define ADMIN_USER    "admin"
#define FAIL_MAX      5 /* wrong logins in a row before a pause */
#define FAIL_PAUSE_MS (60 * 1000)
#define TABS_MAX      16

/* ---- bounded writer (node_html.c) ---- */

static void put(struct node_html *h, const char *s, size_t n)
{
	node_html_put(h, s, n);
}

static void puts_raw(struct node_html *h, const char *s)
{
	node_html_put(h, s, strlen(s));
}

__weak void node_app_web_status(struct node_html *out)
{
	ARG_UNUSED(out);
}

/* ---- the core Access Fields (tab "Access") and the time zone presets ---- */

static char admin_pass[64];
static char api_token[33]; /* 32 hex characters, "" = API off */

/*
 * Rank 2: after the Application groups in the section, so the core and Application groups
 * before it keep their order; the page puts the Access tab last anyway.
 */
Z_NODE_FIELDS_DEFINE(2_, g90_access, "Access", "This page", 0, NULL,
		     {.key = "admin",
		      .label = "Admin password",
		      .hint = "User \"" ADMIN_USER "\", at least 8 characters. Sent unencrypted "
			      "(HTTP) on your network.",
		      .ptr = admin_pass,
		      .size = sizeof(admin_pass),
		      .type = NODE_FT_SECRET,
		      .flags = NODE_FF_REQUIRED | NODE_FF_KEEP_EMPTY,
		      .min = PSK_MIN},
		     {.key = "api_token",
		      .label = "API token",
		      .ptr = api_token,
		      .size = sizeof(api_token),
		      .type = NODE_FT_SECRET,
		      .flags = NODE_FF_NO_FORM});

static const char tz_datalist[] =
	"<datalist id=tzs>"
	"<option value=\"CET-1CEST,M3.5.0,M10.5.0/3\">Central Europe (Warsaw, Berlin)"
	"<option value=\"GMT0BST,M3.5.0/1,M10.5.0\">UK, Ireland"
	"<option value=\"WET0WEST,M3.5.0/1,M10.5.0\">Western Europe (Lisbon)"
	"<option value=\"EET-2EEST,M3.5.0/3,M10.5.0/4\">Eastern Europe (Kyiv, Helsinki)"
	"<option value=\"UTC0\">UTC</datalist>";

static void render_str(const struct node_field *f, struct node_html *out, const char *extra);

static void tz_render(const struct node_field *f, struct node_html *out)
{
	render_str(f, out, tz_datalist);
}

static int tz_from_form(const struct node_field *f, const char *form, char *canon, size_t len,
			const char **err)
{
	struct tz z;

	if (tz_parse(form, &z) != 0) {
		*err = node_config_errmsg_buf(f, -EINVAL, NULL, 0);
		return -EINVAL;
	}
	if (strlen(form) >= len) {
		*err = node_config_errmsg_buf(f, -E2BIG, NULL, 0);
		return -EINVAL;
	}
	strcpy(canon, form);
	return 0;
}

const struct node_field_ui node_web_tz_ui = {
	.render = tz_render,
	.from_form = tz_from_form,
	.datalist_id = "tzs",
};

/* ---- names ---- */

/* The form name: zled posts the MQTT password as "mpass". */
static const char *form_name(const struct node_field *f)
{
	return strcmp(f->key, "pass") == 0 ? "mpass" : f->key;
}

/* The name in a validation message (zled's: "MQTT port: 1-65535"). */
static const char *msg_name(const struct node_field *f)
{
	static const char *const names[][2] = {
		{"host", "MQTT host"},
		{"port", "MQTT port"},
		{"user", "MQTT user"},
		{"pass", "MQTT password"},
		{"discovery", "Discovery prefix"},
	};

	for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
		if (strcmp(f->key, names[i][0]) == 0) {
			return names[i][1];
		}
	}
	return f->label;
}

static bool is_secret_set(const struct node_field *f)
{
	return ((const char *)f->ptr)[0] != '\0';
}

/* ---- tenths ("-1.5" <-> -15, zled tenths.c) ---- */

static int tenths_parse(const char *s, int32_t min, int32_t max, int32_t *out)
{
	const char *p = s;
	bool neg = false;
	int32_t v = 0;
	int digits = 0, frac = -1;

	if (!s || !*s) {
		return -EINVAL;
	}
	if (*p == '-' || *p == '+') {
		neg = *p++ == '-';
	}
	for (; *p; p++) {
		if (*p == '.' && frac < 0) {
			frac = 0;
		} else if (*p >= '0' && *p <= '9' && frac < 1 && digits < 6) {
			v = v * 10 + (*p - '0');
			digits++;
			frac = frac < 0 ? -1 : frac + 1;
		} else {
			return -EINVAL;
		}
	}
	if (!digits) {
		return -EINVAL;
	}
	v = frac == 1 ? v : v * 10; /* no or empty fraction: whole units */
	v = neg ? -v : v;
	if (v < min || v > max) {
		return -ERANGE;
	}
	*out = v;
	return 0;
}

/* Current value as a number (UINT/INT; ENUM: the choice index), 0 if it cannot be read. */
static long long field_num(const struct node_field *f)
{
	char v[24];

	if (node_field_format(f, v, sizeof(v)) < 0) {
		return 0;
	}
	if (f->type == NODE_FT_ENUM) {
		for (uint8_t i = 0; i < f->n_choices; i++) {
			if (strcmp(v, f->choices[i]) == 0) {
				return i;
			}
		}
		return 0;
	}
	return strtoll(v, NULL, 10);
}

/* ---- Field rendering (zled's out_text, out_num, out_pass, out_tenths, out_policy) ---- */

static void hint(const struct node_field *f, struct node_html *out)
{
	if (f->hint) {
		node_html_printf(out, "<small>%s</small>", f->hint);
	}
}

/* Text input; `extra` (raw HTML, e.g. a datalist) goes after the input, before the hint. */
static void render_str(const struct node_field *f, struct node_html *out, const char *extra)
{
	char v[NODE_FIELD_STR_MAX];

	if (node_field_format(f, v, sizeof(v)) < 0) {
		v[0] = '\0';
	}
	node_html_printf(out, "<label>%s<input name=%s", f->label, form_name(f));
	if (f->ui && f->ui->datalist_id) {
		node_html_printf(out, " list=%s%s", f->ui->datalist_id,
				 (f->flags & NODE_FF_REQUIRED) ? " required" : "");
	}
	node_html_printf(out, " maxlength=%u value=\"", (unsigned int)(f->size - 1));
	node_html_esc(out, v);
	puts_raw(out, "\">");
	if (extra) {
		puts_raw(out, extra);
	}
	hint(f, out);
	puts_raw(out, "</label>");
}

static void render_secret(const struct node_field *f, struct node_html *out)
{
	bool set = is_secret_set(f);

	node_html_printf(out,
			 "<label>%s<input type=password name=%s maxlength=%u "
			 "autocomplete=new-password placeholder=\"%s\"%s>",
			 f->label, form_name(f), (unsigned int)(f->size - 1),
			 set ? "•••••• unchanged" : "not set",
			 ((f->flags & NODE_FF_REQUIRED) && !set) ? " required" : "");
	hint(f, out);
	puts_raw(out, "</label>");
}

static void render_number(const struct node_field *f, struct node_html *out)
{
	long long v = field_num(f);

	if (f->type == NODE_FT_INT && (f->flags & NODE_FF_TENTHS)) {
		char val[16], lo[16], hi[16];

		node_tenths_fmt(val, sizeof(val), (int32_t)v);
		node_tenths_fmt(lo, sizeof(lo), f->min);
		node_tenths_fmt(hi, sizeof(hi), f->max);
		node_html_printf(out,
				 "<label>%s<input type=number name=%s value=%s min=%s max=%s "
				 "step=0.1 required>",
				 f->label, form_name(f), val, lo, hi);
	} else if (f->type == NODE_FT_UINT) {
		node_html_printf(out,
				 "<label>%s<input type=number name=%s min=%u max=%u value=%lld>",
				 f->label, form_name(f), (unsigned int)f->min, (unsigned int)f->max,
				 v);
	} else {
		node_html_printf(out,
				 "<label>%s<input type=number name=%s min=%d max=%d value=%lld>",
				 f->label, form_name(f), (int)f->min, (int)f->max, v);
	}
	hint(f, out);
	puts_raw(out, "</label>");
}

static void render_enum(const struct node_field *f, struct node_html *out)
{
	long long cur = field_num(f);
	const char *const *labels = f->ui ? f->ui->choice_labels : NULL;

	node_html_printf(out, "<label>%s<select name=%s>", f->label, form_name(f));
	for (uint8_t i = 0; i < f->n_choices; i++) {
		const char *sel = i == cur ? " selected" : "";

		if (labels) {
			node_html_printf(out, "<option value=%s%s>%s</option>", f->choices[i], sel,
					 labels[i]);
		} else {
			node_html_printf(out, "<option%s>%s</option>", sel, f->choices[i]);
		}
	}
	puts_raw(out, "</select>");
	hint(f, out);
	puts_raw(out, "</label>");
}

static void render_bool(const struct node_field *f, struct node_html *out)
{
	bool on = *(const bool *)f->ptr;

	node_html_printf(out,
			 "<label>%s<select name=%s><option value=0%s>Off</option>"
			 "<option value=1%s>On</option></select>",
			 f->label, form_name(f), on ? "" : " selected", on ? " selected" : "");
	hint(f, out);
	puts_raw(out, "</label>");
}

void node_web_render_field(const struct node_field *f, struct node_html *out)
{
	if (f->ui && f->ui->render) {
		f->ui->render(f, out);
		return;
	}
	switch (f->type) {
	case NODE_FT_STR:
		render_str(f, out, NULL);
		break;
	case NODE_FT_SECRET:
		render_secret(f, out);
		break;
	case NODE_FT_UINT:
	case NODE_FT_INT:
		render_number(f, out);
		break;
	case NODE_FT_ENUM:
		render_enum(f, out);
		break;
	case NODE_FT_BOOL:
		render_bool(f, out);
		break;
	default:
		break;
	}
}

/* ---- tabs: Status, Wi-Fi, MQTT, <Application tabs>, Time, Firmware, Access ---- */

struct tabs {
	const char *name[TABS_MAX];
	size_t n;
};

static bool core_tab(const char *t)
{
	return !strcmp(t, "MQTT") || !strcmp(t, "Time") || !strcmp(t, "Firmware") ||
	       !strcmp(t, "Access");
}

static void tab_add(struct tabs *t, const char *name)
{
	for (size_t i = 0; i < t->n; i++) {
		if (!strcmp(t->name[i], name)) {
			return;
		}
	}
	if (t->n < TABS_MAX) {
		t->name[t->n++] = name;
	}
}

static void page_tabs(struct tabs *t)
{
	t->n = 0;
	tab_add(t, "Status");
	tab_add(t, "Wi-Fi");
	tab_add(t, "MQTT");
	STRUCT_SECTION_FOREACH(node_field_group, g) {
		if (g->tab && !core_tab(g->tab)) {
			tab_add(t, g->tab);
		}
	}
	tab_add(t, "Time");
	tab_add(t, "Firmware");
	tab_add(t, "Access");
}

/* The group is on the page: it has a tab, and that tab made it into the tab list. */
static bool group_on_page(const struct tabs *t, const struct node_field_group *g)
{
	if (!g->tab) {
		return false;
	}
	for (size_t i = 0; i < t->n; i++) {
		if (!strcmp(t->name[i], g->tab)) {
			return true;
		}
	}
	return false;
}

/* Form Fields in page order (tab by tab, groups in section order); count, or -ENOSPC. */
static int page_fields(const struct node_field **out, size_t max)
{
	struct tabs t;
	size_t n = 0;

	page_tabs(&t);
	for (size_t i = 0; i < t.n; i++) {
		STRUCT_SECTION_FOREACH(node_field_group, g) {
			if (!g->tab || strcmp(g->tab, t.name[i])) {
				continue;
			}
			for (size_t k = 0; k < g->count; k++) {
				if (g->fields[k].flags & NODE_FF_NO_FORM) {
					continue;
				}
				if (n == max) {
					return -ENOSPC;
				}
				out[n++] = &g->fields[k];
			}
		}
	}
	return (int)n;
}

/* ---- the page (zled's render_form) ---- */

/* Light/dark theme, tabs from radio buttons (no script needed to switch). */
static const char style[] =
	"<style>"
	":root{--bg:#f3f4f7;--card:#fff;--fg:#1d2330;--mut:#6b7280;--line:#dfe2e8;"
	"--acc:#e0731d;--acc2:#fff3e8;--bad:#c62828;--badbg:#fdecea}"
	"@media(prefers-color-scheme:dark){:root{--bg:#111318;--card:#1b1e25;--fg:#e8eaef;"
	"--mut:#9aa1ad;--line:#2c313b;--acc:#ff9a42;--acc2:#2a2118;--badbg:#3a1d1d;--bad:#ff8a80}}"
	"*{box-sizing:border-box}"
	"body{margin:0;background:var(--bg);color:var(--fg);"
	"font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}"
	"header{background:linear-gradient(135deg,#e0731d,#c2410c);color:#fff;padding:1.2em 1em}"
	"header h1{margin:0;font-size:1.35em}header p{margin:.2em 0 0;opacity:.85;font-size:.9em}"
	".w{max-width:46em;margin:auto;padding:0 1em}"
	"nav{display:flex;flex-wrap:wrap;gap:.4em;padding:.9em 0 .3em}"
	"nav label{padding:.35em .75em;border-radius:999px;background:var(--card);"
	"border:1px solid var(--line);color:var(--mut);cursor:pointer;font-size:.88em}"
	"input[type=radio]{display:none}section{display:none}"
	".c{background:var(--card);border:1px solid var(--line);border-radius:14px;"
	"padding:1.1em 1.2em;margin:.7em 0;box-shadow:0 1px 3px #0000000d}"
	".c h2{margin:0 0 .6em;font-size:1.05em}.c p{margin:.4em 0;font-size:.95em}"
	"form>label,.c label{display:block;margin:.8em 0;font-weight:500;font-size:.95em}"
	"input:not([type=radio]),select{display:block;width:100%;margin-top:.3em;padding:.6em .7em;"
	"border:1px solid var(--line);border-radius:9px;background:var(--bg);color:var(--fg);"
	"font:inherit}"
	"input:focus,select:focus{outline:2px solid var(--acc);border-color:transparent}"
	"small{display:block;color:var(--mut);font-weight:400;font-size:.84em;margin-top:.25em}"
	".g{display:grid;grid-template-columns:1fr 1fr;gap:0 .8em}"
	"table{width:100%;border-collapse:collapse}td{padding:.45em 0;border-bottom:1px solid "
	"var(--line)}td:last-child{text-align:right;color:var(--mut)}tr:last-child td{border:0}"
	".bar{display:inline-block;width:4em;height:.5em;border-radius:9px;background:var(--line);"
	"margin-left:.5em;vertical-align:middle;overflow:hidden}.bar i{display:block;height:100%;"
	"background:var(--acc)}"
	".m{background:var(--badbg);color:var(--bad);border-radius:10px;padding:.7em 1em;"
	"margin-top:.9em}.ok{background:var(--acc2);color:var(--fg)}"
	".s{position:sticky;bottom:0;background:linear-gradient(transparent,var(--bg) 35%);"
	"padding:1.2em 0 1em}"
	"button{width:100%;padding:.85em;border:0;border-radius:11px;background:var(--acc);"
	"color:#fff;font:600 1em system-ui,sans-serif;cursor:pointer}"
	".bt{display:flex;flex-wrap:wrap;gap:.6em;margin:.9em 0 .4em}"
	".bt button{width:auto;padding:.55em 1.2em;border-radius:9px;font-size:.92em}"
	".bt .b2{background:transparent;color:var(--acc);box-shadow:inset 0 0 0 1px var(--acc)}"
	"</style>";

/* <head> with the title "<title>[ <id>]". */
static void head(struct node_html *out, const char *title, const char *id)
{
	node_html_printf(out,
			 "<!DOCTYPE html><html><head><meta charset=utf-8>"
			 "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
			 "<title>%s%s%s</title>",
			 title, id ? " " : "", id ? id : "");
	puts_raw(out, style);
	puts_raw(out, "</head><body>");
}

static void tab_css(struct node_html *out, const struct tabs *t)
{
	puts_raw(out, "<style>");
	for (size_t i = 0; i < t->n; i++) {
		node_html_printf(out, "%s#t%u:checked~.w #p%u", i ? "," : "", (unsigned int)i,
				 (unsigned int)i);
	}
	puts_raw(out, "{display:block}");
	for (size_t i = 0; i < t->n; i++) {
		node_html_printf(out, "%s#t%u:checked~.w nav [for=t%u]", i ? "," : "",
				 (unsigned int)i, (unsigned int)i);
	}
	puts_raw(out, "{background:var(--acc);border-color:var(--acc);color:#fff}</style>");
}

static void render_group(struct node_html *out, const struct node_field_group *g)
{
	size_t shown = 0;
	bool grid = g->flags & NODE_FG_GRID;

	for (size_t k = 0; k < g->count; k++) {
		shown += !(g->fields[k].flags & NODE_FF_NO_FORM);
	}
	if (!shown) {
		return;
	}
	puts_raw(out, "<div class=c>");
	if (g->title) {
		node_html_printf(out, "<h2>%s</h2>", g->title);
	}
	if (g->note != NULL) {
		g->note(out);
	}
	if (grid) {
		puts_raw(out, "<div class=g>");
	}
	for (size_t k = 0; k < g->count; k++) {
		if (!(g->fields[k].flags & NODE_FF_NO_FORM)) {
			node_web_render_field(&g->fields[k], out);
		}
	}
	puts_raw(out, grid ? "</div></div>" : "</div>");
}

static void render_groups(struct node_html *out, const char *tab)
{
	STRUCT_SECTION_FOREACH(node_field_group, g) {
		if (g->tab && !strcmp(g->tab, tab)) {
			render_group(out, g);
		}
	}
}

static void render_aps(struct node_html *out, const struct node_web_wifi *w);

static void render_status(struct node_html *out, const struct node_web_page_ctx *ctx)
{
	const char *d = ctx->diag_json && ctx->diag_json[0] ? ctx->diag_json : "{}";

	puts_raw(out, "<div class=c><h2>Device</h2><table id=st></table>");
	node_app_web_status(out);
	puts_raw(out, "</div><script>function e(s){return String(s).replace(/[&<>\"']/g,"
		      "function(c){return '&#'+c.charCodeAt(0)+';'})}var d=");
	/* The SSID is someone else's text: no "</script>" out of it. */
	for (; *d; d++) {
		put(out, (*d == '<' || *d == '>') ? " " : d, 1);
	}
	node_html_printf(
		out,
		",u=d.uptime,r=Math.max(0,Math.min(100,2*(d.rssi+100))),"
		"R=[['Device ID','%s'],['Firmware','%s'],['Network',e(d.ssid||'—')],"
		"['Signal',d.ssid?d.rssi+' dBm<span class=bar><i style=width:'+r+'%%></i></span>'"
		":'—'],"
		"['Channel',d.channel||'—'],['Address',e(d.ip||'—')],"
		"['Uptime',(u>=86400?Math.floor(u/86400)+' d ':'')"
		"+(u>=3600?Math.floor(u%%86400/3600)"
		"+' h ':'')+Math.floor(u%%3600/60)+' min'+(u<3600?' '+u%%60+' s':'')],"
		"['Last reset',e(d.reset)],['Time',d.time?e(d.time):'not synced yet']];"
		"if(d.temperature!=null)R.push(['Temperature',d.temperature+' °C'],"
		"['Humidity',d.humidity+' %%']);"
		"document.getElementById('st').innerHTML=R.map(function(x){return '<tr><td>'+x[0]+"
		"'</td><td>'+x[1]+'</td></tr>'}).join('')</script>",
		ctx->device_id, ctx->fw_version);
	render_aps(out, ctx->wifi);
}

/* Form names of network row i: "ssid", "wpass", "wold" for row 0 (as zled), then "ssid1"... */
static const char *row_name(char *buf, size_t len, const char *base, size_t i)
{
	if (i == 0) {
		return base;
	}
	snprintf(buf, len, "%s%u", base, (unsigned int)i);
	return buf;
}

static void render_net_state(struct node_html *out, const struct node_web_net *n)
{
	switch (n->state) {
	case NODE_WEB_NET_CONNECTED:
		node_html_printf(out, "<small>Connected, %d dBm</small>", n->rssi);
		break;
	case NODE_WEB_NET_VISIBLE:
		node_html_printf(out, "<small>Visible, %d dBm</small>", n->rssi);
		break;
	default:
		puts_raw(out, "<small>Not visible in the last scan</small>");
		break;
	}
}

static void render_net_row(struct node_html *out, size_t i, const struct node_web_net *n,
			   bool state)
{
	const char *ssid = n ? n->ssid : "";
	char nm[12];

	node_html_printf(out, "<label>%s<input name=%s maxlength=%d list=wl value=\"",
			 i == 0 ? "Network name (SSID)" : "Another network (SSID)",
			 row_name(nm, sizeof(nm), "ssid", i), SSID_MAX);
	node_html_esc(out, ssid);
	node_html_printf(out, "\"></label><input type=hidden name=%s value=\"",
			 row_name(nm, sizeof(nm), "wold", i));
	node_html_esc(out, ssid);
	node_html_printf(out,
			 "\"><label>Password<input type=password name=%s maxlength=%d "
			 "autocomplete=new-password placeholder=\"%s\">",
			 row_name(nm, sizeof(nm), "wpass", i), PSK_MAX,
			 !ssid[0]      ? "not set"
			 : n->secured ? "•••••• unchanged"
				      : "open network");
	if (ssid[0] && state) {
		render_net_state(out, n);
	}
	puts_raw(out, "</label>");
}

static void render_wifi(struct node_html *out, const struct node_web_page_ctx *ctx)
{
	const struct node_web_wifi *w = ctx->wifi;
	struct node_web_net one = {.ssid = ctx->ssid ? ctx->ssid : "", .secured = true};
	const struct node_web_net *nets = w ? w->nets : &one;
	size_t n = w ? MIN(w->n_nets, NODE_WEB_NETS_MAX) : (one.ssid[0] ? 1 : 0);

	puts_raw(out, "<div class=c><h2>Wi-Fi networks</h2>");
	for (size_t i = 0; i < NODE_WEB_NETS_MAX; i++) {
		render_net_row(out, i, i < n ? &nets[i] : NULL, w != NULL);
	}
	puts_raw(out, "<small>WPA2, at least 8 characters. Empty: keep the stored one, or an open "
		      "network. Clear a name to delete that network. With two or more the device "
		      "uses the strongest and switches when another is clearly better.</small>"
		      "<datalist id=wl>");
	for (size_t i = 0; w && i < w->n_seen; i++) {
		puts_raw(out, "<option value=\"");
		node_html_esc(out, w->seen[i].ssid);
		puts_raw(out, "\">");
	}
	puts_raw(out, "</datalist></div>");
	if (w) {
		puts_raw(out, "<div class=c><h2>Visible networks</h2>");
		if (w->scanning) {
			puts_raw(out, "<p>Scanning…</p>");
		} else if (w->n_seen == 0) {
			puts_raw(out, "<p>None found yet.</p>");
		} else {
			puts_raw(out, "<table>");
			for (size_t i = 0; i < w->n_seen; i++) {
				puts_raw(out, "<tr><td>");
				node_html_esc(out, w->seen[i].ssid);
				node_html_printf(out, "</td><td>%d dBm</td><td>%s</td></tr>",
						 w->seen[i].rssi,
						 w->seen[i].secured ? "secured" : "open");
			}
			puts_raw(out, "</table>");
		}
		puts_raw(out, "<small>Type a name above or pick it from the list the name field "
			      "offers. In setup mode a scan may cut this connection for a few "
			      "seconds.</small><div class=bt>"
			      "<button form=tk class=b2 name=act value=wifi_scan>Scan</button>"
			      "</div></div>");
	}
	render_groups(out, "Wi-Fi");
}

/* Status tab: the access points of the Stored networks, with their signal history. */
static void render_aps(struct node_html *out, const struct node_web_wifi *w)
{
	if (w == NULL || w->n_aps == 0) {
		return;
	}
	node_html_printf(out,
			 "<div class=c><h2>Access points</h2><p>%s</p><table><tr><th>Network</th>"
			 "<th>BSSID</th><th>Signal</th><th>Average</th><th>Seen</th>"
			 "<th>Failed</th><th>Switches</th></tr>",
			 w->roaming ? "Roaming: the device picks the strongest."
				    : "One network: no roaming.");
	for (size_t i = 0; i < w->n_aps; i++) {
		const struct node_web_ap *a = &w->aps[i];

		puts_raw(out, a->current ? "<tr><td>● " : "<tr><td>");
		node_html_esc(out, a->ssid);
		node_html_printf(out,
				 "</td><td>%02x:%02x:%02x:%02x:%02x:%02x</td><td>%d dBm</td>"
				 "<td>%d dBm</td><td>%u s ago</td><td>%u</td><td>%u</td></tr>",
				 a->bssid[0], a->bssid[1], a->bssid[2], a->bssid[3], a->bssid[4],
				 a->bssid[5], a->rssi, a->smooth, (unsigned int)a->age_s,
				 (unsigned int)a->fails, (unsigned int)a->switches);
	}
	puts_raw(out, "</table></div>");
}

static void render_access(struct node_html *out)
{
	bool on = node_config_is_set("api_token");

	render_groups(out, "Access");
	node_html_printf(out,
			 "<div class=c><h2>HTTP API</h2><p>%s</p><div class=bt>"
			 "<button form=tk name=act value=token_new>New token</button>",
			 on ? "On. The token was shown once, when made; a new one replaces it."
			    : "Off: make a token to turn it on.");
	if (on) {
		puts_raw(out,
			 "<button form=tk class=b2 name=act value=token_off>Turn off</button>");
	}
	puts_raw(out, "</div><small>The device's <code>/api/</code> routes, with "
		      "<code>Authorization: Bearer &lt;token&gt;</code>. The token is sent "
		      "unencrypted (HTTP) on your network.</small></div>");
}

/* HTTP FOTA: the last run and, when none is busy, "Update now" (act=fota, the tk form). */
static void render_fota(struct node_html *out, const struct node_fota_status *st)
{
	puts_raw(out, "<div class=c><p id=fs>");
	switch (st->state) {
	case NODE_FOTA_DOWNLOADING:
		node_html_printf(out, "Downloading: %u %%", (unsigned int)st->pct);
		break;
	case NODE_FOTA_FAILED:
		puts_raw(out, "Last update failed: ");
		node_html_esc(out, st->err);
		break;
	case NODE_FOTA_DONE:
		puts_raw(out, "Image downloaded, restarting.");
		break;
	case NODE_FOTA_SMP_UPLOAD:
		puts_raw(out, "Upload over SMP running.");
		break;
	default:
		puts_raw(out, "No update running.");
		break;
	}
	puts_raw(out, "</p>");
	if (st->state == NODE_FOTA_IDLE || st->state == NODE_FOTA_FAILED) {
		puts_raw(out, "<div class=bt>"
			      "<button form=tk name=act value=fota>Update now</button></div>");
	}
	puts_raw(out, "</div>");
}

void node_web_render_page(struct node_html *out, const struct node_web_page_ctx *ctx)
{
	struct tabs t;
	/* A new device opens on Wi-Fi. */
	size_t first = ctx->setup ? 1 : 0;

	page_tabs(&t);
	head(out, CONFIG_NODE_PRODUCT_NAME, ctx->device_id);
	tab_css(out, &t);
	node_html_printf(out,
			 "<form method=post action=/save><input type=hidden name=csrf value=%s>",
			 ctx->csrf);
	for (size_t i = 0; i < t.n; i++) {
		node_html_printf(out, "<input type=radio name=_t id=t%u%s>", (unsigned int)i,
				 i == first ? " checked" : "");
	}
	node_html_printf(out,
			 "<header><div class=w><h1>%s · %s</h1><p>Firmware %s%s</p></div></header>"
			 "<div class=w>",
			 CONFIG_NODE_PRODUCT_NAME, ctx->device_id, ctx->fw_version,
			 ctx->setup ? " · setup mode" : "");
	if (ctx->msg) {
		puts_raw(out, "<div class=m>");
		node_html_esc(out, ctx->msg);
		puts_raw(out, "</div>");
	}
	puts_raw(out, "<nav>");
	for (size_t i = 0; i < t.n; i++) {
		node_html_printf(out, "<label for=t%u>%s</label>", (unsigned int)i, t.name[i]);
	}
	puts_raw(out, "</nav>");

	for (size_t i = 0; i < t.n; i++) {
		node_html_printf(out, "%s<section id=p%u data-t=%u>", i ? "</section>" : "",
				 (unsigned int)i, (unsigned int)i);
		if (i == 0) {
			render_status(out, ctx);
		} else if (i == 1) {
			render_wifi(out, ctx);
		} else if (!strcmp(t.name[i], "Access")) {
			render_access(out);
		} else {
			render_groups(out, t.name[i]);
			if (ctx->fota != NULL && !strcmp(t.name[i], "Firmware")) {
				render_fota(out, ctx->fota);
			}
		}
	}
	puts_raw(out, "</section>");

	/*
	 * Token buttons post their own form, so Enter in a field still saves. The open tab is in
	 * the address (#wifi), so a reload or a save comes back to it. A required field on a
	 * hidden tab: show its tab instead of a silent failure.
	 */
	node_html_printf(out,
			 "<div class=s><button>Save and restart</button></div></div></form>"
			 "<form id=tk method=post action=/save><input type=hidden name=csrf "
			 "value=%s></form><script>var T=[",
			 ctx->csrf);
	for (size_t i = 0; i < t.n; i++) {
		puts_raw(out, i ? ",'" : "'");
		for (const char *c = t.name[i]; *c; c++) {
			char l = (char)(*c | 0x20);

			if (l >= 'a' && l <= 'z') {
				put(out, &l, 1);
			}
		}
		puts_raw(out, "'");
	}
	puts_raw(out, "],R=document.querySelectorAll('input[name=_t]'),F=document.forms;"
		      "function go(i){R[i].checked=true;history.replaceState(null,'','#'+T[i]);"
		      "F[0].action=F[1].action='/save#'+T[i]}"
		      "R.forEach(function(r,i){r.addEventListener('change',function(){go(i)})});"
		      "var h=T.indexOf(location.hash.slice(1));if(h>=0)go(h);"
		      "document.querySelectorAll('section input').forEach(function(i){"
		      "i.addEventListener('invalid',function(){"
		      "go(+i.closest('section').dataset.t)})})</script></body></html>");
}

void node_web_render_saved(struct node_html *out, bool setup, const char *boot_id,
			   const char *host, const char *ap_ssid)
{
	head(out, CONFIG_NODE_PRODUCT_NAME " · saved", NULL);
	puts_raw(out, "<header><div class=w><h1>Saved</h1><p>Restarting…</p></div></header>"
		      "<div class=w><div class=c>");
	if (setup) {
		node_html_printf(out,
				 "<p>The device restarts and joins your network. Then open "
				 "<b>http://%s.local/</b> (or its address from your router), user "
				 "\"" ADMIN_USER "\".</p></div></div></body></html>",
				 host);
		return;
	}
	node_html_printf(
		out,
		"<p id=st>The device restarts; this page returns to the settings when it is "
		"back.</p><p id=nt class=m hidden></p></div></div>"
		"<script>var b='%s',t0=Date.now(),n=document.getElementById('nt');"
		"function say(m,bad){n.textContent=m;n.className=bad?'m':'m ok';n.hidden=false}"
		"function next(){var s=(Date.now()-t0)/1000;"
		"if(s>90)say('No answer for over a minute and a half. Check the device: power, "
		"Wi-Fi signal and the settings just saved. With a wrong Wi-Fi network it opens its "
		"setup access point %s.',1);"
		"else if(s>30)say('Taking longer than usual: the device is joining Wi-Fi.',0);"
		"setTimeout(poll,2000)}"
		"function poll(){fetch('/alive',"
		"{cache:'no-store',signal:AbortSignal.timeout(3000)})"
		".then(function(r){return r.text()}).then(function(x){"
		"if(x.trim()&&x.trim()!=b)location.href='/'+location.hash;else next()})"
		".catch(next)}"
		"setTimeout(poll,3000)</script></body></html>",
		boot_id, ap_ssid);
}

void node_web_render_token(struct node_html *out, const char *token, const char *host,
			   const char *api_path)
{
	head(out, CONFIG_NODE_PRODUCT_NAME " · API token", NULL);
	puts_raw(out, "<header><div class=w><h1>API token</h1><p>Shown only now</p></div>"
		      "</header><div class=w><div class=c>");
	if (!token || !token[0]) {
		puts_raw(out, "<p>The HTTP API is off.</p>");
	} else {
		node_html_printf(out,
				 "<p>Copy it now; a new one replaces it.</p><p><code>%s</code></p>"
				 "<p><code>curl -H 'Authorization: Bearer %s' http://%s.local%s"
				 "</code></p>",
				 token, token, host, api_path);
	}
	puts_raw(out, "<p><a href=/#access>Back</a></p></div></div></body></html>");
}

/* ---- validation and the save plan ---- */

/* volatile stores: the buffer may hold a secret. */
static void zeroize(void *p, size_t n)
{
	volatile uint8_t *v = p;

	while (n-- > 0) {
		*v++ = 0;
	}
}

/* An optionally negative decimal in min..max, nothing else around it. */
static bool int_ok(const char *s, int32_t min, int32_t max)
{
	const char *p = s;
	bool neg = *p == '-';
	int64_t v = 0;

	p += neg;
	if (!*p) {
		return false;
	}
	for (; *p; p++) {
		if (*p < '0' || *p > '9') {
			return false;
		}
		if (v < 10000000000LL) {
			v = v * 10 + (*p - '0');
		}
	}
	v = neg ? -v : v;
	return v >= min && v <= max;
}

/*
 * Checks the form value v of Field f and makes its canonical stored text into canon (a kept
 * secret: ""). 0, or -EINVAL with the user message in err. Stores nothing.
 */
static int field_canon(const struct node_field *f, const char *v, char *canon, size_t clen,
		       char *err, size_t elen)
{
	/* Trial parse target; the HTTP server and the tests call this from one thread. */
	static union {
		char s[NODE_FIELD_STR_MAX];
		uint32_t align;
	} scratch;
	bool text = f->type == NODE_FT_STR || f->type == NODE_FT_SECRET;
	bool number = f->type == NODE_FT_UINT || f->type == NODE_FT_INT;
	const char *e = NULL;
	struct node_field tmp;
	int rc;

	canon[0] = '\0';
	if (!v) {
		e = "missing field";
		goto bad;
	}
	if (text) {
		size_t n = strlen(v);

		if (!*v && (f->flags & NODE_FF_REQUIRED)) {
			if (f->type == NODE_FT_STR) {
				e = "missing field";
			} else if (!is_secret_set(f)) {
				e = "required";
			}
		} else if (n > (size_t)(f->size - 1)) {
			e = node_config_errmsg_buf(f, -E2BIG, NULL, 0);
		} else if (*v && n < (size_t)MAX(f->min, 0)) {
			snprintf(err, elen, "at least %d characters", (int)f->min);
			return -EINVAL;
		}
		if (e) {
			goto bad;
		}
		if (f->type == NODE_FT_SECRET && !*v && (f->flags & NODE_FF_KEEP_EMPTY)) {
			return 0; /* the stored one is kept */
		}
	}
	if (f->ui && f->ui->from_form) {
		if (f->ui->from_form(f, v, canon, clen, &e) != 0) {
			e = e ? e : "invalid";
			goto bad;
		}
	} else if (number && (f->flags & NODE_FF_TENTHS)) {
		int32_t t;

		if (tenths_parse(v, f->min, f->max, &t) != 0) {
			node_field_range(f, err, elen);
			return -EINVAL;
		}
		snprintf(canon, clen, "%d", (int)t);
	} else if (number) {
		if (f->type == NODE_FT_UINT ? !form_num_ok(v, f->min, f->max)
					    : !int_ok(v, f->min, f->max)) {
			node_field_range(f, err, elen);
			return -EINVAL;
		}
		snprintf(canon, clen, "%s", v);
	} else {
		if (strlen(v) >= clen) {
			e = node_config_errmsg_buf(f, -E2BIG, NULL, 0);
			goto bad;
		}
		strcpy(canon, v);
	}

	/* The Field's own rules (range, check()) on a copy: storage stays untouched. */
	if (f->size > sizeof(scratch)) {
		e = "invalid";
		goto bad;
	}
	tmp = *f;
	tmp.ptr = &scratch;
	memcpy(&scratch, f->ptr, f->size);
	rc = node_field_parse(&tmp, canon, true);
	if (rc == 0 && !text) {
		rc = node_field_format(&tmp, canon, clen) < 0 ? -EINVAL : 0;
	}
	zeroize(&scratch, sizeof(scratch));
	if (rc != 0) {
		if (number && !(f->ui && f->ui->from_form)) {
			zeroize(canon, clen);
			node_field_range(f, err, elen);
			return -EINVAL;
		}
		e = "invalid";
		goto bad;
	}
	return 0;
bad:
	zeroize(canon, clen);
	snprintf(err, elen, "%s", e);
	return -EINVAL;
}

static int fail(char *msg, size_t len, const char *what, const char *e)
{
	if (len) {
		snprintf(msg, len, "%s: %s", what, e);
	}
	return -EINVAL;
}

/* Row i's name in messages: "Wi-Fi network" / "Wi-Fi password", then "Wi-Fi network 2"... */
static const char *row_msg(char *buf, size_t len, const char *what, size_t i)
{
	if (i == 0) {
		return what;
	}
	snprintf(buf, len, "%s %u", what, (unsigned int)i + 1);
	return buf;
}

/* The network rows: lengths, at least one network, no name twice. */
static int validate_wifi(const struct form *f, char *msg, size_t len)
{
	char nm[12], who[24];
	size_t named = 0;

	for (size_t i = 0; i < NODE_WEB_NETS_MAX; i++) {
		const char *ssid = form_get(f, row_name(nm, sizeof(nm), "ssid", i));
		const char *wpass = form_get(f, row_name(nm, sizeof(nm), "wpass", i));

		/* Row 0 is the zled form: both fields must be there. */
		if (i == 0 && !ssid) {
			return fail(msg, len, "Wi-Fi network", "missing field");
		}
		if (i == 0 && !wpass) {
			return fail(msg, len, "Wi-Fi password", "missing field");
		}
		ssid = ssid ? ssid : "";
		wpass = wpass ? wpass : "";
		if (strlen(ssid) > SSID_MAX) {
			return fail(msg, len, row_msg(who, sizeof(who), "Wi-Fi network", i),
				    "value too long");
		}
		if (strlen(wpass) > PSK_MAX) {
			return fail(msg, len, row_msg(who, sizeof(who), "Wi-Fi password", i),
				    "value too long");
		}
		if (*wpass && strlen(wpass) < PSK_MIN) {
			return fail(msg, len, row_msg(who, sizeof(who), "Wi-Fi password", i),
				    "at least 8 characters");
		}
		if (!*ssid) {
			continue;
		}
		named++;
		for (size_t k = 0; k < i; k++) {
			const char *o = form_get(f, row_name(nm, sizeof(nm), "ssid", k));

			if (o && !strcmp(o, ssid)) {
				return fail(msg, len, row_msg(who, sizeof(who), "Wi-Fi network", i),
					    "listed twice");
			}
		}
	}
	if (named == 0) {
		return fail(msg, len, "Wi-Fi network", "missing field");
	}
	return 0;
}

static bool in_list(const char *const *l, size_t n, const char *s)
{
	for (size_t i = 0; i < n; i++) {
		if (!strcmp(l[i], s)) {
			return true;
		}
	}
	return false;
}

static int op_add(struct node_web_wifi_op *ops, size_t max, size_t *n, bool del, const char *ssid,
		  const char *pass)
{
	if (*n == max) {
		return -ENOSPC;
	}
	ops[*n].del = del;
	snprintf(ops[*n].ssid, sizeof(ops[*n].ssid), "%s", ssid);
	ops[*n].pass = pass;
	(*n)++;
	return 0;
}

int node_web_wifi_plan(const struct form *f, const char *const *stored, size_t n_stored,
		       struct node_web_wifi_op *ops, size_t max)
{
	const char *ssid0 = form_get(f, "ssid"), *pass0 = form_get(f, "wpass");
	char nm[12];
	size_t n = 0;
	int rc = 0;

	ssid0 = ssid0 ? ssid0 : "";
	pass0 = pass0 ? pass0 : "";
	if (form_get(f, "wold") == NULL) {
		/*
		 * An older page or script: one network replaces every stored one. A stored one
		 * named without a password keeps its password.
		 */
		bool keep = !*pass0 && in_list(stored, n_stored, ssid0);

		for (size_t i = 0; i < n_stored && !rc; i++) {
			if (!keep || strcmp(stored[i], ssid0)) {
				rc = op_add(ops, max, &n, true, stored[i], NULL);
			}
		}
		if (!rc && *ssid0 && !keep) {
			rc = op_add(ops, max, &n, false, ssid0, pass0);
		}
		return rc ? rc : (int)n;
	}
	/* Deletes first, so adds find a free slot. */
	for (int adds = 0; adds < 2 && !rc; adds++) {
		for (size_t i = 0; i < NODE_WEB_NETS_MAX && !rc; i++) {
			const char *ssid = form_get(f, row_name(nm, sizeof(nm), "ssid", i));
			const char *pass = form_get(f, row_name(nm, sizeof(nm), "wpass", i));
			const char *old = form_get(f, row_name(nm, sizeof(nm), "wold", i));

			ssid = ssid ? ssid : "";
			pass = pass ? pass : "";
			/* a name the device does not hold is no row to change (tampered form) */
			old = (old && in_list(stored, n_stored, old)) ? old : "";
			if (!adds && *old && strcmp(old, ssid)) {
				rc = op_add(ops, max, &n, true, old, NULL);
			} else if (adds && *ssid && (strcmp(old, ssid) || *pass)) {
				rc = op_add(ops, max, &n, false, ssid, pass);
			}
		}
	}
	return rc ? rc : (int)n;
}

int node_web_validate(const struct form *f, char *msg, size_t len)
{
	const struct node_field *fields[FORM_MAX_FIELDS];
	char canon[NODE_FIELD_STR_MAX], err[64];
	int n;

	if (len) {
		msg[0] = '\0';
	}
	if (validate_wifi(f, msg, len) != 0) {
		return -EINVAL;
	}
	n = page_fields(fields, ARRAY_SIZE(fields));
	if (n < 0) {
		return fail(msg, len, "Form", "too many fields");
	}
	for (int i = 0; i < n; i++) {
		int rc = field_canon(fields[i], form_get(f, form_name(fields[i])), canon,
				     sizeof(canon), err, sizeof(err));

		zeroize(canon, sizeof(canon));
		if (rc) {
			return fail(msg, len, msg_name(fields[i]), err);
		}
	}
	return 0;
}

int node_web_save_plan(const struct form *f, struct node_web_save_item *items, size_t max)
{
	struct tabs t;
	char err[64];
	size_t n = 0;

	page_tabs(&t);
	/* zled's save_all(): the plain Fields first, then the secrets; group order. */
	for (int secrets = 0; secrets < 2; secrets++) {
		STRUCT_SECTION_FOREACH(node_field_group, g) {
			if (!group_on_page(&t, g)) {
				continue;
			}
			for (size_t k = 0; k < g->count; k++) {
				const struct node_field *fd = &g->fields[k];
				const char *v = form_get(f, form_name(fd));
				bool empty = v && !*v;

				if ((fd->flags & NODE_FF_NO_FORM) ||
				    (fd->type == NODE_FT_SECRET) != (secrets == 1)) {
					continue;
				}
				if (secrets && empty && (fd->flags & NODE_FF_KEEP_EMPTY)) {
					continue; /* the stored one is kept */
				}
				if (n == max) {
					return -ENOSPC;
				}
				items[n].key = fd->key;
				items[n].clear = secrets && empty;
				if (field_canon(fd, v, items[n].text, sizeof(items[n].text), err,
						sizeof(err))) {
					return -EINVAL;
				}
				n++;
			}
		}
	}
	return (int)n;
}

/* ---- access ---- */

static void failed(struct node_web_backoff *b, int64_t now)
{
	if (++b->fails >= FAIL_MAX) {
		b->fails = 0;
		b->until_ms = now + FAIL_PAUSE_MS;
	}
}

int node_web_access(struct node_web_backoff *b, const struct node_web_req *r, const char *admin)
{
	const char *v = r->authorization;
	char cred[128];
	size_t n;
	char *colon;
	bool ok;

	if (!admin || !admin[0]) {
		/* A new device: open on the setup AP (Setup mode is time-limited), else off. */
		return r->setup && r->from_setup_ap ? 0 : 403;
	}
	if (r->now_ms < b->until_ms) {
		return 429; /* too many wrong passwords: no guessing */
	}
	if (!v || strncmp(v, "Basic ", 6) != 0) {
		return 401;
	}
	if (base64_decode((uint8_t *)cred, sizeof(cred) - 1, &n, (const uint8_t *)v + 6,
			  strlen(v + 6)) != 0) {
		return 401;
	}
	cred[n] = '\0';
	colon = strchr(cred, ':');
	if (!colon) {
		zeroize(cred, sizeof(cred));
		return 401;
	}
	*colon = '\0';
	/* Both compared, no short cut. */
	ok = form_equal(cred, ADMIN_USER) & form_equal(colon + 1, admin);
	zeroize(cred, sizeof(cred));
	if (ok) {
		b->fails = 0;
		return 0;
	}
	failed(b, r->now_ms);
	return 401;
}

/* "Bearer " in any letter case. */
static bool bearer_prefix(const char *v)
{
	static const char p[] = "bearer ";

	for (size_t i = 0; i < sizeof(p) - 1; i++) {
		char c = v[i];

		if (c >= 'A' && c <= 'Z') {
			c = (char)(c + ('a' - 'A'));
		}
		if (c != p[i]) {
			return false;
		}
	}
	return true;
}

int node_web_api_access(struct node_web_backoff *b, const struct node_web_req *r,
			const char *token)
{
	const char *v = r->authorization;

	if (r->setup && r->from_setup_ap) {
		return 403; /* the API is never on the setup AP */
	}
	if (!token || !token[0]) {
		return 403;
	}
	if (r->now_ms < b->until_ms) {
		return 429;
	}
	if (!v || !bearer_prefix(v)) {
		return 401; /* no token offered: not a guess */
	}
	if (form_equal(v + 7, token)) {
		b->fails = 0;
		return 0;
	}
	failed(b, r->now_ms);
	return 401;
}

void node_web_denial(int status, struct node_web_denial *d)
{
	d->www_authenticate = NULL;
	switch (status) {
	case 401:
		d->body = "Login required\n";
		d->www_authenticate =
			"Basic realm=\"" CONFIG_NODE_HOST_PREFIX "\", charset=\"UTF-8\"";
		break;
	case 429:
		d->body = "Too many wrong passwords, try again in a minute\n";
		break;
	case 403:
		d->body = "Set an admin password first: shell `node web pass <password>`, "
			  "or a factory reset and setup mode.\n";
		break;
	default:
		d->body = NULL;
		break;
	}
}

void node_web_api_denial(int status, struct node_web_denial *d)
{
	d->www_authenticate = NULL;
	switch (status) {
	case 401:
		d->body = "API token required: Authorization: Bearer <token>";
		d->www_authenticate = "Bearer realm=\"" CONFIG_NODE_HOST_PREFIX "\"";
		break;
	case 429:
		d->body = "too many wrong tokens, try again in a minute";
		break;
	case 403:
		d->body = "API off: make a token on the Access tab";
		break;
	default:
		d->body = NULL;
		break;
	}
}

void node_web_boot_id(char *out, size_t len, uint32_t a, uint32_t b)
{
	snprintf(out, len, "%08x%08x", (unsigned int)a, (unsigned int)b);
}

/* ---- HTTP API request pieces, JSON errors, statuses, setup AP ---- */

int node_api_feed(struct node_api_state *s, const struct node_web_req *r, const char *token,
		  struct node_web_backoff *b, const uint8_t *chunk, size_t n, bool final)
{
	int rc;

	if (!s->started) {
		/* Headers come with the first piece only. */
		s->started = true;
		s->len = 0;
		s->status = node_web_api_access(b, r, token);
		s->denied = s->status != 0;
	}
	if (!s->denied) {
		if (s->len + n > NODE_API_BODY_MAX) {
			s->len = NODE_API_BODY_MAX + 1; /* too large: remember, drop the rest */
		} else if (n) {
			memcpy(s->body + s->len, chunk, n);
			s->len += n;
		}
	}
	if (!final) {
		return 0;
	}
	s->started = false;
	if (s->denied) {
		rc = s->status;
	} else if (s->len > NODE_API_BODY_MAX) {
		rc = 413;
	} else {
		s->body[s->len] = '\0';
		return 1;
	}
	zeroize(s->body, sizeof(s->body));
	s->len = 0;
	return rc;
}

int node_web_json_error(char *buf, size_t len, const char *msg)
{
	struct node_html h;

	node_html_init(&h, buf, len);
	puts_raw(&h, "{\"error\":\"");
	for (const char *c = msg; *c; c++) {
		switch (*c) {
		case '"':
			puts_raw(&h, "\\\"");
			break;
		case '\\':
			puts_raw(&h, "\\\\");
			break;
		case '\n':
			puts_raw(&h, "\\n");
			break;
		case '\r':
			puts_raw(&h, "\\r");
			break;
		case '\t':
			puts_raw(&h, "\\t");
			break;
		default:
			if ((unsigned char)*c < 0x20) {
				node_html_printf(&h, "\\u%04x", (unsigned int)(unsigned char)*c);
			} else {
				put(&h, c, 1);
			}
			break;
		}
	}
	puts_raw(&h, "\"}");
	return h.overflow ? -ENOSPC : (int)h.len;
}

int node_web_status_norm(int rc)
{
	return rc >= 100 && rc <= 599 ? rc : 500;
}

bool node_web_status_has_body(int s)
{
	return s != 204 && s != 304;
}

bool node_web_from_setup_ap(const uint8_t peer[4], const uint8_t local[4])
{
	return local[0] == 192 && local[1] == 168 && local[2] == 4 && local[3] == 1 &&
	       peer[0] == 192 && peer[1] == 168 && peer[2] == 4;
}
