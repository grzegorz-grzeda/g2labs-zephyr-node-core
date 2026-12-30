/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Rendering of the Configuration page: Field fragments and the whole page. Every expected
 * fragment is a literal copied from zled's web.c (render_form, out_text, out_num, out_pass,
 * out_tenths, out_policy, the tz datalist, style, tab CSS, nav and script), so the core tabs
 * stay byte-identical for the owner.
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/config.h>
#include <node/web.h>

#include "node_web.h"
#include "web_fields.h"

static char buf[CONFIG_NODE_WEB_PAGE_MAX];
static struct node_html out;

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	web_reset();
	memset(buf, 0, sizeof(buf));
	node_html_init(&out, buf, sizeof(buf));
}

static const struct node_field *field(const char *key)
{
	const struct node_field *f = node_field_find(key);

	zassert_not_null(f, "no Field %s", key);
	return f;
}

static const char *render(const char *key)
{
	node_html_init(&out, buf, sizeof(buf));
	node_web_render_field(field(key), &out);
	zassert_false(out.overflow);
	return buf;
}

/* ---- one Field per type ---- */

ZTEST(web_field, test_text_field_matches_zled)
{
	zassert_str_equal(render("host"),
			  "<label>Host<input name=host maxlength=63 "
			  "value=\"homeassistant.local\"></label>");
}

ZTEST(web_field, test_text_field_escapes_value_and_keeps_hint_html)
{
	web_set("user", "a\"b<c>&'d");
	zassert_str_equal(render("user"),
			  "<label>User<input name=user maxlength=31 "
			  "value=\"a&quot;b&lt;c&gt;&amp;&#39;d\"></label>");
	/* zled prints hints as HTML, not escaped. */
	zassert_str_equal(render("prefix"),
			  "<label>Topic prefix<input name=prefix maxlength=31 value=\"zled\">"
			  "<small>The device ID is appended: prefix/<id>/…</small></label>");
}

ZTEST(web_field, test_number_field_matches_zled)
{
	zassert_str_equal(render("port"),
			  "<label>Port<input type=number name=port min=1 max=65535 "
			  "value=1883></label>");
	zassert_str_equal(render("max_bri"),
			  "<label>Maximum output<input type=number name=max_bri min=1 max=100 "
			  "value=80><small>Caps the LEDs; Home Assistant still shows 0-100 %."
			  "</small></label>");
}

ZTEST(web_field, test_tenths_field_matches_zled)
{
	zassert_str_equal(render("t_offset"),
			  "<label>Temperature offset<input type=number name=t_offset value=-1.5 "
			  "min=-10.0 max=10.0 step=0.1 required><small>Added to the reading; a "
			  "sensor near the board reads warm.</small></label>");
	web_set("t_offset", "5");
	zassert_str_equal(render("t_offset"),
			  "<label>Temperature offset<input type=number name=t_offset value=0.5 "
			  "min=-10.0 max=10.0 step=0.1 required><small>Added to the reading; a "
			  "sensor near the board reads warm.</small></label>");
}

ZTEST(web_field, test_enum_field_matches_zled_policy_select)
{
	zassert_str_equal(render("led_boot"),
			  "<label>At power-on<select name=led_boot><option>off</option>"
			  "<option>on</option><option selected>last</option></select></label>");
}

ZTEST(web_field, test_enum_field_with_labels_shows_labels_posts_choice)
{
	zassert_str_equal(render("mode"),
			  "<label>Mode<select name=mode><option value=off>Off</option>"
			  "<option value=on selected>On</option></select></label>");
}

ZTEST(web_field, test_render_callback_replaces_default)
{
	zassert_str_equal(render("fx_reverse"),
			  "<label>Effect direction<select name=fx_reverse>"
			  "<option value=0 selected>From the start</option>"
			  "<option value=1>From the end</option></select></label>");
	zassert_equal(web_fx_render_calls, 1);
}

ZTEST(web_field, test_secret_shows_only_not_set)
{
	zassert_str_equal(render("pass"),
			  "<label>Password<input type=password name=mpass maxlength=63 "
			  "autocomplete=new-password placeholder=\"not set\"></label>");
}

