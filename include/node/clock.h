/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Wall clock (CONFIG_NODE_CLOCK): SNTP into the realtime clock (UTC), local time from the
 * "tz" Field (POSIX TZ string). Unknown after every boot until the first sync.
 */

#ifndef NODE_CLOCK_H_
#define NODE_CLOCK_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct node_clock_local {
	int year, month, day, hour, min, sec;
	int wday;       /* 0 = Sunday */
	int32_t offset; /* seconds east of UTC, daylight saving included */
	char zone[8];   /* "CET", "CEST" */
};

int node_clock_now(int64_t *t);       /* Unix time; -EAGAIN until the first sync */
int node_clock_synced_at(int64_t *t); /* when the last sync was; -EAGAIN before */
int node_clock_local(int64_t t, struct node_clock_local *out);
int node_clock_format(char *buf, size_t size, int64_t t); /* "2026-12-08 14:03:05 CET" */
int node_clock_iso(char *buf, size_t size, int64_t t);    /* "2026-12-08T14:03:05+01:00" */
bool node_clock_tz_valid(const char *s);
void node_clock_sync_now(void);
int node_clock_set_server(const char *host); /* "" = DHCP's only; stored */
int node_clock_set_tz(const char *tz);       /* -EINVAL unless a POSIX TZ string; stored */

#ifdef __cplusplus
}
#endif

#endif /* NODE_CLOCK_H_ */
