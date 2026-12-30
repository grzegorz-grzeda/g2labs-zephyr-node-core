/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * node_field_parse / node_field_format / node_field_find: the pure Field seam (ADR-0002).
 * strict = set path (shell, web, SMP); !strict = load path (what is already on flash).
 * Every Field's storage sits between guard bytes, so a write of the wrong size shows up.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/config.h>

#define GUARD 0xA5

static struct {
	uint8_t pre;
	uint8_t v;
	uint8_t post[3];
} u8s;
static struct {
	uint8_t pre[2];
	uint16_t v;
	uint8_t post[2];
} u16s;
static struct {
	uint8_t pre[4];
	uint32_t v;
	uint8_t post[4];
} u32s;
static struct {
	uint8_t pre[2];
	int16_t v;
	uint8_t post[2];
} i16s;
static struct {
	uint8_t pre[4];
	int32_t v;
	uint8_t post[4];
} i32s;
static struct {
	uint8_t pre;
	bool v;
	uint8_t post[3];
} bs;
static struct {
	uint8_t pre;
	uint8_t v;
	uint8_t post[3];
} es;
static struct {
	char v[8];
	uint8_t post[4];
} ss;
static struct {
	char v[16];
	uint8_t post[4];
} sec;

static const char *const boot[] = {"off", "on", "last"};

static const struct node_field f_u8 = NODE_FIELD_UINT("max_bri", "Max", u8s.v, 1, 100, 0);
static const struct node_field f_u16 = NODE_FIELD_UINT("port", "Port", u16s.v, 1, 65535, 0);
static const struct node_field f_u32 = NODE_FIELD_UINT("relay1_auto", "Auto", u32s.v, 0, 86400, 0);
static const struct node_field f_u32_ign =
	NODE_FIELD_UINT("lpr", "Litres per pulse", u32s.v, 1, 10000000, NODE_FF_LOAD_IGNORE);
static const struct node_field f_tenths =
	NODE_FIELD_INT("t_offset", "T offset", i16s.v, -100, 100, NODE_FF_TENTHS);
static const struct node_field f_i32 =
	NODE_FIELD_INT("i32", "Signed 32", i32s.v, -2000000, 2000000, 0);
static const struct node_field f_bool = NODE_FIELD_BOOL("fx_reverse", "Reverse", bs.v, 0);
static const struct node_field f_enum = NODE_FIELD_ENUM("led_boot", "Boot", es.v, boot, 0);
static const struct node_field f_str = NODE_FIELD_STR("user", "User", ss.v, 0);
static const struct node_field f_req = NODE_FIELD_STR("prefix", "Prefix", ss.v, NODE_FF_REQUIRED);
static const struct node_field f_sec = NODE_FIELD_SECRET("pass", "Password", sec.v, 0);

static int reject_bad(const struct node_field *f, const char *text)
{
	ARG_UNUSED(f);
	return strcmp(text, "bad") ? 0 : -EINVAL;
}

static const struct node_field f_checked = {
	.key = "checked",
	.label = "Checked",
	.ptr = ss.v,
	.size = sizeof(ss.v),
	.type = NODE_FT_STR,
	.check = reject_bad,
};

static void reset(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(&u8s, GUARD, sizeof(u8s));
	memset(&u16s, GUARD, sizeof(u16s));
	memset(&u32s, GUARD, sizeof(u32s));
	memset(&i16s, GUARD, sizeof(i16s));
	memset(&i32s, GUARD, sizeof(i32s));
	memset(&bs, GUARD, sizeof(bs));
	memset(&es, GUARD, sizeof(es));
	memset(&ss, GUARD, sizeof(ss));
	memset(&sec, GUARD, sizeof(sec));
	u8s.v = 50;
	u16s.v = 1883;
	u32s.v = 7;
	i16s.v = 3;
	i32s.v = 11;
	bs.v = false;
	es.v = 2;
	strcpy(ss.v, "keep");
	strcpy(sec.v, "old");
}

static bool guards_intact(const void *p, size_t len)
{
	const uint8_t *b = p;

	for (size_t i = 0; i < len; i++) {
		if (b[i] != GUARD) {
			return false;
		}
	}
	return true;
}