ZTEST(web_field, test_secret_shows_only_set_never_the_value)
{
	web_set("pass", SECRET_MQTT);
	zassert_str_equal(render("pass"),
			  "<label>Password<input type=password name=mpass maxlength=63 "
			  "autocomplete=new-password placeholder=\"•••••• unchanged\"></label>");
	zassert_is_null(strstr(buf, SECRET_MQTT));
}

ZTEST(web_field, test_admin_password_required_only_while_unset)
{
	zassert_str_equal(render("admin"),
			  "<label>Admin password<input type=password name=admin maxlength=63 "
			  "autocomplete=new-password placeholder=\"not set\" required><small>User "
			  "\"admin\", at least 8 characters. Sent unencrypted (HTTP) on your network."
			  "</small></label>");
	web_set("admin", SECRET_ADMIN);
	zassert_str_equal(render("admin"),
			  "<label>Admin password<input type=password name=admin maxlength=63 "
			  "autocomplete=new-password placeholder=\"•••••• unchanged\"><small>User "
			  "\"admin\", at least 8 characters. Sent unencrypted (HTTP) on your network."
			  "</small></label>");
	zassert_is_null(strstr(buf, SECRET_ADMIN));
}

ZTEST(web_field, test_time_zone_field_has_preset_datalist)
{
	zassert_str_equal(render("tz"),
			  "<label>Time zone<input name=tz list=tzs required maxlength=47 "
			  "value=\"CET-1CEST,M3.5.0,M10.5.0/3\"><datalist id=tzs>"
			  "<option value=\"CET-1CEST,M3.5.0,M10.5.0/3\">Central Europe (Warsaw, Berlin)"
			  "<option value=\"GMT0BST,M3.5.0/1,M10.5.0\">UK, Ireland"
			  "<option value=\"WET0WEST,M3.5.0/1,M10.5.0\">Western Europe (Lisbon)"
			  "<option value=\"EET-2EEST,M3.5.0/3,M10.5.0/4\">Eastern Europe (Kyiv, Helsinki)"
			  "<option value=\"UTC0\">UTC</datalist>"
			  "<small>POSIX TZ string; pick one or type your own.</small></label>");
}

ZTEST(web_field, test_api_token_is_not_a_form_field)
{
	const struct node_field *f = field("api_token");

	zassert_equal(f->type, NODE_FT_SECRET);
	zassert_true(f->flags & NODE_FF_NO_FORM);
	zassert_true(field("admin")->flags & NODE_FF_KEEP_EMPTY);
	zassert_true(field("pass")->flags & NODE_FF_KEEP_EMPTY);
}

ZTEST_SUITE(web_field, NULL, NULL, before, NULL, NULL);

/* ---- the page ---- */

/* zled's style block, verbatim. */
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

static const char *const tz_datalist =
	"<datalist id=tzs>"
	"<option value=\"CET-1CEST,M3.5.0,M10.5.0/3\">Central Europe (Warsaw, Berlin)"
	"<option value=\"GMT0BST,M3.5.0/1,M10.5.0\">UK, Ireland"
	"<option value=\"WET0WEST,M3.5.0/1,M10.5.0\">Western Europe (Lisbon)"
	"<option value=\"EET-2EEST,M3.5.0/3,M10.5.0/4\">Eastern Europe (Kyiv, Helsinki)"
	"<option value=\"UTC0\">UTC</datalist>";

#define CSRF "00112233445566778899aabbccddeeff"
#define DEV  "ABC123"

static struct node_web_page_ctx ctx;

static void page_before(void *fixture)
{
	before(fixture);
	ctx = (struct node_web_page_ctx){
		.device_id = DEV,
		.fw_version = "1.2.3",
		.ssid = "HomeNet",
		.diag_json = "{\"uptime\":5,\"ssid\":\"<b>x</b>\"}",
		.csrf = CSRF,
		.msg = NULL,
		.setup = false,
	};
}

static int hook_calls;

/* zled puts its Identify button here. */
void node_app_web_status(struct node_html *o)
{
	hook_calls++;
	node_html_printf(o, "<p id=hook>hook</p>");
}

static const char *page(void)
{
	hook_calls = 0;
	node_html_init(&out, buf, sizeof(buf));
	node_web_render_page(&out, &ctx);
	zassert_false(out.overflow, "page fits CONFIG_NODE_WEB_PAGE_MAX");
	return buf;
}

static void has(const char *p, const char *frag)
{
	zassert_not_null(strstr(p, frag), "missing: %s", frag);
}

