/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * FOTA over HTTP (zled fota.c): download a signed image into slot 1, mark it for a test boot and
 * restart. MCUboot checks the signature and swaps; node_health.c confirms the new image once it
 * works (broker connection with MQTT, Wi-Fi up without), or MCUboot reverts after 5 min.
 *
 * Started by node_fota_start(): the Firmware tab's "Update now", `node fota [url]` in the shell
 * or MQTT (Home Assistant's Install, ISSUE-0007). The default URL is the fw_url Field: plain
 * HTTP on the LAN (Home Assistant serves /config/www as /local/), so no TLS or CA certificates.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/dfu/flash_img.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/http/client.h>
#include <zephyr/net/socket.h>
#include <zephyr/shell/shell.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/task_wdt/task_wdt.h>
#include <node/config.h>
#include <node/fota.h>
#include <node/health.h>
#include <node/node.h>
#include <node/web.h>

#if !__has_include(<zephyr/app_version.h>)
#error "HTTP FOTA needs the Application's VERSION file (zephyr/app_version.h)"
#endif
#include <zephyr/app_version.h>

#include "fota_image.h"
#include "node_fota_state.h"
#include "node_internal.h"

LOG_MODULE_DECLARE(node, CONFIG_NODE_LOG_LEVEL);

#define TIMEOUT_MS 180000 /* the whole request: a stalled or endless download fails */
#define WDT_MS     60000

static K_SEM_DEFINE(go, 0, 1);
static K_MUTEX_DEFINE(state_lock);
static struct node_fota_state state;
static char url[sizeof(node_cfg.fw_url) + 1]; /* +1: fota_parse_url inserts a NUL */
static struct flash_img_context img;
static uint8_t recv_buf[1024];
static int wdt_ch = -1;

struct dl {
	size_t total, done;
	int last_pct;
	int err;
	uint8_t hdr[FOTA_IMG_HDR_LEN];
	size_t hdr_len;
	uint64_t tlv_off; /* TLV info header: after header, image and protected TLVs */
	uint8_t tlv[4];   /* its magic and total size */
	size_t tlv_len;
	char why[NODE_FOTA_ERR_MAX];
};

/* MCUboot TLV info header magic (unprotected TLV area). */
#define TLV_INFO_MAGIC 0x6907

/* Bytes the image says it has (header + image + TLVs); 0 before the header is in. */
static uint64_t img_total(const struct dl *d)
{
	if (d->hdr_len < FOTA_IMG_HDR_LEN) {
		return 0;
	}
	if (d->tlv_len == sizeof(d->tlv) && sys_get_le16(d->tlv) == TLV_INFO_MAGIC) {
		return d->tlv_off + (uint64_t)sys_get_le16(&d->tlv[2]);
	}
	return d->tlv_off + sizeof(d->tlv); /* the TLV info header at least */
}

/* Keeps the 4 TLV info header bytes as they stream past. */
static void catch_tlv(struct dl *d, const uint8_t *p, size_t len)
{
	for (size_t i = 0; i < len && d->hdr_len == FOTA_IMG_HDR_LEN; i++) {
		uint64_t at = (uint64_t)d->done + i;

		if (at >= d->tlv_off && at < d->tlv_off + sizeof(d->tlv)) {
			d->tlv[(size_t)(at - d->tlv_off)] = p[i];
			d->tlv_len++;
		}
	}
}

static void progress(int pct)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	node_fota_state_progress(&state, pct);
	k_mutex_unlock(&state_lock);
}

static int check_header(struct dl *d)
{
	uint32_t ver;
	int rc = fota_check_header(
		d->hdr, FOTA_VERSION(APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_PATCHLEVEL), &ver);

	if (rc == -EINVAL) {
		LOG_ERR("not an MCUboot image");
		snprintf(d->why, sizeof(d->why), "not an MCUboot image");
		return rc;
	}
	LOG_INF("image version %u.%u.%u", ver >> 24, (ver >> 16) & 0xff, ver & 0xffff);
	if (rc == -EPERM) {
		LOG_ERR("older than the running %s: no downgrades", APP_VERSION_STRING);
		snprintf(d->why, sizeof(d->why), "image %u.%u.%u is older than %s", ver >> 24,
			 (ver >> 16) & 0xff, ver & 0xffff, APP_VERSION_STRING);
	}
	return rc;
}

