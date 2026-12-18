---
id: SPEC-0001
type: spec
title: Extract the shared node core from zled into a Zephyr module
status: in-progress
group: core
labels: [zephyr, esp32c6, wifi, web, fota, mqtt, home-assistant]
related: [ADR-0001, ADR-0002, ADR-0003, arch/overview, SPEC-0002]
release: 1.0.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18 Q1-Q17
---

# SPEC-0001: Extract the shared node core from zled into a Zephyr module

zephyr-water-meter started as a copy of zephyr-ha-led (zled), so both now carry the same Wi-Fi, Setup mode, configuration page, FOTA, clock, health and MQTT/Home Assistant code. This spec moves that code into one west module, `g2labs-zephyr-node-core`, that both Applications pin by tag. Devices already in the field must update over FOTA without a single setting, topic or entity changing.

## Problem

On 2026-12-18 the two repos compared as follows:

| State | Files |
|---|---|
| Identical | `clock.c`, `form.c/.h`, `fota.c`, `fota_image.c`, `tz.c`, `wifi.c`, `scripts/web_form.py` |
| Near-identical (≤ 20 lines differ) | `provision.c`, `health.c`, `diag.c`, `main.c`, `button.c`, `smp_hooks.c` |
| Shared skeleton, app-specific content | `web.c` (1185 lines, ~270 differ), `config.c` (one hand-written `if (!strcmp(key…))` per setting), `mqtt_ha.c` (912 lines, ~640 differ) |

Every fix, such as a security fix in the configuration page or FOTA, has to be made twice, and zephyr-intercom would make it three times. Adding a setting means editing three places by hand: the struct, the settings parser and the form renderer. A fourth place, the SMP writable list, is also edited by hand.

## Goals / Non-goals

Goals:
- One module with the Node core: Wi-Fi and Setup mode, Device ID and host name, Settings, Configuration page, HTTP API token, FOTA (HTTP pull and SMP/UDP push), wall clock and time zone, health and task watchdog, diagnostics, BOOT button and Factory reset, MQTT connection and base Home Assistant Discovery (grill Q2).
- Applications declare their settings and Home Assistant entities as tables. The module turns them into settings storage, the form, validation, shell commands, the SMP allowlist and Discovery (grill Q3, Q9, Q15).
- zled (`iot-06`, `iot-11`) and water-meter (`iot-14`) run on the module with no visible change (grill Q6, Q7).

Non-goals:
- Authenticated SMP. It stays as today; see SPEC-0002 (grill Q16).
- TLS for MQTT, secure boot and flash encryption. These stay in zled's open issues (zled ISSUE-0003, ISSUE-0004) until they move here.
- Boards other than ESP32-C6.
- zephyr-intercom. It adopts the module when it first needs Wi-Fi, the configuration page and FOTA (grill Q1).

## Users and stories

1. As the owner, I want a fix in the configuration page or FOTA to land once and reach every Application, so that devices do not drift apart.
2. As an Application author, I want to add a setting by adding one table row, so that storage, form, validation, shell and SMP access follow.
3. As an Application author, I want to add a Home Assistant entity by adding one descriptor, so that Discovery, subscribe and publish follow.
4. As the owner, I want a device in the field to keep its settings, topics, entities and host name across the update to the module, so that Home Assistant history (Energy dashboard) and automations survive.
5. As the owner, I want to update a device either from Home Assistant (HTTP pull) or from a PC (SMP/UDP push), so that I can choose whichever is at hand.

## Decisions