static void not_has(const char *p, const char *frag)
{
	zassert_is_null(strstr(p, frag), "unexpected: %s", frag);
}

/* Position of frag in p; fails when absent. */
static size_t at(const char *p, const char *frag)
{
	const char *s = strstr(p, frag);

	zassert_not_null(s, "missing: %s", frag);
	return s - p;
}

ZTEST(web_page, test_head_title_and_heading_carry_product_name)
{
	const char *p = page();
	char head[4096];

	snprintf(head, sizeof(head),
		 "<!DOCTYPE html><html><head><meta charset=utf-8>"
		 "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
		 "<title>zled " DEV "</title>%s</head><body>",
		 style);
	zassert_equal(strncmp(p, head, strlen(head)), 0, "page head differs from zled");
	has(p, "<header><div class=w><h1>zled · " DEV "</h1><p>Firmware 1.2.3</p></div></header>"
	       "<div class=w><nav>");
}

ZTEST(web_page, test_tabs_core_and_application_in_order)
{
	const char *p = page();

	has(p, "<style>#t0:checked~.w #p0,#t1:checked~.w #p1,#t2:checked~.w #p2,"
	       "#t3:checked~.w #p3,#t4:checked~.w #p4,#t5:checked~.w #p5,#t6:checked~.w #p6"
	       "{display:block}#t0:checked~.w nav [for=t0],#t1:checked~.w nav [for=t1],"
	       "#t2:checked~.w nav [for=t2],#t3:checked~.w nav [for=t3],"
	       "#t4:checked~.w nav [for=t4],#t5:checked~.w nav [for=t5],"
	       "#t6:checked~.w nav [for=t6]"
	       "{background:var(--acc);border-color:var(--acc);color:#fff}</style>");
	has(p, "<nav><label for=t0>Status</label><label for=t1>Wi-Fi</label>"
	       "<label for=t2>MQTT</label><label for=t3>Light</label><label for=t4>Time</label>"
	       "<label for=t5>Firmware</label><label for=t6>Access</label></nav>");
	has(p, "<script>var T=['status','wifi','mqtt','light','time','firmware','access'],"
	       "R=document.querySelectorAll('input[name=_t]'),F=document.forms;"
	       "function go(i){R[i].checked=true;history.replaceState(null,'','#'+T[i]);"
	       "F[0].action=F[1].action='/save#'+T[i]}"
	       "R.forEach(function(r,i){r.addEventListener('change',function(){go(i)})});"
	       "var h=T.indexOf(location.hash.slice(1));if(h>=0)go(h);"
	       "document.querySelectorAll('section input').forEach(function(i){"
	       "i.addEventListener('invalid',function(){go(+i.closest('section').dataset.t)})})"
	       "</script></body></html>");
	zassert_true(at(p, "<section id=p0 data-t=0>") < at(p, "<section id=p1 data-t=1>"));
	has(p, "<section id=p6 data-t=6>");
	zassert_is_null(strstr(p, "id=t7"), "7 tabs only");
}

ZTEST(web_page, test_opens_on_status_normally)
{
	const char *p = page();

	has(p, "<form method=post action=/save><input type=hidden name=csrf value=" CSRF ">"
	       "<input type=radio name=_t id=t0 checked><input type=radio name=_t id=t1>"
	       "<input type=radio name=_t id=t2><input type=radio name=_t id=t3>"
	       "<input type=radio name=_t id=t4><input type=radio name=_t id=t5>"
	       "<input type=radio name=_t id=t6><header>");
}

ZTEST(web_page, test_opens_on_wifi_in_setup_mode)
{
	ctx.setup = true;

	const char *p = page();

	has(p, "<input type=radio name=_t id=t0><input type=radio name=_t id=t1 checked>"
	       "<input type=radio name=_t id=t2>");
	has(p, "<p>Firmware 1.2.3 · setup mode</p>");
}

ZTEST(web_page, test_both_forms_carry_csrf_token)
{
	const char *p = page();

	has(p, "<form method=post action=/save><input type=hidden name=csrf value=" CSRF ">");
	has(p, "<div class=s><button>Save and restart</button></div></div></form>"
	       "<form id=tk method=post action=/save><input type=hidden name=csrf value=" CSRF
	       "></form><script>var T=[");
}

