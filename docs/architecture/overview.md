---
id: arch/overview
type: architecture
title: Node core architecture
status: ready
related: [SPEC-0001, ADR-0001, ADR-0002, ADR-0003, SPEC-0002]
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18; source comparison of zephyr-ha-led and zephyr-water-meter
---

# Node core architecture

The Node core is a Zephyr module that turns an ESP32-C6 board into a managed home Node: it joins Wi-Fi (or opens Setup mode), serves the Configuration page, takes FOTA, keeps time, watches its own health and talks to Home Assistant over MQTT. The Application adds only its device logic and declares its settings and entities as tables.

## Components

| Component | Responsibility | Origin (zled file) |
|---|---|---|
| identity | Device ID, host and `unique_id` prefixes | `config.c` |
| settings | Field descriptor registry, load/clamp/save, shell | `config.c`, `form.c` |
| wifi / provision | Stored network, retry, Setup mode AP + DHCP + catch-all DNS | `wifi.c`, `provision.c` |
| web | HTTP server, auth, CSRF, back-off, core tabs, Application tabs, API token, `/api/*` registry | `web.c` |
| fota | HTTP pull, SMP/UDP img/os, health-gated Image confirmation | `node_fota.c`, `node_fota_state.c`, `fota_image.c`, `node_smp.c`, `node_health.c` (confirm) |
| smp settings | write-only settings group from `smp_writable` fields | `node_smp.c` (hook), `node_smp_settings.c` (decision and write) |
| clock | SNTP, POSIX TZ | `clock.c`, `tz.c` |
| health / diag | task watchdog, reset cause, diagnostics JSON | `health.c`, `diag.c` |
| button | 10 s Factory reset, short press forwarded to the Application | `button.c` |
| mqtt / ha | connection, last will, availability, base Discovery, Entity descriptors | `mqtt_ha.c` |
| build defaults | MCUboot default and `sysbuild/mcuboot.conf` via `zephyr/module.yml` sysbuild hooks (board default partitions) | `sysbuild/` |

## Seams

- Application to core: `NODE_FIELDS_DEFINE`, `NODE_ENTITY`, `NODE_FIELDS_DEFINE_EX`, `NODE_API_DEFINE`, `NODE_WEB_ACTION_DEFINE` and the weak `node_app_*` hooks (pre-reboot, button, diagnostics extra, Status-tab HTML). Nothing else of the Application is visible to the core.
- Core to Application: entity state getters and command handlers, field change notifications.
- Test seams: settings and form logic, Discovery JSON generation and FOTA image checks are pure functions tested on `native_sim`.

## Data flow

Boot is two-phase. `node_init()`: Device ID and host name, settings load (field table), diagnostics (reset cause), health (task watchdog, image-confirm timer). Then the Application's own inits. Then `node_start()`: clock, BOOT button, Wi-Fi (Stored network) or Setup mode. Once connected it starts SNTP, mDNS, the web server, SMP and MQTT. On the first MQTT connect it publishes Discovery and confirms a pending image. Commands from HA go to the Entity descriptor handlers. Settings saved on the page or over SMP are written immediately, and `reboot_required` fields apply after a restart.

## Threat model (short)

- Assets: Wi-Fi, MQTT and admin credentials, the API token, device integrity.
- Configuration page: Basic auth, CSRF and same-origin checks, login back-off. Before a password is set it is open only on the setup AP.
- SMP/UDP: unauthenticated (SPEC-0002). Integrity comes from MCUboot signature checks and Downgrade prevention, exposure is limited by network segmentation. Settings over SMP are write-only and exclude secrets by construction (ADR-0002), so no stored secret can be read back over SMP. A client can still point `host`/`user` at its own broker, and the Node then sends it the stored MQTT password (SPEC-0002).
- Keys: none in the module. One signing key per product, held by the owner (home-network ADR-0007).
