# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.3.0] - 2026-12-30

The code of 0.3.0-rc.1 plus the MQTT reconnect fix, released at the owner's request. Checked on a board with one Stored network only (iot-06, zled 1.1.0-rc.2): it boots, connects, and the image is confirmed. Roaming with 2 or more networks, the Setup mode scan and the MQTT fix have not been checked on a board yet (ISSUE-0016 stays open).

### Added

- Up to 4 Wi-Fi networks, with roaming to the strongest by signal (SPEC-0003, ADR-0004). They are edited on the configuration page, which also has a scan list and Roaming settings under `node/`. Diagnostics add `"bssid"` and `"networks"`. Full list: 0.3.0-rc.1 below.

### Fixed

- MQTT reconnects after a lost network-up event. Its state came only from `NET_EVENT_L4_*`, and the net_mgmt event queue (5 events) can drop one, so after a short Wi-Fi drop the client could wait offline with the link up (iot-11, 2026-12-30: no attempt for 3 h). The offline wait now checks the station's IPv4 address every 60 s. A session also ends after 2 PINGREQs without a PINGRESP: Zephyr only counts them.

## [0.3.0-rc.1] - 2026-12-30

Pre-release for the on-device roaming check (ISSUE-0016): roaming, the networks card and Setup mode scan are not yet checked on a board.

### Added

- Roaming decisions (ISSUE-0013): `<node/wifi_roam.h>` with the Candidate table (RAM telemetry: last and smoothed RSSI, last seen, failed connects, switches), strongest-Candidate choice with fallback, the switch rule of ADR-0004 and the failed-switch block; Fields `roam`, `roam_rssi`, `roam_hyst`, `roam_scan`, `roam_hold` under `node/` (smp-writable) with Kconfig defaults (`CONFIG_NODE_WIFI_ROAM*`, `CONFIG_NODE_WIFI_CANDIDATES_MAX`).
- Wi-Fi with 2+ Stored networks (ISSUE-0014): each attempt scans and connects by SSID + BSSID to the strongest Candidate, then the next; Background scans while connected (300 s, 60 s while weak) and switches per ADR-0004; one log line per switch. 0 or 1 network keeps the old path with no scans. The `node-core` snippet allows 4 Stored networks (`CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES=4`). Setup mode scans once before its AP comes up. Diagnostics JSON adds `"bssid"` and `"networks"` after `"channel"`; `NODE_DIAG_JSON_MAX` is 704.
- Review fixes: a scan whose `SCAN_DONE` the net_mgmt queue dropped ends after 10 s, so roaming does not stall. The form parser takes 64 pairs (was 40): with 4 Wi-Fi rows a zled page could not be saved. An older one-network form keeps the stored password of the network it names. `scripts/smp_setting.py` takes `node/<key>`.
- Configuration page (ISSUE-0015): up to 4 Wi-Fi networks on the Wi-Fi tab (row 0 keeps `ssid`/`wpass`; a form without `wold` still replaces every network). Each network shows connected / visible / not visible with its signal. The SSID fields offer the visible networks. A "Visible networks" card with a Scan button. The roaming Fields are on the Wi-Fi tab, and the Status tab has an "Access points" table. `CONFIG_NODE_WEB_PAGE_MAX` default 24576 (was 16384).
- `NODE_FF_NODE_KEY` and `node_field_tree()`: a Field stored under `node/<key>`; settings over SMP accept such a Field only as `node/<key>`.
- Design docs: SPEC-0003 (multiple Wi-Fi networks with signal-based roaming), ADR-0004 (the Node picks and switches its network by signal), ISSUE-0013 to ISSUE-0016.

## [0.1.1] - 2026-12-20

### Fixed

- An empty optional string setting (e.g. `ntp`, `user`, `fw_url`) keeps "" after a restart: stored as one NUL byte instead of 0 bytes, which NVS treats as a delete. zled 0.20.x reads it as ""; module v0.1.0 (zled 0.21.0) keeps the default and logs "stored value not text" (ISSUE-0012).

## [0.1.0] - 2026-12-19

### Added