ZTEST(web_page, test_message_is_escaped_above_tabs)
{
	ctx.msg = "MQTT port: 1-65535 <x>";

	const char *p = page();

	has(p, "</header><div class=w><div class=m>MQTT port: 1-65535 &lt;x&gt;</div><nav>");
}

ZTEST(web_page, test_status_tab_device_table_hook_and_diag)
{
	const char *p = page();

	has(p, "</nav><section id=p0 data-t=0><div class=c><h2>Device</h2><table id=st></table>"
	       "<p id=hook>hook</p></div><script>function e(s){return String(s).replace("
	       "/[&<>\"']/g,function(c){return '&#'+c.charCodeAt(0)+';'})}");
	zassert_equal(hook_calls, 1);
	/* The SSID in the diagnostics is someone else's text: no tag out of it. */
	has(p, "d={\"uptime\":5,\"ssid\":\" b x /b \"},u=d.uptime");
	has(p, "['Device ID','" DEV "'],['Firmware','1.2.3'],['Network',e(d.ssid||'—')],"
	       "['Signal',d.ssid?d.rssi+' dBm<span class=bar><i style=width:'+r+'%></i></span>':'—'],"
	       "['Channel',d.channel||'—'],['Address',e(d.ip||'—')],"
	       "['Uptime',(u>=86400?Math.floor(u/86400)+' d ':'')+(u>=3600?Math.floor(u%86400/3600)"
	       "+' h ':'')+Math.floor(u%3600/60)+' min'+(u<3600?' '+u%60+' s':'')],"
	       "['Last reset',e(d.reset)],['Time',d.time?e(d.time):'not synced yet']");
}

/* Row 0 keeps zled's names (ssid, wpass) so older scripts still post a valid form. */
ZTEST(web_page, test_wifi_tab_without_wifi_view_shows_the_stored_network)
{
	const char *p = page();

	has(p, "<section id=p1 data-t=1><div class=c><h2>Wi-Fi networks</h2>"
	       "<label>Network name (SSID)<input name=ssid maxlength=32 list=wl "
	       "value=\"HomeNet\"></label><input type=hidden name=wold value=\"HomeNet\">"
	       "<label>Password<input type=password name=wpass maxlength=64 "
	       "autocomplete=new-password placeholder=\"•••••• unchanged\"></label>"
	       "<label>Another network (SSID)<input name=ssid1 maxlength=32 list=wl "
	       "value=\"\"></label><input type=hidden name=wold1 value=\"\">"
	       "<label>Password<input type=password name=wpass1 maxlength=64 "
	       "autocomplete=new-password placeholder=\"not set\"></label>");
	has(p, "name=ssid3 ");
	not_has(p, "name=ssid4 ");
	has(p, "<small>WPA2, at least 8 characters. Empty: keep the stored one, or an open "
	       "network. Clear a name to delete that network.");
	not_has(p, "Visible networks");

	ctx.ssid = "";
	p = page();
	has(p, "<label>Network name (SSID)<input name=ssid maxlength=32 list=wl value=\"\">"
	       "</label><input type=hidden name=wold value=\"\"><label>Password<input "
	       "type=password name=wpass maxlength=64 autocomplete=new-password "
	       "placeholder=\"not set\"></label>");
}

static const uint8_t AP1[6] = {0xaa, 0xbb, 0xcc, 0, 0, 1};

static const struct node_web_net nets[] = {
	{.ssid = "HomeNet", .secured = true, .state = NODE_WEB_NET_CONNECTED, .rssi = -61},
	{.ssid = "Attic\"<x>", .secured = false, .state = NODE_WEB_NET_VISIBLE, .rssi = -77},
	{.ssid = "Away", .secured = true, .state = NODE_WEB_NET_NOT_VISIBLE},
};
static const struct node_web_seen seen[] = {
	{.ssid = "HomeNet", .rssi = -61, .secured = true},
	{.ssid = "Cafe<b>", .rssi = -80, .secured = false},
};
static const struct node_web_ap aps[] = {
	{.ssid = "HomeNet", .bssid = AP1, .rssi = -60, .smooth = -61, .age_s = 12, .fails = 1,
	 .switches = 2, .current = true},
};