#define ASSERT_GUARDS()                                                                            \
	do {                                                                                       \
		zassert_true(u8s.pre == GUARD && guards_intact(u8s.post, sizeof(u8s.post)));       \
		zassert_true(guards_intact(u16s.pre, 2) && guards_intact(u16s.post, 2));           \
		zassert_true(guards_intact(u32s.pre, 4) && guards_intact(u32s.post, 4));           \
		zassert_true(guards_intact(i16s.pre, 2) && guards_intact(i16s.post, 2));           \
		zassert_true(guards_intact(i32s.pre, 4) && guards_intact(i32s.post, 4));           \
		zassert_true(bs.pre == GUARD && guards_intact(bs.post, 3));                        \
		zassert_true(es.pre == GUARD && guards_intact(es.post, 3));                        \
		zassert_true(guards_intact(ss.post, 4) && guards_intact(sec.post, 4));             \
	} while (0)

ZTEST_SUITE(node_field, NULL, NULL, reset, NULL, NULL);

/* --- unsigned numbers --- */

ZTEST(node_field, test_uint_accepts_both_range_ends_and_writes_only_its_storage)
{
	zassert_ok(node_field_parse(&f_u8, "1", true));
	zassert_equal(u8s.v, 1);
	zassert_ok(node_field_parse(&f_u8, "100", true));
	zassert_equal(u8s.v, 100);
	zassert_ok(node_field_parse(&f_u16, "65535", true));
	zassert_equal(u16s.v, 65535);
	zassert_ok(node_field_parse(&f_u32, "86400", true));
	zassert_equal(u32s.v, 86400);
	zassert_ok(node_field_parse(&f_u32, "0", true));
	zassert_equal(u32s.v, 0);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_uint_strict_rejects_out_of_range_and_keeps_value)
{
	zassert_equal(node_field_parse(&f_u8, "0", true), -ERANGE);
	zassert_equal(node_field_parse(&f_u8, "101", true), -ERANGE);
	zassert_equal(u8s.v, 50);
	zassert_equal(node_field_parse(&f_u16, "0", true), -ERANGE);
	zassert_equal(node_field_parse(&f_u16, "65536", true), -ERANGE);
	zassert_equal(node_field_parse(&f_u16, "70000", true), -ERANGE);
	zassert_equal(u16s.v, 1883);
	zassert_equal(node_field_parse(&f_u32, "86401", true), -ERANGE);
	zassert_equal(u32s.v, 7);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_uint_strict_rejects_overflow)
{
	zassert_equal(node_field_parse(&f_u32, "4294967296", true), -ERANGE);
	zassert_equal(node_field_parse(&f_u32, "99999999999999999999999", true), -ERANGE);
	zassert_equal(u32s.v, 7);
	zassert_equal(u16s.v, 1883);
	ASSERT_GUARDS();
}

/* A hand-written descriptor whose max exceeds its uint8 storage: 300 never wraps to 44. */
static const struct node_field f_u8_wide = {
	.key = "wide",
	.label = "Wide",
	.ptr = &u8s.v,
	.size = sizeof(u8s.v),
	.type = NODE_FT_UINT,
	.min = 0,
	.max = 300,
};

ZTEST(node_field, test_uint8_with_max_beyond_storage_rejects_unrepresentable_value)
{
	zassert_equal(node_field_parse(&f_u8_wide, "300", true), -ERANGE);
	zassert_equal(u8s.v, 50);
	zassert_equal(node_field_parse(&f_u8_wide, "300", false), -ERANGE);
	zassert_equal(u8s.v, 50);
	zassert_ok(node_field_parse(&f_u8_wide, "255", true));
	zassert_equal(u8s.v, 255);
	ASSERT_GUARDS();
}

/* A '-' is not part of an unsigned number's syntax: bad syntax, not a range error. */
ZTEST(node_field, test_uint_rejects_minus_sign_as_bad_syntax_in_both_modes)
{
	static const char *const neg[] = {"-1", "-5", "-0"};

	for (size_t i = 0; i < ARRAY_SIZE(neg); i++) {
		zassert_equal(node_field_parse(&f_u16, neg[i], true), -EINVAL, "strict '%s'",
			      neg[i]);
		zassert_equal(node_field_parse(&f_u16, neg[i], false), -EINVAL, "load '%s'",
			      neg[i]);
		zassert_equal(node_field_parse(&f_u32, neg[i], true), -EINVAL, "strict '%s'",
			      neg[i]);
		zassert_equal(node_field_parse(&f_u32, neg[i], false), -EINVAL, "load '%s'",
			      neg[i]);
	}
	zassert_equal(u16s.v, 1883, "load clamped a negative to the minimum");
	zassert_equal(u32s.v, 7, "load clamped a negative to the minimum");
	ASSERT_GUARDS();
}