static int on_response(struct http_response *rsp, enum http_final_call final, void *user)
{
	struct dl *d = user;

	ARG_UNUSED(final);
	task_wdt_feed(wdt_ch);
	if (rsp->http_status_code && rsp->http_status_code != 200) {
		LOG_ERR("HTTP %u", rsp->http_status_code);
		snprintf(d->why, sizeof(d->why), "HTTP %u", rsp->http_status_code);
		d->err = -EIO;
		return -EIO;
	}
	if (!d->total && rsp->content_length) {
		d->total = rsp->content_length;
		LOG_INF("downloading %zu bytes", d->total);
	}
	if (rsp->body_frag_start && rsp->body_frag_len && d->hdr_len < FOTA_IMG_HDR_LEN) {
		size_t n = MIN(FOTA_IMG_HDR_LEN - d->hdr_len, rsp->body_frag_len);

		memcpy(&d->hdr[d->hdr_len], rsp->body_frag_start, n);
		d->hdr_len += n;
		if (d->hdr_len == FOTA_IMG_HDR_LEN) {
			d->err = check_header(d);
			if (d->err) {
				return d->err;
			}
			/* header size (u16 @8), protected TLVs (u16 @10), image (u32 @12) */
			uint64_t hdr_size = sys_get_le16(&d->hdr[8]);

			d->tlv_off = hdr_size + sys_get_le16(&d->hdr[10]) +
				     (uint64_t)sys_get_le32(&d->hdr[12]);
			/* Header + image + TLV info header must fit slot 1. */
			if (hdr_size < FOTA_IMG_HDR_LEN ||
			    d->tlv_off + sizeof(d->tlv) > img.flash_area->fa_size) {
				LOG_ERR("image header invalid: %llu bytes for a %zu-byte slot",
					(unsigned long long)(d->tlv_off + sizeof(d->tlv)),
					(size_t)img.flash_area->fa_size);
				snprintf(d->why, sizeof(d->why), "image header invalid");
				d->err = -EINVAL;
				return d->err;
			}
		}
	}
	if (rsp->body_frag_start && rsp->body_frag_len) {
		int rc = flash_img_buffered_write(&img, rsp->body_frag_start, rsp->body_frag_len,
						  false);

		if (rc) {
			LOG_ERR("flash write: %d", rc);
			snprintf(d->why, sizeof(d->why), "flash write failed (%d)", rc);
			d->err = rc;
			return rc;
		}
		catch_tlv(d, rsp->body_frag_start, rsp->body_frag_len);
		d->done += rsp->body_frag_len;
	}

	int pct = d->total ? (int)(d->done * 100 / d->total) : 0;

	if (pct >= d->last_pct + 5) {
		d->last_pct = pct;
		progress(pct);
		node_mqtt_fota_progress(pct);
	}
	return 0;
}

static int download(struct dl *d)
{
	char *host, *port, *path;
	struct zsock_addrinfo hints = {.ai_family = NET_AF_INET, .ai_socktype = NET_SOCK_STREAM};
	struct zsock_addrinfo *res;
	int sock = -1, rc;

	rc = fota_parse_url(url, &host, &port, &path);
	if (rc) {
		LOG_ERR("bad URL (http://host[:port]/path)");
		snprintf(d->why, sizeof(d->why), "bad image URL");
		return rc;
	}
	rc = zsock_getaddrinfo(host, port, &hints, &res);
	if (rc) {
		LOG_ERR("can't resolve %s: %d", host, rc);
		snprintf(d->why, sizeof(d->why), "cannot resolve the host");
		return -EHOSTUNREACH;
	}
	sock = zsock_socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	rc = sock < 0 ? -errno : zsock_connect(sock, res->ai_addr, res->ai_addrlen);
	if (rc < 0 && sock >= 0) {
		rc = -errno;
	}
	zsock_freeaddrinfo(res);
	if (rc < 0) {
		LOG_ERR("connect %s:%s: %d", host, port, rc);
		snprintf(d->why, sizeof(d->why), "cannot connect (%d)", rc);
		goto out;
	}
	rc = flash_img_init(&img);
	if (rc) {
		LOG_ERR("slot 1: %d", rc);
		snprintf(d->why, sizeof(d->why), "slot 1 not usable (%d)", rc);
		goto out;
	}

	struct http_request req = {
		.method = HTTP_GET,
		.url = path,
		.host = host,
		.protocol = "HTTP/1.1",
		.response = on_response,
		.recv_buf = recv_buf,
		.recv_buf_len = sizeof(recv_buf),
	};

	LOG_INF("GET http://%s:%s%s", host, port, path);
	rc = http_client_req(sock, &req, TIMEOUT_MS, d);
	if (rc >= 0 && d->err) {
		rc = d->err;
	}
	if (rc >= 0) {
		const char *why = NULL;

		/* img_total <= slot 1 size (checked with the header): fits size_t */
		size_t total = (size_t)img_total(d);

		if (node_fota_finish_check(d->hdr_len, d->done, d->total, total, &why)) {
			LOG_ERR("%s: %zu bytes (Content-Length %zu, image %zu)", why, d->done,
				d->total, total);
			snprintf(d->why, sizeof(d->why), "%s", why);
			rc = -EIO;
		}
	}
	rc = rc < 0 ? rc : flash_img_buffered_write(&img, NULL, 0, true);
	if (rc == 0) {
		LOG_INF("downloaded %zu bytes", d->done);
	}
out:
	if (sock >= 0) {
		zsock_close(sock);
	}
	return rc < 0 ? rc : 0;
}