ZTEST(web_page, test_wifi_tab_lists_networks_with_state_and_scan)
{
	struct node_web_wifi w = {
		.nets = nets, .n_nets = ARRAY_SIZE(nets), .seen = seen, .n_seen = ARRAY_SIZE(seen),
		.aps = aps, .n_aps = ARRAY_SIZE(aps), .roaming = true,
	};
	const char *p;

	ctx.wifi = &w;
	p = page();
	has(p, "value=\"HomeNet\"></label><input type=hidden name=wold value=\"HomeNet\">"
	       "<label>Password<input type=password name=wpass maxlength=64 "
	       "autocomplete=new-password placeholder=\"•••••• unchanged\">"
	       "<small>Connected, -61 dBm</small></label>");
	has(p, "name=ssid1 maxlength=32 list=wl value=\"Attic&quot;&lt;x&gt;\"></label>"
	       "<input type=hidden name=wold1 value=\"Attic&quot;&lt;x&gt;\">");
	has(p, "placeholder=\"open network\"><small>Visible, -77 dBm</small>");
	has(p, "value=\"Away\"></label><input type=hidden name=wold2 value=\"Away\">");
	has(p, "<small>Not visible in the last scan</small>");
	has(p, "<datalist id=wl><option value=\"HomeNet\"><option value=\"Cafe&lt;b&gt;\">"
	       "</datalist>");
	has(p, "<h2>Visible networks</h2><table><tr><td>HomeNet</td><td>-61 dBm</td>"
	       "<td>secured</td></tr><tr><td>Cafe&lt;b&gt;</td><td>-80 dBm</td><td>open</td>"
	       "</tr></table>");
	has(p, "<button form=tk class=b2 name=act value=wifi_scan>Scan</button>");
	/* the roaming Fields follow the networks on the Wi-Fi tab */
	has(p, "<h2>Roaming</h2>");
	zassert_true(at(p, "<h2>Roaming</h2>") < at(p, "<section id=p2"));
	zassert_true(at(p, "<h2>Roaming</h2>") > at(p, "<h2>Visible networks</h2>"));
	/* Status tab: the access points */
	has(p, "<h2>Access points</h2><p>Roaming: the device picks the strongest.</p>");
	has(p, "<tr><td>● HomeNet</td><td>aa:bb:cc:00:00:01</td><td>-60 dBm</td>"
	       "<td>-61 dBm</td><td>12 s ago</td><td>1</td><td>2</td></tr>");
	zassert_true(at(p, "<h2>Access points</h2>") < at(p, "<section id=p1"));

	w.scanning = true;
	p = page();
	has(p, "<h2>Visible networks</h2><p>Scanning…</p>");
	w.scanning = false;
	w.n_seen = 0;
	w.n_aps = 0;
	p = page();
	has(p, "<h2>Visible networks</h2><p>None found yet.</p>");
	not_has(p, "Access points");
	ctx.wifi = NULL;
}

ZTEST(web_page, test_mqtt_tab_matches_zled)
{
	const char *p = page();

	has(p, "<section id=p2 data-t=2><div class=c><h2>MQTT broker</h2><div class=g>"
	       "<label>Host<input name=host maxlength=63 value=\"homeassistant.local\"></label>"
	       "<label>Port<input type=number name=port min=1 max=65535 value=1883></label>"
	       "<label>User<input name=user maxlength=31 value=\"\"></label>"
	       "<label>Password<input type=password name=mpass maxlength=63 "
	       "autocomplete=new-password placeholder=\"not set\"></label>"
	       "</div></div><div class=c><h2>Topics</h2>"
	       "<label>Topic prefix<input name=prefix maxlength=31 value=\"zled\">"
	       "<small>The device ID is appended: prefix/<id>/…</small></label>"
	       "<label>Home Assistant discovery prefix<input name=discovery maxlength=31 "
	       "value=\"homeassistant\"></label></div></section><section id=p3 data-t=3>");
}

ZTEST(web_page, test_application_tab_from_descriptors)
{
	const char *p = page();
	size_t s3 = at(p, "<section id=p3 data-t=3><div class=c><h2>Light</h2>");
	size_t s4 = at(p, "<section id=p4 data-t=4>");
	size_t a = at(p, "<label>Maximum output<input type=number name=max_bri min=1 max=100 "
			 "value=80>");
	size_t b = at(p, "<label>Temperature offset<input type=number name=t_offset value=-1.5 "
			 "min=-10.0 max=10.0 step=0.1 required>");
	size_t c = at(p, "<label>At power-on<select name=led_boot>");
	size_t d = at(p, "<label>Effect direction<select name=fx_reverse>");
	size_t e = at(p, "<label>Mode<select name=mode>");
	size_t f = at(p, "name=lpr");

	zassert_true(s3 < a && a < b && b < c && c < d && d < e && e < f && f < s4,
		     "Fields in descriptor order on the Light tab");
}

