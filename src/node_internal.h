/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Module-internal seams between the core parts. Not for Applications. */

#ifndef NODE_INTERNAL_H_
#define NODE_INTERNAL_H_

#include <stdbool.h>
#include <zephyr/toolchain.h>

/* MQTT (weak no-ops without CONFIG_NODE_MQTT; node_mqtt.c). Never block: flag and wake. */
void node_mqtt_going_down(void);
void node_mqtt_clock_changed(void); /* first sync or new zone: republish diagnostics */
void node_mqtt_fota_progress(int pct);
#if defined(CONFIG_NODE_MQTT)
/* Starts the MQTT thread (node_start(), after settings are loaded). */
int node_mqtt_start(void);
#endif

/*
 * HTTP pull vs SMP upload (node_fota.c, CONFIG_NODE_FOTA_HTTP): one writer of slot 1 at a time.
 * begin: false while a pull runs, else the SMP upload is marked running. end: it stopped.
 */
bool node_fota_smp_begin(void);
void node_fota_smp_end(void);

/* node_reboot() with node_reboot_prepare_ex(why, app_hook). */
FUNC_NORETURN void node_reboot_ex(const char *why, bool app_hook);

/* Forgets the stored reboot reason (node_init, after logging it). */
void node_reboot_reason_clear(void);

/* Kernel-bound parts started by node_init()/node_start(). */
int node_diag_init(void);
const char *node_diag_reset_cause(void);
int node_health_init(void);
/* Name of the task watchdog channel that caused the last reset (once), or NULL. */
const char *node_health_wdt_task(void);
/* The running image works: confirm it (MQTT calls this after its first connection). */
void node_health_image_ok(void);
int node_clock_init(void);
/* on_change of the core "tz" and "ntp" Fields: apply the zone / sync again. */
struct node_field;
void node_clock_tz_changed(const struct node_field *f);
void node_clock_ntp_changed(const struct node_field *f);
int node_button_init(void);
/* Configuration page (node_web_page.c, node_web.c): the tz Field's page UI. */
struct node_field_ui;
extern const struct node_field_ui node_web_tz_ui;
/*
 * Copies a SECRET Field's value into buf under the config lock (the HTTP server reads the admin
 * password and the API token while a save may write them). Length, -ENOENT unknown key,
 * -EINVAL not a SECRET, -ENOSPC buf too small (buf ""). The caller zeroizes buf after use.
 */
int node_config_secret_copy(const char *key, char *buf, size_t len);
/*
 * User message for a failed node_config_set() of Field f with result rc (SMP log, shell):
 * e.g. "not 1-65535", "not a POSIX TZ string", "value too long", "required". Returns buf when
 * the message has numbers or choices in it (cut to len), else a constant string. The
 * Configuration page uses it only for "value too long" and the time zone; its other wording is
 * its own (tests/web).
 */
#define NODE_CONFIG_ERRMSG_MAX 64
const char *node_config_errmsg_buf(const struct node_field *f, int rc, char *buf, size_t len);
#if defined(CONFIG_ZTEST)
/* node_config_errmsg_buf() into one static buffer: unit tests only, not thread-safe. */
const char *node_config_errmsg(const struct node_field *f, int rc);
#endif
/* The range of a number Field as the page and the messages name it: "1-65535", "-10.0 to 10.0". */
void node_field_range(const struct node_field *f, char *buf, size_t len);
/* Tenths as text with one decimal digit: -105 -> "-10.5". */
void node_tenths_fmt(char *buf, size_t size, int32_t v);
int node_web_start(void);
void node_wifi_start(void);

#if defined(CONFIG_NODE_WIFI)
#include <zephyr/kernel.h>
#include <node/wifi_roam.h>

/* One network of the last scan (node_wifi.c, SPEC-0003). */
struct node_wifi_seen {
	char ssid[NODE_ROAM_SSID_MAX + 1];
	uint8_t bssid[NODE_ROAM_BSSID_LEN];
	int8_t rssi;
	uint8_t channel;
	bool secured;
};

/* Starts a scan (0), or joins the running one. The page polls node_wifi_scan_busy(). */
int node_wifi_scan_request(void);
bool node_wifi_scan_busy(void);
/* Copies the last scan's networks, strongest first; returns how many. */
int node_wifi_scan_results(struct node_wifi_seen *out, size_t max);
/* Scans and waits for the result (Setup mode, before the AP comes up). */
int node_wifi_prescan(k_timeout_t timeout);
int node_wifi_stored_count(void);
/* After a network was added: with 2+ stored, Roaming starts from the current link. */
void node_wifi_networks_changed(void);
/* Deletes a Stored network; if the link uses it, disconnects and selects again. */
int node_wifi_forget(const char *ssid);
/* A copy of the Candidate table; *roaming: the link follows the Roaming path. */
void node_wifi_roam_snapshot(struct node_roam *out, bool *roaming);
#endif
int node_provision_start(void);
bool node_provision_active(void);

#endif /* NODE_INTERNAL_H_ */