| # | Decision | Source |
|---|---|---|
| D1 | First consumers: zled and water-meter. zephyr-intercom later. g2labs-node is archived. | grill Q1 |
| D2 | Scope: everything identical or near-identical, plus the configuration page skeleton (auth, CSRF, rate limit, API token, Status / Wi-Fi / MQTT / Firmware / Time tabs), plus MQTT and base Discovery (availability, diagnostics, Restart button, Firmware update entity). | grill Q2 |
| D3 | Settings are declared as a Field descriptor table. The module derives storage, validation, form, shell and SMP access from it. A render/validate callback is the escape hatch. | grill Q3, ADR-0002 |
| D4 | Separate repo as a west module (`zephyr/module.yml`). Applications pin a tag in `west.yml`. | grill Q4, ADR-0001 |
| D5 | Repo `g2labs-zephyr-node-core`, Kconfig prefix `CONFIG_NODE_*`, C API prefix `node_*`. The host name and `unique_id` prefixes are parameters of the Application. | grill Q5 |
| D6 | Migrate by extracting from zled first (no behaviour change), then port water-meter. Existing unit tests move with the code. | grill Q6 |
| D7 | Wire compatibility: settings keys, MQTT topics, `unique_id`s and the mDNS name stay as they are. Existing module fields keep their `app/` keys. New module fields use `node/`. | grill Q7, ADR-0003 |
| D8 | SemVer. `v0.x` may break the API. The module version shows in diagnostics and as an attribute of the Firmware entity. | grill Q8 |
| D9 | Home Assistant entities are declared as Entity descriptors. Raw Discovery JSON is the escape hatch (e.g. zled's light with effects). | grill Q9, ADR-0002 |
| D10 | The module ships sysbuild defaults through `zephyr/module.yml` hooks (MCUboot bootloader, ECDSA P-256, `DOWNGRADE_PREVENTION`; opt-out `SB_CONFIG_NODE_MCUBOOT_DEFAULTS=n`), so the Application needs no `sysbuild/` of its own; the board's default partitions are used (zled has no partition overlay). The Application sets the signing key path, one key per product (home-network ADR-0007). The module holds no keys. | grill Q10 |
| D11 | Unit tests on `native_sim` with twister, plus `samples/minimal` built for `esp32c6_devkitc` in CI. Applications keep their own CI. | grill Q11 |
| D12 | Public repo, Apache-2.0. | grill Q12 |
| D13 | Decisions live in this repo. home-network only records firmware changes in its Node docs and CHANGELOG. | grill Q13 |
| D14 | FOTA has two paths with one confirmation rule: HTTP pull from `fw_url` and SMP/UDP push (img and os groups, reset hook that tells HA first). The image is confirmed after Wi-Fi and MQTT are up (zled ADR-0004); without MQTT, after the Wi-Fi station's L4 connection. Each path can be turned off in Kconfig. | grill Q14 |
| D15 | Settings over SMP: write only. The allowlist comes from the `smp_writable` flag in the Field descriptor. A secret field with the flag fails the build (compile-time check in `NODE_FIELD_SECRET`); a hand-written descriptor with both is refused at run time. | grill Q15 |
| D16 | SMP stays unauthenticated. Protection comes from signed images, Downgrade prevention and network segmentation. Authentication is SPEC-0002. | grill Q16 |
| D17 | Milestones: `v0.1.0` zled on the module, `v0.2.0` water-meter on the module, `v1.0.0` after both run stable in production for about 2 weeks. | grill Q17 |

## Requirements

Functional:
- R1 Wi-Fi: Stored network auto-connect with retry. Setup mode (open AP `<host prefix>-<last 6 Device ID chars>`, DHCP, catch-all DNS, captive portal) when no network is stored.
- R2 Identity: the Device ID is the lowercase hex Wi-Fi MAC. The mDNS host is `<host prefix>-<Device ID>.local`, with the prefix from the Application (`zled` for zled).
- R3 Settings: Field descriptors give the key, type (string, secret, number, bool, tenths, enum), limits, Kconfig default, label, tab and flags (`smp_writable`, `secret`, `reboot_required`). Load, clamp, save and shell `node config get/set` come from the table.
- R4 Configuration page: admin password (HTTP Basic), CSRF token, same-origin check, failed-login back-off, open without a password only to setup-AP clients while no admin password is set. Core tabs: Status, Wi-Fi, MQTT, Time, Firmware, Access. Application tabs are rendered from its Field descriptors, plus optional callbacks.
- R5 HTTP API token: generate, show once and revoke. Applications register their own `/api/...` handlers behind the token check.
- R6 FOTA: per D14. HTTP pull from `fw_url`, triggered from the page or the HA update entity. SMP/UDP img and os groups, port 1337. Health-gated Image confirmation.
- R7 SMP settings group: per D15. Reads, deletes, loads, saves and commits are refused.
- R8 Clock: SNTP (DHCP-offered server, then `ntp`), POSIX `tz`, wall-clock-unknown state until the first sync.
- R9 Health: task watchdog for the system work queue and MQTT thread. Diagnostics: RSSI, IP, uptime, reset cause, module and Application version.
- R10 BOOT button: a 10 s hold triggers Factory reset (erase the settings partition, then Setup mode). The Application may claim short presses.
- R11 MQTT: connect, last will, availability, reconnect back-off. Base Discovery: diagnostic sensors, Restart button, Firmware update entity. Entity descriptors cover sensor, binary_sensor, switch, button, number and select. A raw JSON hook covers the rest.

Non-functional:
- N1 Flash and RAM use of zled on the module is no more than 5 % above zled `main` before the extraction.
- N2 No dynamic allocation in the module beyond what Zephyr subsystems do.

Security:
- S1 Secrets (admin password, API token, MQTT password, Wi-Fi credentials) never leave the device: not on the page, not over SMP, not in diagnostics or logs.
- S2 Downgrade prevention stays on (`CONFIG_MCUBOOT_BOOTLOADER_NO_DOWNGRADE`).
- S3 The module contains no signing keys. Dev-key builds are marked as such in diagnostics.

Compliance (CRA):
- C1 Each module release lists its version in the Application SBOM (`west spdx`). Vulnerability handling for the shared code lives in this repo's `SECURITY.md`.

## Interfaces and contracts

- `west.yml` in each Application: `g2labs-zephyr-node-core` at a tag `vX.Y.Z`.
- Kconfig: `CONFIG_NODE_HOST_PREFIX`, `CONFIG_NODE_UID_PREFIX`, `CONFIG_NODE_FOTA_HTTP`, `CONFIG_NODE_FOTA_SMP`, `CONFIG_NODE_SMP_SETTINGS`, `CONFIG_NODE_MQTT`, plus defaults moved from the Applications.
- C API: `NODE_FIELD(...)` / `NODE_FIELDS_DEFINE(...)`, `NODE_ENTITY(...)`, `node_init()`, `node_start()`, `node_config_set()`, `node_mqtt_publish()`, `NODE_FIELDS_DEFINE_EX(...)`, `NODE_API_DEFINE(...)`, `NODE_WEB_ACTION_DEFINE(...)`, `node_app_web_status()`, `node_device_id()`. Exact signatures are fixed in ISSUE-0003, ISSUE-0004 and ISSUE-0007.
- Wire contracts kept per ADR-0003: settings subtree `app/`, MQTT topics under `topic_prefix`, `unique_id` `<uid prefix>_<Device ID>_<suffix>`, mDNS host, SMP port 1337, HTTP routes `/`, `/save`, `/api/*`.
- Versioning: SemVer. API breaks bump MINOR while in `v0.x` and MAJOR from `v1.0.0`. A wire-contract break is always MAJOR and needs an ADR.

## Testing strategy

- Unit (twister, `native_sim`): form parsing, field table load/clamp/save round trip, validation, SMP allowlist derivation, Discovery JSON from Entity descriptors (golden files taken from zled and water-meter today), FOTA image header checks, TZ vectors.
- Build (CI): `samples/minimal` for `esp32c6_devkitc/esp32c6/hpcore` with MCUboot via sysbuild.
- Golden compatibility: Discovery payloads and topics captured from zled and water-meter before the migration must match byte for byte after it, except for the added module-version attribute.
- On-device (manual, recorded in the issue): FOTA from the old firmware to the module build on `iot-06`, `iot-11` and `iot-14`, with no reconfiguration, the same HA entities and history, and confirmation after MQTT. The image is uploaded once over HTTP pull and once over SMP.

## Rollout

1. `v0.1.0`: zled on the module (ISSUE-0009). FOTA `iot-11` first, then `iot-06`.
2. `v0.2.0`: water-meter on the module (ISSUE-0010). FOTA `iot-14`.
3. `v1.0.0` after about 2 weeks stable (ISSUE-0011).
4. Owner, outside the issues: archive the `g2labs-node` repo on GitHub. Update the Node docs in home-network (`iot-06`, `iot-11`, `iot-14`) when each one is updated.

## Acceptance criteria

- [ ] ISSUE-0001 … ISSUE-0011 done.
- [ ] zled and water-meter build only against the module for the shared parts. None of the files listed under Problem remains in either Application.
- [ ] `iot-06`, `iot-11` and `iot-14` run module-based firmware, updated over FOTA with no reconfiguration and no duplicate HA entities.
- [ ] Module CI green: unit tests and the `samples/minimal` build.
- [ ] `v1.0.0` tagged.

## Risks / Open questions

- Over-abstraction: Field and Entity descriptors could grow to cover every corner case. Mitigation: the callback and raw-JSON escape hatches, and adding descriptor features only when a second Application needs them.
- Lock-step changes: an API break needs both Applications updated. Mitigation: `v0.x` until both have migrated, then SemVer discipline.
- zled-specific code (Relays, Boot policy, light effects) stays in zled, and the line is drawn in ISSUE-0009. If water-meter or intercom later need Boot policy, it moves to the module then.
- Unauthenticated SMP: per D16 and SPEC-0002.
