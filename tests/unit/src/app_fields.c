/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/init.h>
#include <zephyr/settings/settings.h>
#include <node/config.h>
#include <node/wifi_roam.h>

#include "app_fields.h"

struct test_app_cfg test_app;
struct node_config test_boot_cfg;
struct node_roam_cfg test_boot_roam;

/* node_cfg as the module initialises it, before any test (or settings_load()) touches it. */
static int snapshot(void)
{
	test_boot_cfg = node_cfg;
	test_boot_roam = node_roam_cfg;
	return 0;
}
SYS_INIT(snapshot, APPLICATION, 0);

static const char *const boot_choices[] = {"off", "on", "last"};

/* zled's led_pin_valid(): GPIO8 (board LED) or GPIO22 (strip connector). */
static int pin_check(const struct node_field *f, const char *text)
{
	(void)f;
	return (!strcmp(text, "8") || !strcmp(text, "22")) ? 0 : -EINVAL;
}

void test_app_defaults(void)
{
	test_app = (struct test_app_cfg){
		.max_bri = TEST_MAX_BRI_DEF,
		.t_offset = TEST_T_OFFSET_DEF,
		.fx_reverse = false,
		.led_boot = TEST_LED_BOOT_DEF,
		.relay1_auto = TEST_RELAY1_AUTO_DEF,
		.lpr = TEST_LPR_DEF,
		.led_pin = TEST_LED_PIN_DEF,
		.i32 = TEST_I32_DEF,
		.hooked = TEST_HOOKED_DEF,
		.smp_hook = TEST_SMP_HOOK_DEF,
	};
}

void test_config_reset(void)
{
	char name[24];

	STRUCT_SECTION_FOREACH(node_field_group, g) {
		for (size_t i = 0; i < g->count; i++) {
			snprintf(name, sizeof(name), "%s/%s", node_field_tree(&g->fields[i]),
				 g->fields[i].key);
			(void)settings_delete(name);
		}
	}
	(void)settings_delete("app/nosuch");
	(void)settings_delete("node/nosuch");
	node_cfg = test_boot_cfg;
	node_roam_cfg = test_boot_roam;
	test_app_defaults();
}

/*
 * Application groups sort after every core group (node_fg_0_*), then by id: app_g40_extra
 * comes before app_g50_test. Ids sort as text, so app_g100 would sort before app_g40.
 */
NODE_FIELDS_DEFINE(app_g50_test, "Light", NULL,
		   NODE_FIELD_UINT("max_bri", "Max brightness", test_app.max_bri, 1, 100,
				   NODE_FF_SMP_WRITABLE),
		   NODE_FIELD_INT("t_offset", "Temperature offset", test_app.t_offset, -100, 100,
				  NODE_FF_TENTHS | NODE_FF_SMP_WRITABLE),
		   NODE_FIELD_BOOL("fx_reverse", "Direction", test_app.fx_reverse, 0),
		   NODE_FIELD_ENUM("led_boot", "At power-on", test_app.led_boot, boot_choices, 0),
		   NODE_FIELD_UINT("relay1_auto", "Auto off", test_app.relay1_auto, 0, 86400, 0),
		   NODE_FIELD_UINT("lpr", "Litres per pulse", test_app.lpr, 1, 10000000,
				   NODE_FF_LOAD_IGNORE | NODE_FF_REBOOT),
		   {.key = "led_pin",
		    .label = "LED pin",
		    .ptr = &test_app.led_pin,
		    .size = sizeof(test_app.led_pin),
		    .type = NODE_FT_UINT,
		    .min = 0,
		    .max = 30,
		    .check = pin_check});

/* Defined after app_g50_test on purpose: the order on the page comes from the id, not the file. */
NODE_FIELDS_DEFINE(app_g40_extra, "Extra", NULL,
		   NODE_FIELD_INT("i32", "Signed 32", test_app.i32, -2000000, 2000000, 0));

struct test_on_change test_on_change;

void test_on_change_reset(void)
{
	memset(&test_on_change, 0, sizeof(test_on_change));
}

static int applied_cb(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
		      void *param)
{
	ARG_UNUSED(key);
	ARG_UNUSED(read_cb);
	ARG_UNUSED(cb_arg);
	*(size_t *)param = len + 1; /* 0 = not found */
	return 0;
}

/* Records the call; checks the change is complete (RAM + flash) when the hook runs. */
static void on_change(const struct node_field *f)
{
	char name[24];
	size_t stored = 0;

	test_on_change.calls++;
	strncpy(test_on_change.last_key, f->key, sizeof(test_on_change.last_key) - 1);
	snprintf(name, sizeof(name), "app/%s", f->key);
	(void)settings_load_subtree_direct(name, applied_cb, &stored);
	if (!strcmp(f->key, "hooked")) {
		test_on_change.applied = test_app.hooked == 42 && stored == 2 + 1;
	} else {
		/* hsecret: cleared = gone from RAM and flash */
		test_on_change.applied = test_app.hsecret[0] == '\0' && stored == 0;
	}
}

NODE_FIELDS_DEFINE(app_g60_hooks, "Hooks", NULL,
		   {.key = "hooked",
		    .label = "Hooked",
		    .ptr = &test_app.hooked,
		    .size = sizeof(test_app.hooked),
		    .type = NODE_FT_UINT,
		    .min = 0,
		    .max = 1000,
		    .on_change = on_change},
		   {.key = "hsecret",
		    .label = "Hooked secret",
		    .ptr = test_app.hsecret,
		    .size = sizeof(test_app.hsecret),
		    .type = NODE_FT_SECRET,
		    .on_change = on_change});

struct test_smp_hook test_smp_hook;

void test_smp_hook_reset(void)
{
	memset(&test_smp_hook, 0, sizeof(test_smp_hook));
}

static void smp_hook_changed(const struct node_field *f)
{
	ARG_UNUSED(f);
	test_smp_hook.calls++;
	test_smp_hook.seen = test_app.smp_hook;
}

/*
 * Settings over SMP (ISSUE-0006). "smpsecret" is written by hand: NODE_FIELD_SECRET refuses
 * NODE_FF_SMP_WRITABLE at build time, so only a hand-written descriptor can carry both; the
 * SMP hook must refuse it at run time.
 */
NODE_FIELDS_DEFINE(app_g70_smp, "Smp", NULL,
		   {.key = "smp_hook",
		    .label = "SMP hooked",
		    .ptr = &test_app.smp_hook,
		    .size = sizeof(test_app.smp_hook),
		    .type = NODE_FT_UINT,
		    .flags = NODE_FF_SMP_WRITABLE,
		    .min = 0,
		    .max = 1000,
		    .on_change = smp_hook_changed},
		   {.key = "smpsecret",
		    .label = "SMP secret",
		    .ptr = test_app.smpsecret,
		    .size = sizeof(test_app.smpsecret),
		    .type = NODE_FT_SECRET,
		    .flags = NODE_FF_SMP_WRITABLE});
