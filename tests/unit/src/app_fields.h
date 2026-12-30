/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Application Fields registered by the tests, shaped like zled's and water-meter's
 * (scout map, settings table): they go through the same "app/" handler as the core Fields.
 */

#ifndef TEST_APP_FIELDS_H_
#define TEST_APP_FIELDS_H_

#include <stdbool.h>
#include <stdint.h>
#include <node/config.h>
#include <node/wifi_roam.h>

struct test_app_cfg {
	uint8_t max_bri;     /* UINT 1..100 */
	int16_t t_offset;    /* INT tenths -100..100 */
	bool fx_reverse;     /* BOOL */
	uint8_t led_boot;    /* ENUM off/on/last */
	uint32_t relay1_auto; /* UINT 0..86400 */
	uint32_t lpr;        /* UINT 1..10000000, NODE_FF_LOAD_IGNORE */
	uint8_t led_pin;     /* UINT 0..30 with check: 8 or 22 only */
	int32_t i32;         /* INT -2000000..2000000, int32 storage (group app_g40_extra) */
	uint16_t hooked;     /* UINT 0..1000 with on_change (group app_g60_hooks) */
	char hsecret[16];    /* SECRET with on_change (group app_g60_hooks) */
	uint16_t smp_hook;   /* UINT 0..1000, SMP_WRITABLE, on_change (group app_g70_smp) */
	char smpsecret[16];  /* SECRET hand-flagged SMP_WRITABLE (group app_g70_smp) */
};

extern struct test_app_cfg test_app;

/* node_cfg as it was at boot, before any test touched it. */
extern struct node_config test_boot_cfg;

/* node_roam_cfg at boot (<node/wifi_roam.h>). */
extern struct node_roam_cfg test_boot_roam;

/* Puts test_app back to the defaults below. */
void test_app_defaults(void);

/*
 * Suite isolation: deletes every stored "app/<key>" of every registered Field (plus the
 * test-only unknown keys) and puts node_cfg and test_app back to their boot values.
 */
void test_config_reset(void);

#define TEST_MAX_BRI_DEF     100
#define TEST_T_OFFSET_DEF    0
#define TEST_LED_BOOT_DEF    2 /* "last" */
#define TEST_RELAY1_AUTO_DEF 0
#define TEST_LPR_DEF         100000
#define TEST_LED_PIN_DEF     8
#define TEST_I32_DEF         0
#define TEST_HOOKED_DEF      7
#define TEST_SMP_HOOK_DEF    5

/* on_change calls on the app_g60_hooks Fields since test_on_change_reset(). */
struct test_on_change {
	int calls;
	char last_key[16];
	/* Seen inside the callback: the new value already in RAM and in flash. */
	bool applied;
};
extern struct test_on_change test_on_change;
void test_on_change_reset(void);

/* on_change calls of "smp_hook" (group app_g70_smp) since test_smp_hook_reset(). */
struct test_smp_hook {
	int calls;
	uint16_t seen; /* test_app.smp_hook when the hook ran */
};
extern struct test_smp_hook test_smp_hook;
void test_smp_hook_reset(void);

#endif