ZTEST(node_field, test_number_rejects_bad_syntax_in_both_modes)
{
	static const char *const bad[] = {"", "12abc", "abc", " 12", "12 ", "1 2", "0x10", "1.5"};

	for (size_t i = 0; i < ARRAY_SIZE(bad); i++) {
		zassert_equal(node_field_parse(&f_u16, bad[i], true), -EINVAL, "strict '%s'",
			      bad[i]);
		zassert_equal(node_field_parse(&f_u16, bad[i], false), -EINVAL, "load '%s'",
			      bad[i]);
		zassert_equal(node_field_parse(&f_tenths, bad[i], true), -EINVAL, "strict '%s'",
			      bad[i]);
	}
	zassert_equal(u16s.v, 1883);
	zassert_equal(i16s.v, 3);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_load_clamps_out_of_range_number_to_nearest_limit)
{
	/* zled stored these through SMP or the shell without a range check. */
	zassert_ok(node_field_parse(&f_u16, "70000", false));
	zassert_equal(u16s.v, 65535);
	zassert_ok(node_field_parse(&f_u16, "0", false));
	zassert_equal(u16s.v, 1);
	zassert_ok(node_field_parse(&f_u8, "250", false));
	zassert_equal(u8s.v, 100);
	zassert_ok(node_field_parse(&f_u32, "4294967296", false));
	zassert_equal(u32s.v, 86400);
	zassert_ok(node_field_parse(&f_tenths, "-150", false));
	zassert_equal(i16s.v, -100);
	zassert_ok(node_field_parse(&f_tenths, "32767", false));
	zassert_equal(i16s.v, 100);
	ASSERT_GUARDS();
}

/* ISSUE-0009 gap: values beyond the storage type clamp on load too, never wrap or stay. */
ZTEST(node_field, test_load_clamps_value_beyond_uint8_storage_to_max)
{
	zassert_ok(node_field_parse(&f_u8, "300", false)); /* 300 & 0xff = 44 if it wrapped */
	zassert_equal(u8s.v, 100);
	u8s.v = 50;
	zassert_ok(node_field_parse(&f_u8, "256", false));
	zassert_equal(u8s.v, 100);
	u8s.v = 50;
	zassert_ok(node_field_parse(&f_u8, "65636", false));
	zassert_equal(u8s.v, 100);
	u8s.v = 50;
	zassert_ok(node_field_parse(&f_u8, "99999999999999999999", false));
	zassert_equal(u8s.v, 100);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_load_clamps_value_beyond_int16_storage_to_limits)
{
	zassert_ok(node_field_parse(&f_tenths, "40000", false));
	zassert_equal(i16s.v, 100);
	zassert_ok(node_field_parse(&f_tenths, "-40000", false));
	zassert_equal(i16s.v, -100);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_strict_parse_still_rejects_value_beyond_storage)
{
	zassert_equal(node_field_parse(&f_u8, "300", true), -ERANGE);
	zassert_equal(u8s.v, 50, "strict parse leaves the value");
	ASSERT_GUARDS();
}

ZTEST(node_field, test_load_ignore_keeps_default_for_out_of_range)
{
	u32s.v = 100000;
	zassert_equal(node_field_parse(&f_u32_ign, "0", false), -ERANGE);
	zassert_equal(u32s.v, 100000);
	zassert_equal(node_field_parse(&f_u32_ign, "10000001", false), -ERANGE);
	zassert_equal(u32s.v, 100000);
	zassert_ok(node_field_parse(&f_u32_ign, "10000000", false));
	zassert_equal(u32s.v, 10000000);
	ASSERT_GUARDS();
}

/* --- signed numbers, tenths --- */