- Design docs: SPEC-0001 (extract the Node core from zled), SPEC-0002 (authenticated SMP, draft), ADR-0001 to ADR-0003, architecture overview, ISSUE-0001 to ISSUE-0011.
- Module skeleton: `zephyr/module.yml`, `Kconfig` menu `NODE`, `node_version()`, `samples/minimal` (ESP32-C6, MCUboot via sysbuild), unit tests on `native_sim`, GitHub Actions CI (ISSUE-0001).
- Settings from Field descriptors: `node/config.h` (`NODE_FIELD_*`, `NODE_FIELDS_DEFINE`, compile-time checks of storage, limits and key length), the only `app/` settings handler (zled-compatible bytes, ADR-0003), core fields for MQTT, Firmware and Time with Kconfig defaults, `node config list|get|set|clear` shell (secrets never printed, not settable from the shell), `node_device_id()` and the host and uid prefixes (ISSUE-0002).
- `form` and POSIX TZ code moved in from zled, with their unit tests and the glibc TZ vector check in CI (ISSUE-0002).
- Wi-Fi auto-connect with retry, Setup mode AP `<host prefix>-<last 6 Device ID chars>` with DHCP and catch-all DNS, mDNS host `<host prefix>-<Device ID>` set by `node_init()`, SNTP clock with POSIX `tz`, task watchdog with the starving task as reset cause, diagnostics JSON with the Application and module versions appended (`"app"`, `"node"`), BOOT button (short press to the Application, 10 s hold = Factory reset), `node_init()`/`node_start()`/`node_reboot()` and weak Application hooks (ISSUE-0003).
- Zephyr snippet `node-core` with the core's Kconfig options (incl. `BUILD_OUTPUT_META` for the SBOM); `samples/minimal` uses it (ISSUE-0003).
- Field `on_change` hook, called after a successful `node_config_set()`/`node_config_clear()` (never on load); `tz` applies the new zone at once, `ntp` triggers a sync (ISSUE-0003).
- Factory reset skips `node_app_pre_reboot()` (`node_reboot_prepare_ex()`): the Application must not write settings back into the erased partition (ISSUE-0003).

