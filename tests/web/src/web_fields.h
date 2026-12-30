/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * One Application tab ("Light", between MQTT and Time) shaped like zled's and water-meter's
 * Fields, plus helpers shared by the Configuration page tests.
 */

#ifndef TEST_WEB_FIELDS_H_
#define TEST_WEB_FIELDS_H_

#include <stdbool.h>
#include <stdint.h>
#include <node/config.h>
#include <node/web.h>

#include "form.h"

struct web_app_cfg {
	uint8_t max_bri;  /* UINT 1..100, hint */
	int16_t t_offset; /* INT tenths -100..100 */
	uint8_t led_boot; /* ENUM off/on/last, no labels */
	bool fx_reverse;  /* BOOL, own render callback (zled's select) */
	uint8_t mode;     /* ENUM off/on with labels Off/On */
	uint32_t lpr;     /* UINT µL 1..10000000, from_form litres -> µL (water-meter) */
	int8_t offset;    /* plain INT -5..5 */
	uint32_t big;     /* UINT 0..INT32_MAX */
	char apikey[33];  /* SECRET without NODE_FF_KEEP_EMPTY: empty form value clears it */
	uint32_t relay1_auto; /* UINT 0..86400, own group with NODE_FG_GRID */
	uint16_t hidden;  /* UINT in a group with tab NULL: not on the page */
	uint16_t th_interval; /* UINT 10..3600, grid card with a note (zled's sensor card) */
	uint8_t note_a;   /* UINT 0..9, plain card with a note */
	uint8_t note_b;   /* UINT 0..9, card whose note writes nothing */
};

extern struct web_app_cfg web_app;

/* web_app and the core Fields the tests touch back to their defaults; secrets cleared. */
void web_reset(void);

/* Sets a Field's RAM value through its descriptor (no flash): the test fails if refused. */
void web_set(const char *key, const char *text);
/* Clears a Field's storage (SECRET: "not set"). */
void web_clear(const char *key);

/* The /api token, admin and MQTT passwords the tests store; never in a rendered page. */
#define SECRET_MQTT  "Mq77-secret!"
#define SECRET_ADMIN "Adm1n-secret"
#define SECRET_TOKEN "0123456789abcdef0123456789abcdef"

/* Times the card note callbacks ran (sensor, plain, empty). */
extern int web_note_calls;

/* Times the fx_reverse render callback ran. */
extern int web_fx_render_calls;

/*
 * A form body from the valid base form with `key` set to `val` (NULL = left out), parsed
 * into `f`. One override; key NULL = the base form as is.
 */
void web_form(struct form *f, const char *key, const char *val);
/* As web_form with two overrides. */
void web_form2(struct form *f, const char *k1, const char *v1, const char *k2, const char *v2);
/* The base form with up to 16 keys replaced (value NULL: left out) or added. */
void web_formv(struct form *f, const char *const (*kv)[2], size_t nkv);

/* Keys of the base form (NULL-terminated). */
extern const char *const web_form_keys[];

#endif