ZTEST(node_field, test_tenths_are_stored_raw_and_round_trip)
{
	char buf[8];

	zassert_ok(node_field_parse(&f_tenths, "-15", true));
	zassert_equal(i16s.v, -15);
	zassert_equal(node_field_format(&f_tenths, buf, sizeof(buf)), 3);
	zassert_str_equal(buf, "-15");
	zassert_ok(node_field_parse(&f_tenths, "-100", true));
	zassert_equal(i16s.v, -100);
	zassert_ok(node_field_parse(&f_tenths, "100", true));
	zassert_equal(i16s.v, 100);
	zassert_equal(node_field_parse(&f_tenths, "-101", true), -ERANGE);
	zassert_equal(node_field_parse(&f_tenths, "101", true), -ERANGE);
	zassert_equal(node_field_parse(&f_tenths, "-1.5", true), -EINVAL);
	zassert_equal(i16s.v, 100);
	ASSERT_GUARDS();
}

/* int32 storage: the full range of water-meter-like signed values, no int16 truncation. */
ZTEST(node_field, test_int32_field_parses_formats_and_clamps)
{
	char buf[12];

	zassert_ok(node_field_parse(&f_i32, "-2000000", true));
	zassert_equal(i32s.v, -2000000);
	zassert_equal(node_field_format(&f_i32, buf, sizeof(buf)), 8);
	zassert_str_equal(buf, "-2000000");
	zassert_ok(node_field_parse(&f_i32, "1999999", true));
	zassert_equal(i32s.v, 1999999);
	zassert_equal(node_field_format(&f_i32, buf, sizeof(buf)), 7);
	zassert_str_equal(buf, "1999999");
	zassert_ok(node_field_parse(&f_i32, "0", true));
	zassert_equal(i32s.v, 0);

	zassert_equal(node_field_parse(&f_i32, "-2000001", true), -ERANGE);
	zassert_equal(node_field_parse(&f_i32, "2000001", true), -ERANGE);
	zassert_equal(node_field_parse(&f_i32, "-2147483649", true), -ERANGE);
	zassert_equal(i32s.v, 0);

	zassert_ok(node_field_parse(&f_i32, "2147483647", false));
	zassert_equal(i32s.v, 2000000);
	zassert_ok(node_field_parse(&f_i32, "-99999999999", false));
	zassert_equal(i32s.v, -2000000);
	ASSERT_GUARDS();
}

/* --- bool --- */

ZTEST(node_field, test_bool_strict_takes_only_0_or_1)
{
	zassert_ok(node_field_parse(&f_bool, "1", true));
	zassert_true(bs.v);
	zassert_ok(node_field_parse(&f_bool, "0", true));
	zassert_false(bs.v);
	zassert_equal(node_field_parse(&f_bool, "2", true), -EINVAL);
	zassert_equal(node_field_parse(&f_bool, "true", true), -EINVAL);
	zassert_equal(node_field_parse(&f_bool, "", true), -EINVAL);
	zassert_false(bs.v);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_bool_load_reads_zled_text)
{
	zassert_ok(node_field_parse(&f_bool, "1", false));
	zassert_true(bs.v);
	zassert_ok(node_field_parse(&f_bool, "0", false));
	zassert_false(bs.v);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_bool_formats_as_0_or_1)
{
	char buf[4];

	bs.v = true;
	zassert_equal(node_field_format(&f_bool, buf, sizeof(buf)), 1);
	zassert_str_equal(buf, "1");
	bs.v = false;
	zassert_equal(node_field_format(&f_bool, buf, sizeof(buf)), 1);
	zassert_str_equal(buf, "0");
}

/* --- enum --- */

ZTEST(node_field, test_enum_maps_choice_text_to_index)
{
	zassert_ok(node_field_parse(&f_enum, "off", true));
	zassert_equal(es.v, 0);
	zassert_ok(node_field_parse(&f_enum, "on", false));
	zassert_equal(es.v, 1);
	zassert_ok(node_field_parse(&f_enum, "last", true));
	zassert_equal(es.v, 2);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_enum_rejects_unknown_text_in_both_modes)
{
	static const char *const bad[] = {"ON", "lasts", "las", "", "1", " on"};

	for (size_t i = 0; i < ARRAY_SIZE(bad); i++) {
		zassert_equal(node_field_parse(&f_enum, bad[i], true), -EINVAL, "'%s'", bad[i]);
		zassert_equal(node_field_parse(&f_enum, bad[i], false), -EINVAL, "'%s'", bad[i]);
	}
	zassert_equal(es.v, 2);
	ASSERT_GUARDS();
}