ZTEST(web_page, test_time_tab_matches_zled)
{
	const char *p = page();
	char want[1024];

	snprintf(want, sizeof(want),
		 "<section id=p4 data-t=4><div class=c><h2>Clock</h2><div class=g>"
		 "<label>NTP server<input name=ntp maxlength=63 value=\"pool.ntp.org\"><small>Asked "
		 "when the router offers none by DHCP. Empty: the router's only.</small></label>"
		 "<label>Time zone<input name=tz list=tzs required maxlength=47 "
		 "value=\"CET-1CEST,M3.5.0,M10.5.0/3\">%s<small>POSIX TZ string; pick one or type "
		 "your own.</small></label></div></div></section><section id=p5 data-t=5>",
		 tz_datalist);
	has(p, want);
}

ZTEST(web_page, test_firmware_tab_matches_zled)
{
	const char *p = page();

	has(p, "<section id=p5 data-t=5><div class=c><h2>Firmware update</h2>"
	       "<label>Image URL<input name=fw_url maxlength=127 value=\"\"><small>Plain http://, "
	       "e.g. Home Assistant's /local/. Used by Install in Home Assistant.</small></label>"
	       "</div></section><section id=p6 data-t=6>");
}

/*
 * ISSUE-0005: with HTTP FOTA the Firmware tab shows the last run and an "Update now" button that
 * posts act=fota with the CSRF token (the token buttons' form, tk).
 */
#define FOTA_BTN "<button form=tk name=act value=fota>Update now</button>"

static struct node_fota_status fota;

/* The Firmware tab's HTML (section p5) of the page; fails when absent. */
static const char *firmware_tab(char *tab, size_t len)
{
	const char *p = page();
	size_t from = at(p, "<section id=p5 data-t=5>");
	size_t to = at(p, "<section id=p6 data-t=6>");

	zassert_true(to > from && to - from < len);
	memcpy(tab, p + from, to - from);
	tab[to - from] = '\0';
	return tab;
}

static char tab[4096];

ZTEST(web_page, test_firmware_tab_idle_shows_state_and_update_button)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_IDLE};
	ctx.fota = &fota;

	const char *t = firmware_tab(tab, sizeof(tab));

	has(t, "<label>Image URL<input name=fw_url maxlength=127 value=\"\">");
	has(t, "<p id=fs>No update running.</p><div class=bt>" FOTA_BTN "</div>");
	zassert_true(at(t, "name=fw_url") < at(t, FOTA_BTN), "the URL comes first");
}

ZTEST(web_page, test_update_button_posts_the_csrf_form)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_IDLE};
	ctx.fota = &fota;

	const char *p = page();

	has(p, FOTA_BTN);
	has(p, "<form id=tk method=post action=/save><input type=hidden name=csrf value=" CSRF
	       "></form>");
}

ZTEST(web_page, test_firmware_tab_downloading_shows_percent_and_no_button)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_DOWNLOADING, .pct = 42};
	ctx.fota = &fota;

	const char *t = firmware_tab(tab, sizeof(tab));

	has(t, "<p id=fs>Downloading: 42 %</p>");
	zassert_is_null(strstr(t, "value=fota"), "no second start while busy");
}

ZTEST(web_page, test_firmware_tab_failed_shows_error_and_button)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_FAILED, .pct = 20};
	strcpy(fota.err, "HTTP 404");
	ctx.fota = &fota;

	const char *t = firmware_tab(tab, sizeof(tab));

	has(t, "<p id=fs>Last update failed: HTTP 404</p><div class=bt>" FOTA_BTN "</div>");
}

/* The error may quote a server's reply: it is text, not HTML. */
ZTEST(web_page, test_firmware_tab_error_text_is_escaped)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_FAILED};
	strcpy(fota.err, "<b>bad</b> & \"x\"");
	ctx.fota = &fota;

	const char *t = firmware_tab(tab, sizeof(tab));

	has(t, "<p id=fs>Last update failed: &lt;b&gt;bad&lt;/b&gt; &amp; &quot;x&quot;</p>");
	zassert_is_null(strstr(t, "<b>bad"));
}