- Configuration page (ISSUE-0004): the module owns the HTTP service with `/`, `/save`, `/alive`; tabs Status, Wi-Fi, MQTT, Application tabs, Time, Firmware, Access rendered from Field descriptors (zled markup); Basic admin auth with back-off, CSRF and same-origin checks; API token (make, show once, revoke); `NODE_API_DEFINE`, `NODE_WEB_ACTION_DEFINE`, `NODE_FIELDS_DEFINE_EX` (grid cards), `node_app_web_status()`; `node web` shell; `scripts/web_form.py` (also handles `<option value=...>`).
- FOTA (ISSUE-0005): HTTP pull from the `fw_url` Field (`node_fota_start()`/`node_fota_status()`, `node fota [url]`, `node fota url <url>`, the Firmware tab's "Update now" with the last run's state), SMP over UDP 1337 owned by `CONFIG_NODE_FOTA_SMP` (selects MCUmgr; img and os groups, `os reset` hook, uploads refused while an HTTP pull runs and shown on the Firmware tab), completeness check of a pulled image against Content-Length and the image's own size, image confirmation on Wi-Fi L4 up when `CONFIG_NODE_MQTT` is off (a failed confirm write keeps the revert timer); `CONFIG_NODE_FOTA_HTTP`; zled's `fota_image.c` and `test_fota` moved in.
- Sysbuild defaults shipped by the module (`zephyr/module.yml` `sysbuild-cmake`/`sysbuild-kconfig`): MCUboot as the default bootloader, ECDSA P-256 as the default signature type and `CONFIG_MCUBOOT_DOWNGRADE_PREVENTION=y` in the MCUboot image (`SB_CONFIG_NODE_MCUBOOT_DEFAULTS`); an Application sets only `SB_CONFIG_BOOT_SIGNATURE_KEY_FILE`. A build signed with one of MCUboot's own keys (SHA-256 match) warns at CMake time and adds `"devkey":true` to the diagnostics (ISSUE-0005).
- `NODE_WEB_ACTION_DEFINE` handlers may return 303: the browser loads the page again (ISSUE-0005).
- Settings over SMP (ISSUE-0006): `CONFIG_NODE_SMP_SETTINGS` (default y with `CONFIG_NODE_FOTA_SMP`) enables MCUmgr's settings group with an access hook; only writes of Fields flagged `NODE_FF_SMP_WRITABLE` (never a secret: `NODE_FIELD_SECRET` with the flag fails the build) are allowed, everything else is refused with `MGMT_ERR_EACCESSDENIED`. `node_config_errmsg_buf()` gives the failure message of a Field set for SMP (log) and the shell; the Configuration page uses it only for "value too long" and the time zone, and keeps its own wording otherwise. Raw `CONFIG_MCUMGR_GRP_SETTINGS` without `CONFIG_NODE_SMP_SETTINGS` fails the build. `scripts/smp_setting.py <host> <key> <value>` moved in from zled.
- MQTT and Home Assistant Discovery (ISSUE-0007), `CONFIG_NODE_MQTT` (selects `MQTT_LIB`, `NET_CONNECTION_MANAGER`, `ZVFS_EVENTFD`; no extra snippet) with `NODE_RELEASE_URL`, `NODE_RELEASE_TITLE`, `NODE_DEVICE_MODEL`: zled's client (MQTT 3.1.1, last will `<base>/status` = `offline`, thread 4096/prio 7, watchdog channel `mqtt` 300 s, conn_mgr L4 events), zled's base Discovery byte for byte (6 diagnostic sensors, Restart, Firmware update entity), version topic, `restart`/`update/install` commands, diagnostics every 60 s and on clock change, image confirmation on the first broker connection. Application API in `<node/mqtt.h>`: `NODE_ENTITY_DEFINE` (water-meter's `publish_entity()` layout, full device block on the first flagged entity, else the Firmware entity), `NODE_MQTT_DISCOVERY_DEFINE` + `node_mqtt_disc_publish()`/`node_mqtt_disc_device()`, `NODE_MQTT_SUB_DEFINE` (`+` wildcard), `NODE_MQTT_PUBLISHER_DEFINE` + `node_mqtt_dirty()` (any thread, not an ISR), `node_mqtt_publish()`, `node_mqtt_disc_entity()` (a descriptor from a hook), `node_mqtt_base()`, `node_mqtt_number()`. `samples/minimal` gains an MQTT variant (`mqtt.conf`, twister `node.sample.minimal.mqtt`) with an Identify button and a press counter; unit tests `tests/mqtt` (zled and water-meter goldens, routing, Discovery plan, connect policy) and the link check `tests/mqtt_off`. One SUBSCRIBE with all topics, as zled.

- Release process (ISSUE-0008): `scripts/release_check.py <tag> [--notes FILE]` checks that the tag is `vMAJOR.MINOR.PATCH[-pre]` (SemVer 2.0.0), that `VERSION` (incl. `EXTRAVERSION`) matches and that `CHANGELOG.md` has exactly one `## [X.Y.Z] - YYYY-MM-DD` section with at least one `- ` entry, and writes that section as release notes; unit tests in `scripts/tests` run in CI. On a `v*` tag the new `release` job (after `build` and `test`, the only job with `contents: write`) runs the check and creates the GitHub release with those notes (`--verify-tag`, pre-release for `-` tags) and `sbom-vX.Y.Z.spdx.tar.gz`, the SPDX SBOM of `samples/minimal` that the `build` job now makes on every run (named after the commit off tags) and checks for the module's code. Tags are pushed by the owner only.
- A line in `VERSION` that names a key (`VERSION_MAJOR`, ..., `EXTRAVERSION`) but is not `KEY = value` fails the CMake step (`FATAL_ERROR`), as in `scripts/release_check.py` (ISSUE-0008).
- `SECURITY.md`: fixes go to the latest `0.MINOR` only, private vulnerability reporting with acknowledgement within 7 days, which reports belong here; README "Security" gives the link text for Applications' `SECURITY.md`. `docs/agents/development.md` "SBOM": how an Application's `west spdx` lists the module (sources and deps packages, version = module commit).

- `node_mqtt_disc_base()` / `node_mqtt_disc_uid()` for raw Discovery hooks: `<topic prefix>/<Device ID>` and `<uid prefix>_<Device ID>`, kept in the hook's own `struct node_mqtt_disc` ("" without an MQTT client); zled's light hook can be written with them (ISSUE-0009 API gap).
- Card notes on the Configuration page: `NODE_FIELDS_DEFINE_NOTE` (`struct node_field_group.note`), called once per render right after the card title, before the grid or the first Field (zled's "SHT3x found.", ISSUE-0009 API gap).

### Changed

- `CONFIG_MCUMGR_GRP_SETTINGS_VALUE_LEN` defaults to 128 again with `NODE_SMP_SETTINGS` (zled's value, the Field limit), as SMP clients read it as the value size limit (ISSUE-0009 review).

- MQTT reconnects with back-off 5, 10, 20, 40, 60 s (zled: fixed 5 s): the first attempt at once, a reset only after a connection whose Discovery succeeded, never sooner than 5 s after an attempt even when the network comes up. MQTT: `host`, `port`, `user` and the prefixes apply after a restart (as zled, flagged `NODE_FF_REBOOT`); the password is read for each connection. The Firmware entity carries `json_attributes_topic`/`json_attributes_template` with the module version (`node_core`, SPEC-0001 D8); otherwise the base Discovery is zled's. `node_mqtt_number()` refuses fractions like "300.5" that zled's `whole_number()` truncated (ISSUE-0007).
- The MQTT thread copies the password from its Field for each CONNECT and wipes that copy and its transmit buffer right after (the Field storage itself stays in RAM; the network stack's TX buffers may hold the sent CONNECT until reused) (ISSUE-0007).
- Without `CONFIG_NODE_FOTA_HTTP` the Firmware entity has no `command_topic`/`payload_install`; without `CONFIG_NODE_DIAG` the diagnostic sensors and `<base>/diag` are left out (ISSUE-0007).
- Settings over SMP apply at once: the hook sets the Field through `node_config_set()` (the Field's own validation, `on_change`), and MCUmgr does no raw `settings_runtime_set()` of its own. zled stored the raw bytes and applied them after a restart; the writable set is now every Field flagged `NODE_FF_SMP_WRITABLE` instead of zled's hard-coded list (ISSUE-0006).
- Shell `node config set` names the failure like SMP does ("not 1-65535", "not a POSIX TZ string", "required") instead of "out of range"/"invalid value", and says "takes effect after a restart" only for Fields flagged `NODE_FF_REBOOT` (ISSUE-0006).

- `samples/minimal` has no `sysbuild.conf` or `sysbuild/` any more (the module's defaults apply) and gains a `VERSION` file, which HTTP FOTA requires (ISSUE-0005).
- Signature type defaults to ECDSA P-256 (home-network ADR-0007); zled built RSA-2048. Nodes running zled's RSA MCUboot need a USB MCUboot reflash, or `SB_CONFIG_BOOT_SIGNATURE_TYPE_RSA=y` until then (ISSUE-0005).
- Shell: zled's `clock` and `diag` commands are now `node clock ...` and `node diag ...` (ISSUE-0003).
- Diagnostics JSON escapes string values (quote, backslash, control characters); zled printed the SSID raw (ISSUE-0003).
- Loading stored settings is stricter than in zled: malformed numbers, a minus sign on unsigned fields, an embedded NUL or an invalid time zone keep the default instead of being half-parsed; out-of-range numbers are clamped (ISSUE-0002).

- Setup mode: once an admin password is set, setup-AP clients must log in too (zled left the page open on the AP); a client counts as on the setup AP only when it talks to 192.168.4.1 (ISSUE-0004).
- API: error replies are JSON-escaped, only `Bearer` attempts count towards the back-off, and each API route keeps its own request state (ISSUE-0004).

### Known issues

- Settings over SMP are unauthenticated: a client on the LAN can set `host`/`user` to its own broker and then receives the stored MQTT password (SPEC-0002). Decided in ISSUE-0007: host, port, user and the prefixes apply after a restart; the password is read for each connection (as zled); SMP's unauthenticated `os reset` can still force that restart.
- Device checks of ISSUE-0007 are open: Discovery against the broker captures of `iot-06`/`iot-14`, back-off, image confirmation (ISSUE-0009).

- An empty optional string setting (e.g. `ntp`) reverts to its default after a restart, as in zled (ISSUE-0012).
