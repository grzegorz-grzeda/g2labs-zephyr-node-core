---
id: arch/overview
type: architecture
title: Node core architecture
status: ready
related: [SPEC-0001, ADR-0001, ADR-0002, ADR-0003, SPEC-0002]
created: 2026-12-18
updated: 2026-12-30
source: grill 2026-12-18; source comparison of zephyr-ha-led and zephyr-water-meter
---

# Node core architecture

The Node core is a Zephyr module that turns an ESP32-C6 board into a managed home Node: it joins Wi-Fi (or opens Setup mode), serves the Configuration page, takes FOTA, keeps time, watches its own health and talks to Home Assistant over MQTT. The Application adds only its device logic and declares its settings and entities as tables.

## Components

| Component | Responsibility | Origin (zled file) |
|---|---|---|
| identity | Device ID, host and `unique_id` prefixes | `config.c` |
| settings | Field descriptor registry, load/clamp/save, shell | `config.c`, `form.c` |
| wifi / provision | Stored networks, retry, Roaming by signal with 2+ networks (ADR-0004, SPEC-0003), Setup mode AP + DHCP + catch-all DNS | `node_wifi.c`, `node_wifi_roam.c`, `node_provision.c` |
| web | HTTP server, auth, CSRF, back-off, core tabs, Application tabs, API token, `/api/*` registry | `web.c` |
| fota | HTTP pull, SMP/UDP img/os, health-gated Image confirmation | `node_fota.c`, `node_fota_state.c`, `fota_image.c`, `node_smp.c`, `node_health.c` (confirm) |
| smp settings | write-only settings group from `smp_writable` fields | `node_smp.c` (hook), `node_smp_settings.c` (decision and write) |
| clock | SNTP, POSIX TZ | `clock.c`, `tz.c` |
| health / diag | task watchdog, reset cause, diagnostics JSON | `health.c`, `diag.c` |
| button | 10 s Factory reset, short press forwarded to the Application | `button.c` |
| mqtt / ha | connection, last will, availability, back-off, base Discovery, Entity descriptors, subscriptions, publishers | `node_mqtt.c` (thread, client), `node_mqtt_fmt.c` (pure: topics, Discovery JSON, inputs, back-off) |
| build defaults | MCUboot default and `sysbuild/mcuboot.conf` via `zephyr/module.yml` sysbuild hooks (board default partitions) | `sysbuild/` |

## Seams

- Application to core: `NODE_FIELDS_DEFINE`, `NODE_ENTITY_DEFINE`, `NODE_MQTT_DISCOVERY_DEFINE`, `NODE_MQTT_SUB_DEFINE`, `NODE_MQTT_PUBLISHER_DEFINE`, `NODE_FIELDS_DEFINE_EX`, `NODE_API_DEFINE`, `NODE_WEB_ACTION_DEFINE` and the weak `node_app_*` hooks (pre-reboot, button, diagnostics extra, Status-tab HTML). Nothing else of the Application is visible to the core.
- Core to Application: subscription handlers and publishers (in the MQTT thread), raw Discovery hooks, field change notifications.
- Test seams: settings and form logic, Discovery JSON generation and FOTA image checks are pure functions tested on `native_sim`.

## Data flow

Boot is two-phase. `node_init()`: Device ID and host name, settings load (field table), diagnostics (reset cause), health (task watchdog, image-confirm timer). Then the Application's own inits. Then `node_start()`: clock, BOOT button, Wi-Fi (Stored network) or Setup mode. Once connected it starts SNTP, mDNS, the web server, SMP and MQTT. On every MQTT connect it subscribes, publishes Discovery (Application entities, raw hooks, Firmware, Restart, diagnostic sensors), `online`, diagnostics, the version and the Application's publishers; the first one whose Discovery succeeds confirms a pending image. Commands from HA go to the `NODE_MQTT_SUB_DEFINE` handlers. MQTT: `host`, `port`, `user` and the prefixes apply after a restart (as zled, flagged `NODE_FF_REBOOT`); the password is read for each connection. Settings saved on the page or over SMP are written immediately, and `reboot_required` fields apply after a restart.

## Threat model (short)

- Assets: Wi-Fi, MQTT and admin credentials, the API token, device integrity.
- Configuration page: Basic auth, CSRF and same-origin checks, login back-off. Before a password is set it is open only on the setup AP.
- SMP/UDP: unauthenticated (SPEC-0002). Integrity comes from MCUboot signature checks and Downgrade prevention, exposure is limited by network segmentation. Settings over SMP are write-only and exclude secrets by construction (ADR-0002), so no stored secret can be read back over SMP. A client can still point `host`/`user` at its own broker, and the Node then sends it the stored MQTT password (SPEC-0002). Decided in ISSUE-0007: host, port, user and the prefixes apply after a restart; the password is read for each connection (as zled); SMP's unauthenticated `os reset` can still force that restart. The client copies the password from its Field only for each CONNECT and wipes that copy and its transmit buffer right after; the Field storage stays in RAM and the network stack's TX buffers may hold the sent CONNECT until reused.
- Keys: none in the module. One signing key per product, held by the owner (home-network ADR-0007).
