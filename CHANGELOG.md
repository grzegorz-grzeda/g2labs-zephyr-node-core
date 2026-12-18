# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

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

### Changed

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

- Settings over SMP are unauthenticated: a client on the LAN can set `host`/`user` to its own broker and then receives the stored MQTT password (SPEC-0002; ISSUE-0007 decides when MQTT reconnects).

- An empty optional string setting (e.g. `ntp`) reverts to its default after a restart, as in zled (ISSUE-0012).
