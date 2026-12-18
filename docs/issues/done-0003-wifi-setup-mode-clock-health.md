---
id: ISSUE-0003
type: issue
title: Wi-Fi, Setup mode, clock, health, diagnostics, button
status: done
spec: SPEC-0001
group: core
labels: [wifi, net, health]
depends_on: [ISSUE-0002]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0003: Wi-Fi, Setup mode, clock, health, diagnostics, button

Delivers the connectivity and housekeeping half of the Node core, as part of SPEC-0001: `samples/minimal` joins Wi-Fi or opens Setup mode, keeps time and reports diagnostics.

## Acceptance criteria
- [x] Stored network auto-connect with retry. Setup mode AP `<host prefix>-<last 6 Device ID chars>` (e.g. `zled-57c89c`, as zled) with DHCP and catch-all DNS when no network is stored.
- [x] mDNS host `<host prefix>-<Device ID>.local`.
- [x] SNTP (DHCP-offered server, then the `ntp` field) and POSIX `tz`; `tz.c` with its vector test moved in.
- [x] Task watchdog and reset cause. `node_diag_json()` includes the module and Application versions.
- [x] BOOT button: a 10 s hold triggers Factory reset. Short presses go to an Application callback.
- [x] `node_init()` and `node_start()` start it all in the order given in arch/overview.

## Test plan
Unit: TZ vectors, diag JSON format. On device: `samples/minimal` on a spare ESP32-C6 enters Setup mode when erased, joins after `wifi cred add`, answers mDNS and syncs time.

## Notes for the agent
Origin: zled `wifi.c`, `provision.c`, `clock.c`, `tz.c`, `health.c`, `diag.c`, `button.c`, `main.c`. The diffs against water-meter are small. Take the union and move app-specific bits behind callbacks.

## Out of scope
The web page (ISSUE-0004).

## Evidence
- Unit (twister, native_sim/64, ASan + UBSan): 240/240, suites node_diag, node_names, node_button, node_wifi_step, node_reboot plus earlier ones.
- `samples/minimal` sysbuild for esp32c6 builds with the `node-core` snippet (FLASH 866100 B).
- Review: 2 rounds, approved.
- **Manual check pending** (no device run yet): erased board enters Setup mode `node-<last6>`, joins after `wifi cred add`, answers `node-<id>.local`, syncs time, 10 s BOOT hold does a Factory reset, `last restart: <reason>` logged after `kernel reboot cold`. Done on `iot-11` as part of ISSUE-0009.