ZTEST(web_page, test_firmware_tab_done_says_restarting_and_no_button)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_DONE, .pct = 100};
	ctx.fota = &fota;

	const char *t = firmware_tab(tab, sizeof(tab));

	has(t, "<p id=fs>Image downloaded, restarting.</p>");
	zassert_is_null(strstr(t, "value=fota"));
}

ZTEST(web_page, test_firmware_tab_smp_upload_shows_line_and_no_button)
{
	fota = (struct node_fota_status){.state = NODE_FOTA_SMP_UPLOAD};
	ctx.fota = &fota;

	const char *t = firmware_tab(tab, sizeof(tab));

	has(t, "<p id=fs>Upload over SMP running.</p>");
	zassert_is_null(strstr(t, "value=fota"), "no HTTP pull during an SMP upload");
}

/* CONFIG_NODE_FOTA_HTTP=n: no state line, no button (the tab is zled's, see above). */
ZTEST(web_page, test_without_http_fota_no_state_and_no_button)
{
	ctx.fota = NULL;

	const char *p = page();

	zassert_is_null(strstr(p, "value=fota"));
	zassert_is_null(strstr(p, "id=fs"));
}

ZTEST(web_page, test_access_tab_without_password_or_token)
{
	const char *p = page();

	has(p, "<section id=p6 data-t=6><div class=c><h2>This page</h2>"
	       "<label>Admin password<input type=password name=admin maxlength=63 "
	       "autocomplete=new-password placeholder=\"not set\" required><small>User \"admin\", "
	       "at least 8 characters. Sent unencrypted (HTTP) on your network.</small></label>"
	       "</div><div class=c><h2>HTTP API</h2><p>Off: make a token to turn it on.</p>"
	       "<div class=bt><button form=tk name=act value=token_new>New token</button></div>");
	zassert_is_null(strstr(p, "value=token_off"));
}

ZTEST(web_page, test_access_tab_with_password_and_token)
{
	web_set("admin", SECRET_ADMIN);
	web_set("api_token", SECRET_TOKEN);

	const char *p = page();

	has(p, "<label>Admin password<input type=password name=admin maxlength=63 "
	       "autocomplete=new-password placeholder=\"•••••• unchanged\"><small>");
	has(p, "<div class=c><h2>HTTP API</h2><p>On. The token was shown once, when made; a new "
	       "one replaces it.</p><div class=bt><button form=tk name=act value=token_new>New "
	       "token</button><button form=tk class=b2 name=act value=token_off>Turn off</button>"
	       "</div>");
}

ZTEST(web_page, test_secrets_never_rendered)
{
	web_set("pass", SECRET_MQTT);
	web_set("admin", SECRET_ADMIN);
	web_set("api_token", SECRET_TOKEN);

	const char *p = page();

	zassert_true(strlen(p) > 1000, "a page was rendered");
	zassert_is_null(strstr(p, SECRET_MQTT));
	zassert_is_null(strstr(p, SECRET_ADMIN));
	zassert_is_null(strstr(p, SECRET_TOKEN));
	zassert_is_null(strstr(p, "name=api_token"), "the token is no form field");
}

ZTEST(web_page, test_small_buffer_reports_truncation)
{
	static struct {
		char b[1024];
		unsigned char post[16];
	} small;

	memset(&small, 0x5A, sizeof(small));
	node_html_init(&out, small.b, sizeof(small.b));
	node_web_render_page(&out, &ctx);
	zassert_true(out.overflow, "the page does not fit 1 KiB");
	zassert_equal(strlen(small.b), sizeof(small.b) - 1, "filled, NUL-terminated");
	for (size_t i = 0; i < sizeof(small.post); i++) {
		zassert_equal(small.post[i], 0x5A);
	}
}

ZTEST_SUITE(web_page, NULL, NULL, page_before, NULL, NULL);

/* ---- review round 1 ---- */

ZTEST(web_field, test_uint_renders_full_unsigned_range)
{
	zassert_str_equal(render("big"),
			  "<label>Big<input type=number name=big min=0 max=2147483647 "
			  "value=7></label>");
}

