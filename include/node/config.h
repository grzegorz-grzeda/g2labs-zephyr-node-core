/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Field descriptors (ADR-0002) and the settings they are stored in. Every Field is kept under
 * "app/<key>" as ASCII text without a terminating NUL, byte for byte as the Applications wrote
 * it before the module existed (ADR-0003). Module Fields added later (NODE_FF_NODE_KEY) are
 * kept the same way under "node/<key>".
 */

#ifndef NODE_CONFIG_H_
#define NODE_CONFIG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zephyr/sys/iterable_sections.h>
#include <zephyr/sys/util.h>

#ifdef __cplusplus
extern "C" {
#endif

enum node_field_type {
	NODE_FT_STR,    /* char[size], copy; NODE_FF_REQUIRED rejects "" on set */
	NODE_FT_SECRET, /* char[size]; never printed or returned; get reports set/unset */
	NODE_FT_UINT,   /* unsigned integer in uint8/16/32 storage (size = sizeof storage) */
	NODE_FT_INT,    /* signed int16/int32; tenths are INT + NODE_FF_TENTHS */
	NODE_FT_BOOL,   /* bool; stored "0"/"1" */
	NODE_FT_ENUM,   /* uint8 index into choices[]; stored as the choice text */
};

#define NODE_FF_REQUIRED     BIT(0) /* STR/SECRET: empty value rejected on set */
#define NODE_FF_SMP_WRITABLE BIT(1) /* may be written over SMP (ISSUE-0006) */
#define NODE_FF_REBOOT       BIT(2) /* takes effect after a restart */
#define NODE_FF_TENTHS       BIT(3) /* INT shown with one decimal digit; stored raw */
#define NODE_FF_LOAD_IGNORE  BIT(4) /* on load, out of range keeps the default (no clamp) */
#define NODE_FF_NO_FORM      BIT(5) /* not rendered, validated or saved by the Configuration page */
#define NODE_FF_KEEP_EMPTY   BIT(6) /* SECRET: an empty form value keeps the stored one */
#define NODE_FF_NODE_KEY     BIT(7) /* stored under "node/<key>" (ADR-0003) */

struct node_field_ui; /* <node/web.h> */

struct node_field {
	const char *key;   /* settings key under "app/" ("node/" with NODE_FF_NODE_KEY), at most
			    * NODE_FIELD_KEY_MAX chars; unique across both subtrees */
	const char *label; /* UI label */
	const char *hint;  /* optional UI hint */
	void *ptr;         /* storage */
	uint16_t size;     /* sizeof storage */
	uint8_t type;      /* enum node_field_type */
	uint8_t flags;     /* NODE_FF_* */
	int32_t min, max;  /* numbers: inclusive range */
	const char *const *choices; /* ENUM */
	uint8_t n_choices;
	/* Optional extra check on set and load: 0 ok, -EINVAL bad. */
	int (*check)(const struct node_field *f, const char *text);
	/*
	 * Optional: called once after a successful node_config_set()/node_config_clear() of this
	 * Field (value in RAM and in flash), outside the config lock, in the setter's thread. Never on
	 * load or failure. A hook must not set its own Field. The setter may be the HTTP server
	 * thread (Configuration page save, stack CONFIG_HTTP_SERVER_STACK_SIZE: 4096 in the
	 * snippet), the shell or SMP: keep hooks short and light on stack.
	 */
	void (*on_change)(const struct node_field *f);
	/* Optional Configuration page rendering and form conversion (<node/web.h>). */
	const struct node_field_ui *ui;
};

#define NODE_FG_GRID BIT(0) /* the card lays its Fields out in two columns */

struct node_html;

struct node_field_group {
	/* "MQTT", "Firmware", "Time", "Access" or an Application tab; NULL: not on the page */
	const char *tab;
	const char *title; /* card title, may be NULL */
	const struct node_field *fields;
	size_t count;
	uint8_t flags; /* NODE_FG_* */
	/*
	 * Optional card note (NULL: none): writes HTML right after the card's <h2> title, before
	 * the Fields, e.g. zled's "<p>SHT3x found.</p>". Runs while the page renders. Raw HTML: use
	 * node_html_esc() for non-constant text.
	 */
	void (*note)(struct node_html *out);
};

/*
 * Largest string Field storage, NUL included: the load path reads a stored value into a buffer
 * of this size. Settings over SMP refuse longer values ("value too long").
 */
#define NODE_FIELD_STR_MAX 128

/* Longest settings key under "app/". */
#define NODE_FIELD_KEY_MAX 15

/*
 * Compile-time checks used inside the field initialisers below. Each adds 0 to a value or a
 * compile error (negative array size) when its condition is false; they work in static
 * initialisers, where BUILD_ASSERT cannot go. Non-constant arguments fail as well.
 */

/* The key, checked to be at most NODE_FIELD_KEY_MAX chars when it is a string literal. */
#define Z_NODE_KEY(_key) ((_key) + ZERO_OR_COMPILE_ERROR(sizeof(_key) - 1 <= NODE_FIELD_KEY_MAX))

/* sizeof(_buf) of a char array no larger than NODE_FIELD_STR_MAX. */
#define Z_NODE_STR_SIZE(_buf)                                                                      \
	(sizeof(_buf) + IS_ARRAY(_buf) + ZERO_OR_COMPILE_ERROR(sizeof(_buf) <= NODE_FIELD_STR_MAX) + \
	 ZERO_OR_COMPILE_ERROR(sizeof((_buf)[0]) == 1))

/* Largest value of the signed integer type of _var. */
#define Z_NODE_SMAX(_var) ((int64_t)((1ULL << (sizeof(_var) * 8 - 1)) - 1))

/* sizeof(_var) of an integer (not bool, not floating) of 1, 2 or 4 bytes. */
#define Z_NODE_INT_SIZE(_var)                                                                      \
	(sizeof(_var) +                                                                            \
	 ZERO_OR_COMPILE_ERROR(sizeof(_var) == 1 || sizeof(_var) == 2 || sizeof(_var) == 4) +      \
	 ZERO_OR_COMPILE_ERROR((__typeof__(_var))2 == 2 && (__typeof__(_var))0.5 == 0))

/* Unsigned storage; 0 <= min <= max <= the storage maximum and INT32_MAX. */
#define Z_NODE_UINT_SIZE(_var, _min, _max)                                                         \
	(Z_NODE_INT_SIZE(_var) + ZERO_OR_COMPILE_ERROR((__typeof__(_var))-1 > 0) +                 \
	 ZERO_OR_COMPILE_ERROR((int64_t)(_min) >= 0 && (int64_t)(_min) <= (int64_t)(_max)) +       \
	 ZERO_OR_COMPILE_ERROR((int64_t)(_max) <= (int64_t)(__typeof__(_var))-1 &&                 \
			       (int64_t)(_max) <= INT32_MAX))

/* Signed storage; storage minimum <= min <= max <= storage maximum. */
#define Z_NODE_SINT_SIZE(_var, _min, _max)                                                         \
	(Z_NODE_INT_SIZE(_var) + ZERO_OR_COMPILE_ERROR((__typeof__(_var))-1 < 0) +                 \
	 ZERO_OR_COMPILE_ERROR((int64_t)(_min) >= -Z_NODE_SMAX(_var) - 1 &&                        \
			       (int64_t)(_min) <= (int64_t)(_max) &&                                \
			       (int64_t)(_max) <= Z_NODE_SMAX(_var)))

#define NODE_FIELD_STR(_key, _label, _buf, _flags)                                                 \
	{.key = Z_NODE_KEY(_key), .label = (_label), .ptr = (_buf),                                \
	 .size = Z_NODE_STR_SIZE(_buf), .type = NODE_FT_STR, .flags = (_flags)}

/* A SECRET is never writable over SMP: NODE_FF_SMP_WRITABLE in _flags fails the build. */
#define NODE_FIELD_SECRET(_key, _label, _buf, _flags)                                              \
	{.key = Z_NODE_KEY(_key), .label = (_label), .ptr = (_buf),                                \
	 .size = Z_NODE_STR_SIZE(_buf), .type = NODE_FT_SECRET,                                    \
	 .flags = (_flags) + ZERO_OR_COMPILE_ERROR(((_flags) & NODE_FF_SMP_WRITABLE) == 0)}

#define NODE_FIELD_UINT(_key, _label, _var, _min, _max, _flags)                                    \
	{.key = Z_NODE_KEY(_key), .label = (_label), .ptr = &(_var),                               \
	 .size = Z_NODE_UINT_SIZE(_var, _min, _max), .type = NODE_FT_UINT, .flags = (_flags),      \
	 .min = (_min), .max = (_max)}

#define NODE_FIELD_INT(_key, _label, _var, _min, _max, _flags)                                     \
	{.key = Z_NODE_KEY(_key), .label = (_label), .ptr = &(_var),                               \
	 .size = Z_NODE_SINT_SIZE(_var, _min, _max), .type = NODE_FT_INT, .flags = (_flags),       \
	 .min = (_min), .max = (_max)}

#define NODE_FIELD_BOOL(_key, _label, _var, _flags)                                                \
	{.key = Z_NODE_KEY(_key), .label = (_label), .ptr = &(_var),                               \
	 .size = sizeof(_var) + ZERO_OR_COMPILE_ERROR(sizeof(_var) == sizeof(bool)),               \
	 .type = NODE_FT_BOOL, .flags = (_flags), .min = 0, .max = 1}

#define NODE_FIELD_ENUM(_key, _label, _var, _choices, _flags)                                      \
	{.key = Z_NODE_KEY(_key), .label = (_label), .ptr = &(_var),                               \
	 .size = Z_NODE_UINT_SIZE(_var, 0, ARRAY_SIZE(_choices) - 1) +                             \
		 ZERO_OR_COMPILE_ERROR(ARRAY_SIZE(_choices) <= UINT8_MAX),                          \
	 .type = NODE_FT_ENUM,                                                                     \
	 .flags = (_flags), .min = 0, .max = ARRAY_SIZE(_choices) - 1, .choices = (_choices),      \
	 .n_choices = ARRAY_SIZE(_choices)}

/*
 * Defines a group; `_rank` 0 = core, 1 = Application, 2 = core after the Application groups
 * (internal, see NODE_FIELDS_DEFINE). `_flags`: NODE_FG_*.
 */
#define Z_NODE_FIELDS_DEFINE(_rank, _id, _tab, _title, _flags, _note, ...)                        \
	static const struct node_field _CONCAT(_id, _fields)[] = {__VA_ARGS__};                    \
	const STRUCT_SECTION_ITERABLE(node_field_group,                                            \
				      _CONCAT(_CONCAT(node_fg_, _rank), _id)) = {                  \
		.tab = (_tab),                                                                     \
		.title = (_title),                                                                 \
		.fields = _CONCAT(_id, _fields),                                                   \
		.count = ARRAY_SIZE(_CONCAT(_id, _fields)),                                        \
		.flags = (_flags),                                                                 \
		.note = (_note),                                                                   \
	}

/*
 * Registers an Application group of Fields (one card in the UI). The linker sorts groups by
 * name: the core groups come first (the core Access group last), Application groups by `_id`
 * (app_g50_light before app_g60_relays, ...). Keys must be unique across all groups.
 */
#define NODE_FIELDS_DEFINE(_id, _tab, _title, ...)                                                 \
	Z_NODE_FIELDS_DEFINE(1_, _id, _tab, _title, 0, NULL, __VA_ARGS__)

/*
 * NODE_FIELDS_DEFINE_EX with a card note: the page calls _note(out) once per render, right after
 * the card's </h2> and before the grid or the first Field (zled's "<p>SHT3x found.</p>"). It runs
 * in the HTTP server thread: keep it short; writing nothing leaves the card unchanged. Raw HTML:
 * use node_html_esc() for non-constant text.
 */
#define NODE_FIELDS_DEFINE_NOTE(_id, _tab, _title, _flags, _note, ...)                             \
	Z_NODE_FIELDS_DEFINE(1_, _id, _tab, _title, _flags, _note, __VA_ARGS__)

/* NODE_FIELDS_DEFINE with group flags (NODE_FG_GRID: two-column card). */
#define NODE_FIELDS_DEFINE_EX(_id, _tab, _title, _flags, ...)                                      \
	Z_NODE_FIELDS_DEFINE(1_, _id, _tab, _title, _flags, NULL, __VA_ARGS__)

/* Core Fields (defaults from Kconfig, menu NODE). */
struct node_config {
	char host[64];
	uint16_t port;
	char user[32];
	char pass[64];
	char prefix[32];
	char discovery[32];
	char fw_url[128];
	char ntp[64];
	char tz[48];
};

/*
 * Core configuration, loaded from "app/<key>" at settings_load(). Writers: the "app" settings
 * handler (loads are serialised by the settings subsystem's own lock) and node_config_set() /
 * node_config_clear(), serialised by the module's config mutex. That mutex is held around
 * settings_save_one()/settings_delete() and is therefore NEVER taken inside a settings handler
 * (that order would deadlock against settings_load()). So a load racing a set, or any reader,
 * may see a torn value of a string Field; accepted, as every saved change restarts the Node.
 */
extern struct node_config node_cfg;

/*
 * Parses `text` into f->ptr. Numbers are plain decimal ("-" only for INT; a '-' in a UINT is
 * bad syntax), nothing else. strict (set path): bad syntax, check() failure or REQUIRED empty
 * -EINVAL, out of range -ERANGE, too long -E2BIG. !strict (load path): bad syntax or check()
 * failure -EINVAL, too long -E2BIG, out of range clamped (0) or, with NODE_FF_LOAD_IGNORE,
 * -ERANGE. A value that does not fit the storage (f->size) is -ERANGE in both modes.
 * Storage is untouched on every error.
 */
int node_field_parse(const struct node_field *f, const char *text, bool strict);

/*
 * Canonical stored text of a Field into buf: decimal numbers, "0"/"1", the choice text, the
 * string as is. Returns the length, -ENOSPC if buf is too small, -EPERM for a SECRET.
 */
int node_field_format(const struct node_field *f, char *buf, size_t len);

/* The settings subtree of a Field: "node" with NODE_FF_NODE_KEY, else "app". */
const char *node_field_tree(const struct node_field *f);

/* The Field with this key in any group, or NULL. */
const struct node_field *node_field_find(const char *key);

/*
 * Strict parse, then settings_save_one("<tree>/<key>", canonical text without NUL; an empty STR is
 * one NUL byte, ISSUE-0012); storage changes only when the save succeeds. -ENOENT for an unknown
 * key.
 */
int node_config_set(const char *key, const char *text);

/* node_field_format() of the Field: -ENOENT unknown key, -EPERM for a SECRET. */
int node_config_get(const char *key, char *buf, size_t len);

/* STR/SECRET: value not empty; other types: always true. false for an unknown key. */
bool node_config_is_set(const char *key);

/* SECRET only (-EINVAL otherwise): deletes "<tree>/<key>" and zeroes the storage. */
int node_config_clear(const char *key);

#ifdef __cplusplus
}
#endif

#endif /* NODE_CONFIG_H_ */
