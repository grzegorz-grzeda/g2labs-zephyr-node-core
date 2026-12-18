/* SPDX-License-Identifier: Apache-2.0 */
/*
 * The bounded HTML writer (struct node_html, <node/web.h>): every page and API reply goes through
 * it. Built with CONFIG_NODE, so Application code using it links without the Configuration page.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <node/web.h>

#include "node_web.h"

void node_html_init(struct node_html *h, char *buf, size_t size)
{
	h->buf = buf;
	h->size = size;
	h->len = 0;
	h->overflow = false;
	if (size) {
		buf[0] = '\0';
	}
}

void node_html_put(struct node_html *h, const char *s, size_t n)
{
	size_t room;

	if (h->size == 0) {
		h->overflow = h->overflow || n > 0;
		return;
	}
	room = h->size - 1 - h->len;
	if (n > room) {
		n = room;
		h->overflow = true;
	}
	memcpy(h->buf + h->len, s, n);
	h->len += n;
	h->buf[h->len] = '\0';
}

void node_html_printf(struct node_html *h, const char *fmt, ...)
{
	va_list ap;
	size_t room;
	int n;

	if (h->size == 0) {
		h->overflow = true;
		return;
	}
	room = h->size - h->len;
	va_start(ap, fmt);
	n = vsnprintf(h->buf + h->len, room, fmt, ap);
	va_end(ap);
	if (n < 0) {
		h->buf[h->len] = '\0';
		h->overflow = true;
	} else if ((size_t)n >= room) {
		h->len = h->size - 1;
		h->overflow = true;
	} else {
		h->len += (size_t)n;
	}
}

void node_html_esc(struct node_html *h, const char *s)
{
	static const char specials[] = "&<>\"'";

	while (*s) {
		size_t n = strcspn(s, specials);

		node_html_put(h, s, n);
		s += n;
		if (!*s) {
			break;
		}
		switch (*s) {
		case '&':
			node_html_put(h, "&amp;", sizeof("&amp;") - 1);
			break;
		case '<':
			node_html_put(h, "&lt;", sizeof("&lt;") - 1);
			break;
		case '>':
			node_html_put(h, "&gt;", sizeof("&gt;") - 1);
			break;
		case '"':
			node_html_put(h, "&quot;", sizeof("&quot;") - 1);
			break;
		default:
			node_html_put(h, "&#39;", sizeof("&#39;") - 1);
			break;
		}
		s++;
	}
}