ZTEST(node_field, test_enum_formats_as_choice_text)
{
	char buf[8];

	es.v = 0;
	zassert_equal(node_field_format(&f_enum, buf, sizeof(buf)), 3);
	zassert_str_equal(buf, "off");
	es.v = 2;
	zassert_equal(node_field_format(&f_enum, buf, sizeof(buf)), 4);
	zassert_str_equal(buf, "last");
}

/* --- strings --- */

ZTEST(node_field, test_string_fills_buffer_up_to_size_minus_one)
{
	zassert_ok(node_field_parse(&f_str, "1234567", true));
	zassert_str_equal(ss.v, "1234567");
	ASSERT_GUARDS();
}

ZTEST(node_field, test_string_too_long_is_rejected_and_kept_in_both_modes)
{
	zassert_equal(node_field_parse(&f_str, "12345678", true), -E2BIG);
	zassert_str_equal(ss.v, "keep");
	zassert_equal(node_field_parse(&f_str, "12345678", false), -E2BIG);
	zassert_str_equal(ss.v, "keep");
	ASSERT_GUARDS();
}

ZTEST(node_field, test_required_string_rejects_empty_on_set_only)
{
	zassert_equal(node_field_parse(&f_req, "", true), -EINVAL);
	zassert_str_equal(ss.v, "keep");
	zassert_ok(node_field_parse(&f_str, "", true), "optional string may be cleared");
	zassert_str_equal(ss.v, "");
}

ZTEST(node_field, test_check_rejects_in_both_modes_and_keeps_value)
{
	zassert_equal(node_field_parse(&f_checked, "bad", true), -EINVAL);
	zassert_equal(node_field_parse(&f_checked, "bad", false), -EINVAL);
	zassert_str_equal(ss.v, "keep");
	zassert_ok(node_field_parse(&f_checked, "good", true));
	zassert_str_equal(ss.v, "good");
}

ZTEST(node_field, test_string_formats_as_is)
{
	char buf[8];

	zassert_equal(node_field_format(&f_str, buf, sizeof(buf)), 4);
	zassert_str_equal(buf, "keep");
}

ZTEST(node_field, test_format_reports_too_small_buffer)
{
	char buf[5];

	u32s.v = 86400; /* "86400" needs 6 bytes with the NUL */
	zassert_equal(node_field_format(&f_u32, buf, sizeof(buf)), -ENOSPC);
	zassert_equal(node_field_format(&f_str, buf, 4), -ENOSPC); /* "keep" needs 5 */
}

/* --- secrets --- */

ZTEST(node_field, test_secret_is_stored_but_never_formatted)
{
	char buf[32];

	memset(buf, 'X', sizeof(buf));
	zassert_ok(node_field_parse(&f_sec, "s3cr3t-Pass", true));
	zassert_str_equal(sec.v, "s3cr3t-Pass");
	zassert_equal(node_field_format(&f_sec, buf, sizeof(buf)), -EPERM);
	buf[sizeof(buf) - 1] = '\0';
	zassert_is_null(strstr(buf, "s3cr3t"), "secret leaked into the buffer");
	ASSERT_GUARDS();
}

ZTEST(node_field, test_secret_too_long_is_rejected)
{
	zassert_equal(node_field_parse(&f_sec, "0123456789abcdef", true), -E2BIG);
	zassert_str_equal(sec.v, "old");
	ASSERT_GUARDS();
}

/* --- registry --- */

ZTEST(node_field, test_find_returns_core_and_application_fields)
{
	const struct node_field *f = node_field_find("host");

	zassert_not_null(f);
	zassert_str_equal(f->key, "host");
	f = node_field_find("max_bri");
	zassert_not_null(f, "Application Field from NODE_FIELDS_DEFINE");
	zassert_equal(f->type, NODE_FT_UINT);
	zassert_is_null(node_field_find("nosuch"));
	zassert_is_null(node_field_find(""));
	zassert_is_null(node_field_find("hos"), "prefix of a key is not the key");
}

