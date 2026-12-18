/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* struct node_html: the bounded writer every page and API reply goes through. */

#include <string.h>
#include <zephyr/ztest.h>
#include <node/web.h>

#define GUARD 0x5A

static struct {
	char buf[16];
	unsigned char post[8];
} w;
static struct node_html h;

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(&w, GUARD, sizeof(w));
	node_html_init(&h, w.buf, sizeof(w.buf));
}

static void guard_intact(void)
{
	for (size_t i = 0; i < sizeof(w.post); i++) {
		zassert_equal(w.post[i], GUARD, "wrote past the buffer at +%u", (unsigned int)i);
	}
}

ZTEST(html, test_appends_formatted_text)
{
	node_html_printf(&h, "<p>%s=%d</p>", "a", 7);
	node_html_printf(&h, "%u", 42U);
	zassert_str_equal(w.buf, "<p>a=7</p>42");
	zassert_equal(h.len, 12);
	zassert_false(h.overflow);
}

ZTEST(html, test_escapes_html_specials)
{
	node_html_esc(&h, "a\"<&>'");
	zassert_equal(strncmp(w.buf, "a&quot;&lt;", 11), 0, "got %s", w.buf);
	zassert_true(strlen(w.buf) <= 15, "NUL-terminated inside the buffer");
	zassert_true(h.overflow, "a&quot;&lt;&amp;&gt;&#39; is 25 chars");
	guard_intact();

	char big[64];

	node_html_init(&h, big, sizeof(big));
	node_html_esc(&h, "Tom & \"Jerry\" <b>'x'</b>");
	zassert_str_equal(big, "Tom &amp; &quot;Jerry&quot; &lt;b&gt;&#39;x&#39;&lt;/b&gt;");
	zassert_false(h.overflow);
}

ZTEST(html, test_exactly_full_is_not_overflow)
{
	node_html_printf(&h, "%s", "0123456789abcde"); /* 15 chars + NUL = 16 */
	zassert_str_equal(w.buf, "0123456789abcde");
	zassert_false(h.overflow, "it fitted");
	guard_intact();
}

ZTEST(html, test_overflow_is_flagged_and_bounded)
{
	node_html_printf(&h, "%s", "0123456789");
	node_html_printf(&h, "%s", "abcdefghij");
	zassert_true(h.overflow, "20 chars into 16 bytes");
	zassert_equal(h.len, 15);
	zassert_str_equal(w.buf, "0123456789abcde", "cut, NUL-terminated");
	node_html_printf(&h, "%s", "more");
	node_html_esc(&h, "<<<<");
	zassert_true(h.overflow, "stays set");
	zassert_equal(strlen(w.buf), 15);
	guard_intact();
}

ZTEST_SUITE(html, NULL, NULL, before, NULL, NULL);
