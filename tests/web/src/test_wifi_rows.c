/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* The Wi-Fi networks rows (SPEC-0003 D8, D11): validation and the plan of changes. */

#include <string.h>
#include <zephyr/ztest.h>

#include "node_web.h"
#include "web_fields.h"

static struct form f;
static char msg[96];
static struct node_web_wifi_op ops[2 * NODE_WEB_NETS_MAX];

#define FORM(...)                                                                                  \
	do {                                                                                       \
		static const char *const kv[][2] = {__VA_ARGS__};                                  \
		web_formv(&f, kv, ARRAY_SIZE(kv));                                                 \
	} while (0)

static void ok(void)
{
	zassert_ok(node_web_validate(&f, msg, sizeof(msg)), "msg: %s", msg);
}

static void bad(const char *want)
{
	zassert_equal(node_web_validate(&f, msg, sizeof(msg)), -EINVAL);
	zassert_str_equal(msg, want);
}

static int plan(const char *const *stored, size_t n)
{
	return node_web_wifi_plan(&f, stored, n, ops, ARRAY_SIZE(ops));
}

static void op_is(int i, bool del, const char *ssid, const char *pass)
{
	zassert_equal(ops[i].del, del, "op %d", i);
	zassert_str_equal(ops[i].ssid, ssid, "op %d", i);
	if (!del) {
		zassert_str_equal(ops[i].pass, pass, "op %d", i);
	}
}

ZTEST_SUITE(web_wifi_rows, NULL, NULL, NULL, NULL, NULL);

ZTEST(web_wifi_rows, test_rows_are_checked_with_their_number)
{
	FORM({"wold", "HomeNet"}, {"ssid1", "Attic"}, {"wpass1", "short"});
	bad("Wi-Fi password 2: at least 8 characters");
	FORM({"wold", "HomeNet"}, {"ssid2", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"});
	bad("Wi-Fi network 3: value too long");
	FORM({"wold", "HomeNet"}, {"ssid3", "HomeNet"});
	bad("Wi-Fi network 4: listed twice");
	FORM({"wold", "HomeNet"}, {"ssid1", "Attic"}, {"wpass1", "attic-pass"});
	ok();
}

ZTEST(web_wifi_rows, test_one_network_is_required_in_any_row)
{
	FORM({"ssid", ""}, {"wold", "HomeNet"});
	bad("Wi-Fi network: missing field");
	FORM({"ssid", ""}, {"wold", "HomeNet"}, {"ssid2", "Attic"});
	ok();
}

ZTEST(web_wifi_rows, test_legacy_form_replaces_every_stored_network)
{
	static const char *const stored[] = {"Old", "Other"};

	web_form(&f, "wpass", "new-pass-1");
	zassert_equal(plan(stored, 2), 3);
	op_is(0, true, "Old", NULL);
	op_is(1, true, "Other", NULL);
	op_is(2, false, "HomeNet", "new-pass-1");
}

ZTEST(web_wifi_rows, test_legacy_form_same_network_without_password_changes_nothing)
{
	static const char *const stored[] = {"HomeNet"};

	web_form(&f, NULL, NULL);
	zassert_equal(plan(stored, 1), 0);
}

/* An older form with 2+ Stored networks: the named one keeps its password, the others go. */
ZTEST(web_wifi_rows, test_legacy_form_keeps_the_named_network_password)
{
	static const char *const stored[] = {"Attic", "HomeNet", "Gone"};

	web_form(&f, NULL, NULL);
	zassert_equal(plan(stored, 3), 2);
	op_is(0, true, "Attic", NULL);
	op_is(1, true, "Gone", NULL);
}

/* The page's own form, every row filled, fits the parser with room for a larger Application. */
ZTEST(web_wifi_rows, test_full_form_fits_the_parser)
{
	FORM({"wold", "HomeNet"}, {"ssid1", "A"}, {"wpass1", ""}, {"wold1", "A"},
	     {"ssid2", "B"}, {"wpass2", ""}, {"wold2", "B"}, {"ssid3", "C"}, {"wpass3", ""},
	     {"wold3", "C"});
	zassert_not_null(form_get(&f, "wold3"), "the last pair was cut");
	zassert_true(FORM_MAX_FIELDS - f.n >= 16, "%d of %d pairs", f.n, FORM_MAX_FIELDS);
	ok();
}

ZTEST(web_wifi_rows, test_unchanged_rows_change_nothing)
{
	static const char *const stored[] = {"HomeNet", "Attic"};

	FORM({"wold", "HomeNet"}, {"ssid1", "Attic"}, {"wold1", "Attic"}, {"wpass1", ""});
	zassert_equal(plan(stored, 2), 0);
}

ZTEST(web_wifi_rows, test_add_password_change_rename_and_delete)
{
	static const char *const stored[] = {"HomeNet", "Attic", "Gone"};

	FORM({"wold", "HomeNet"}, {"wpass", "home-pass-2"},     /* new password */
	     {"ssid1", "Loft"}, {"wold1", "Attic"},             /* rename: delete + add */
	     {"ssid2", ""}, {"wold2", "Gone"},                  /* delete */
	     {"ssid3", "Cafe"}, {"wold3", ""});                 /* add, open */
	zassert_equal(plan(stored, 3), 5);
	op_is(0, true, "Attic", NULL);
	op_is(1, true, "Gone", NULL);
	op_is(2, false, "HomeNet", "home-pass-2");
	op_is(3, false, "Loft", "");
	op_is(4, false, "Cafe", "");
}

ZTEST(web_wifi_rows, test_a_row_naming_an_unknown_network_deletes_nothing)
{
	static const char *const stored[] = {"HomeNet"};

	FORM({"wold", "HomeNet"}, {"ssid1", "New"}, {"wold1", "NotStored"},
	     {"wpass1", "new-pass-1"});
	zassert_equal(plan(stored, 1), 1);
	op_is(0, false, "New", "new-pass-1");
}

ZTEST(web_wifi_rows, test_plan_too_small_is_refused)
{
	static const char *const stored[] = {"A", "B"};

	FORM({"ssid", "C"}, {"wold", "A"}, {"ssid1", "D"}, {"wold1", "B"});
	zassert_equal(node_web_wifi_plan(&f, stored, 2, ops, 3), -ENOSPC);
}