ZTEST(web_page, test_application_grid_card_matches_zled_relay)
{
	const char *p = page();
	size_t card = at(p, "<div class=c><h2>Relay 1</h2><div class=g>"
			    "<label>Auto-off (s)<input type=number name=relay1_auto min=0 "
			    "max=86400 value=0><small>0 = never</small></label></div></div>");

	zassert_true(at(p, "<h2>Light</h2>") < card && card < at(p, "<section id=p4 data-t=4>"),
		     "second card of the Light tab");
}

/* ---- card notes (ISSUE-0009 gap): zled web.c:355-365 ---- */

ZTEST(web_page, test_card_note_sits_between_title_and_grid)
{
	const char *p = page();
	size_t card = at(p, "<div class=c><h2>Temperature and humidity</h2><p>SHT3x found.</p>"
			    "<div class=g><label>Read every (s)<input type=number "
			    "name=th_interval min=10 max=3600 value=60></label></div></div>");

	zassert_true(at(p, "<h2>Relay 1</h2>") < card && card < at(p, "<section id=p4 data-t=4>"),
		     "after the relay card on the Light tab");
}

ZTEST(web_page, test_card_note_sits_before_the_first_field_without_grid)
{
	const char *p = page();

	has(p, "<div class=c><h2>Noted</h2><p>Plain note.</p><label>Note A<input type=number "
	       "name=note_a min=0 max=9 value=1></label></div>");
}

ZTEST(web_page, test_note_that_writes_nothing_leaves_the_card_unchanged)
{
	const char *p = page();

	has(p, "<div class=c><h2>Quiet</h2><label>Note B<input type=number name=note_b min=0 "
	       "max=9 value=2></label></div>");
	zassert_equal(web_note_calls, 3, "each note runs once per page: %d", web_note_calls);
}

ZTEST(web_page, test_cards_without_a_note_are_unchanged)
{
	const char *p = page();

	has(p, "<div class=c><h2>Light</h2><label>Maximum output<input type=number name=max_bri");
	has(p, "<div class=c><h2>Relay 1</h2><div class=g><label>Auto-off (s)");
	has(p, "<div class=c><h2>Topics</h2><label>Topic prefix");
}

ZTEST(web_page, test_tabless_group_not_rendered)
{
	const char *p = page();

	zassert_is_null(strstr(p, "name=hidden"));
	zassert_is_null(strstr(p, "Hidden"));
	zassert_is_null(strstr(p, "id=t7"), "no tab for it");
}

ZTEST(web_page, test_application_secret_never_rendered)
{
	const char *p = page();

	has(p, "name=apikey");
	zassert_is_null(strstr(p, "stored-key"));
}

/* Every list full, every name 32 characters that escape to 5 bytes each: the page still fits. */
ZTEST(web_page, test_full_wifi_lists_fit_the_page_buffer)
{
	static const char q32[] = "\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"";
	static struct node_web_net n[NODE_WEB_NETS_MAX];
	static struct node_web_seen sn[10];
	static struct node_web_ap ap[8];
	struct node_web_wifi w = {
		.nets = n, .n_nets = ARRAY_SIZE(n), .seen = sn, .n_seen = ARRAY_SIZE(sn),
		.aps = ap, .n_aps = ARRAY_SIZE(ap), .roaming = true,
	};

	zassert_equal(strlen(q32), 32);
	for (size_t i = 0; i < ARRAY_SIZE(n); i++) {
		n[i] = (struct node_web_net){.ssid = q32, .state = NODE_WEB_NET_VISIBLE, .rssi = -100};
	}
	for (size_t i = 0; i < ARRAY_SIZE(sn); i++) {
		sn[i] = (struct node_web_seen){.ssid = q32, .rssi = -100};
	}
	for (size_t i = 0; i < ARRAY_SIZE(ap); i++) {
		ap[i] = (struct node_web_ap){.ssid = q32, .bssid = AP1, .rssi = -100, .smooth = -100,
					     .age_s = UINT32_MAX, .fails = UINT16_MAX,
					     .switches = UINT16_MAX};
	}
	ctx.wifi = &w;
	ctx.msg = "Wi-Fi password 4: at least 8 characters";
	(void)page(); /* fails on overflow */
	TC_PRINT("page with full Wi-Fi lists: %zu of %d bytes\n", out.len,
		 CONFIG_NODE_WEB_PAGE_MAX);
	ctx.wifi = NULL;
	ctx.msg = NULL;
}