/* The core Field table of ISSUE-0002's design (keys and limits as zled stores them). */
ZTEST(node_field, test_core_fields_have_the_agreed_types_limits_and_flags)
{
	static const struct {
		const char *key;
		uint8_t type;
		uint16_t size;
		uint8_t flags;
	} want[] = {
		{"host", NODE_FT_STR, 64, NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE},
		{"port", NODE_FT_UINT, 2, NODE_FF_SMP_WRITABLE},
		{"user", NODE_FT_STR, 32, NODE_FF_SMP_WRITABLE},
		{"pass", NODE_FT_SECRET, 64, 0},
		{"prefix", NODE_FT_STR, 32, NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE},
		{"discovery", NODE_FT_STR, 32, NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE},
		{"fw_url", NODE_FT_STR, 128, NODE_FF_SMP_WRITABLE},
		{"ntp", NODE_FT_STR, 64, NODE_FF_SMP_WRITABLE},
		{"tz", NODE_FT_STR, 48, NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE},
	};
	const uint8_t mask = NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE;

	for (size_t i = 0; i < ARRAY_SIZE(want); i++) {
		const struct node_field *f = node_field_find(want[i].key);

		zassert_not_null(f, "%s", want[i].key);
		zassert_equal(f->type, want[i].type, "%s", want[i].key);
		zassert_equal(f->size, want[i].size, "%s", want[i].key);
		zassert_equal(f->flags & mask, want[i].flags, "%s flags 0x%x", want[i].key,
			      f->flags);
		zassert_not_null(f->label, "%s", want[i].key);
	}
	const struct node_field *port = node_field_find("port");

	zassert_not_null(port);
	zassert_equal(port->min, 1);
	zassert_equal(port->max, 65535);
	zassert_equal(node_field_find("tz")->check != NULL, true, "tz is checked");
}

ZTEST(node_field, test_core_tz_field_accepts_posix_tz_and_rejects_garbage)
{
	const struct node_field *tz = node_field_find("tz");
	char saved[48];

	zassert_not_null(tz);
	memcpy(saved, tz->ptr, sizeof(saved));
	zassert_equal(node_field_parse(tz, "CET-1x", true), -EINVAL);
	zassert_equal(node_field_parse(tz, "CET-1CEST,M3.5.0", false), -EINVAL);
	zassert_mem_equal(tz->ptr, saved, sizeof(saved));
	zassert_ok(node_field_parse(tz, "UTC0", true));
	zassert_str_equal((const char *)tz->ptr, "UTC0");
	memcpy(tz->ptr, saved, sizeof(saved));
}

/*
 * Groups come in id order: core MQTT, Topics, Roaming, Firmware, Time, then Application groups
 * by id
 * (app_g40_extra registered after app_g50_test in app_fields.c, still listed before it).
 */
ZTEST(node_field, test_groups_list_fields_in_page_order)
{
	static const char *const want[] = {
		"host",      "port",      "user",      "pass",      "prefix",    "discovery",
		"roam",      "roam_rssi", "roam_hyst", "roam_scan", "roam_hold", "fw_url",
		"ntp",       "tz",        "i32",       "max_bri"};
	/* "-": no tab (not on the page) */
	static const char *const want_tab[] = {
		"MQTT", "MQTT", "MQTT",     "MQTT", "MQTT", "MQTT",  "-",    "-",
		"-",    "-",    "-",        "Firmware", "Time", "Time", "Extra", "Light"};
	size_t n = 0;

	STRUCT_SECTION_FOREACH(node_field_group, g) {
		for (size_t i = 0; i < g->count && n < ARRAY_SIZE(want); i++, n++) {
			zassert_str_equal(g->fields[i].key, want[n], "field %zu", n);
			zassert_str_equal(g->tab ? g->tab : "-", want_tab[n], "tab of %s", want[n]);
		}
	}
	zassert_equal(n, ARRAY_SIZE(want), "only %zu fields registered", n);
}

ZTEST(node_field, test_topics_card_holds_prefix_and_discovery)
{
	bool found = false;

	STRUCT_SECTION_FOREACH(node_field_group, g) {
		if (g->title != NULL && !strcmp(g->title, "Topics")) {
			zassert_equal(g->count, 2);
			zassert_str_equal(g->fields[0].key, "prefix");
			zassert_str_equal(g->fields[1].key, "discovery");
			found = true;
		}
	}
	zassert_true(found, "no Topics card");
}