static void fota_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
	wdt_ch = node_wdt_add(WDT_MS, "fota");
	for (;;) {
		static struct dl d;

		task_wdt_feed(wdt_ch);
		if (k_sem_take(&go, K_SECONDS(30))) {
			continue;
		}
		node_mqtt_fota_progress(0);
		d = (struct dl){0};
		int rc = download(&d);

		if (rc == 0) {
			rc = boot_request_upgrade(BOOT_UPGRADE_TEST);
			if (rc) {
				snprintf(d.why, sizeof(d.why), "marking the image failed (%d)", rc);
			}
		}
		if (rc == 0) {
			k_mutex_lock(&state_lock, K_FOREVER);
			node_fota_state_done(&state);
			k_mutex_unlock(&state_lock);
			node_mqtt_fota_progress(100);
			node_reboot("new image downloaded"); /* MQTT sends 100 %, then offline */
		}
		LOG_ERR("FOTA failed: %d", rc);
		if (!d.why[0]) {
			snprintf(d.why, sizeof(d.why), "error %d", rc);
		}
		k_mutex_lock(&state_lock, K_FOREVER);
		node_fota_state_fail(&state, d.why);
		k_mutex_unlock(&state_lock);
		node_mqtt_fota_progress(-1);
	}
}

K_THREAD_DEFINE(node_fota_tid, 3072, fota_thread, NULL, NULL, NULL, 8, 0, 0);

int node_fota_start(const char *url_or_null)
{
	char from[sizeof(node_cfg.fw_url)];
	const char *err = NULL;
	int rc;

	if (url_or_null != NULL && url_or_null[0] != '\0') {
		from[0] = '\0';
		if (node_fota_url_check(url_or_null, &err) == 0) {
			strcpy(from, url_or_null); /* fits: checked against the Field size */
		}
	} else {
		if (node_config_get("fw_url", from, sizeof(from)) < 0) {
			from[0] = '\0';
		}
		(void)node_fota_url_check(from, &err);
	}

	k_mutex_lock(&state_lock, K_FOREVER);
	rc = node_fota_state_start(&state);
	if (rc == 0 && err != NULL) {
		/* The run ends before it starts; the status says why. */
		node_fota_state_fail(&state, err);
		rc = -EINVAL;
	} else if (rc == 0) {
		strcpy(url, from);
	}
	k_mutex_unlock(&state_lock);
	if (rc == -EINVAL) {
		LOG_WRN("FOTA not started: %s", err);
	} else if (rc == 0) {
		k_sem_give(&go);
	}
	return rc;
}

int node_fota_status(struct node_fota_status *out)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	node_fota_state_get(&state, out);
	k_mutex_unlock(&state_lock);
	return 0;
}

bool node_fota_smp_begin(void)
{
	bool ok;

	k_mutex_lock(&state_lock, K_FOREVER);
	ok = node_fota_state_smp_allowed(&state);
	if (ok) {
		node_fota_state_smp(&state, true);
	}
	k_mutex_unlock(&state_lock);
	return ok;
}

void node_fota_smp_end(void)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	node_fota_state_smp(&state, false);
	k_mutex_unlock(&state_lock);
}

/* Firmware tab, "Update now": back to the page (303), which shows the run's state. */
static int fota_action(void)
{
	(void)node_fota_start(NULL);
	return 303;
}

NODE_WEB_ACTION_DEFINE(node_fota_act, "fota", fota_action);

#if defined(CONFIG_NODE_SHELL)
static const char *phase_name(enum node_fota_phase p)
{
	switch (p) {
	case NODE_FOTA_DOWNLOADING:
		return "downloading";
	case NODE_FOTA_FAILED:
		return "failed";
	case NODE_FOTA_DONE:
		return "done, restarting";
	case NODE_FOTA_SMP_UPLOAD:
		return "SMP upload";
	default:
		return "idle";
	}
}

/* node fota [http://...] | node fota url [new default URL] */
static int cmd_fota(const struct shell *sh, size_t argc, char **argv)
{
	struct node_fota_status st;
	char cur[sizeof(node_cfg.fw_url)];
	const char *err;
	int rc;

	if (argc >= 2 && !strcmp(argv[1], "url")) {
		if (argc == 3) {
			if (node_fota_url_check(argv[2], &err) != 0) {
				shell_error(sh, "%s", err);
				return -EINVAL;
			}
			rc = node_config_set("fw_url", argv[2]);
			if (rc) {
				shell_error(sh, "failed: %d", rc);
				return rc;
			}
		}
		if (node_config_get("fw_url", cur, sizeof(cur)) < 0) {
			cur[0] = '\0';
		}
		shell_print(sh, "%s", cur);
		return 0;
	}
	if (argc == 3) {
		shell_error(sh, "use: node fota [url] | node fota url [url]");
		return -EINVAL;
	}
	rc = node_fota_start(argc == 2 ? argv[1] : NULL);
	node_fota_status(&st);
	if (rc == -EBUSY) {
		shell_error(sh, "busy: %s, %u %%", phase_name(st.state), (unsigned int)st.pct);
		return rc;
	}
	if (rc) {
		shell_error(sh, "%s", st.err);
		return rc;
	}
	shell_print(sh, "started; watch the log");
	return 0;
}

SHELL_SUBCMD_ADD((node), fota, NULL, "HTTP update: fota [http://...] | fota url [new default URL]",
		 cmd_fota, 1, 2);
#endif
