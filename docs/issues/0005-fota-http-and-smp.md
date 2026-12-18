---
id: ISSUE-0005
type: issue
title: FOTA over HTTP pull and SMP/UDP with health-gated confirmation
status: ready
spec: SPEC-0001
group: core
labels: [fota, mcuboot, smp]
depends_on: [ISSUE-0004]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0005: FOTA over HTTP pull and SMP/UDP with health-gated confirmation

Delivers both FOTA paths and the build defaults for MCUboot, as part of SPEC-0001 (D10, D14).

## Acceptance criteria
- [ ] HTTP pull from the `fw_url` field, started from the Firmware tab, with progress and errors shown there.
- [ ] SMP over UDP port 1337: img and os groups. `os reset` tells HA it is going offline first (hook to ISSUE-0007, a no-op without MQTT).
- [ ] Image confirmation after Wi-Fi and MQTT are up. Without `CONFIG_NODE_MQTT`, after Wi-Fi only.
- [ ] `CONFIG_NODE_FOTA_HTTP` and `CONFIG_NODE_FOTA_SMP` each turn off their path.
- [ ] Module ships `sysbuild.conf`, MCUboot config (swap with offset, `NO_DOWNGRADE`), ESP32-C6 partition overlay and `sections-rom.ld`. The Application sets only the key path. No key in the repo. A dev-key build is flagged in diagnostics.
- [ ] `fota.c`, `fota_image.c` and `test_fota` moved in.

## Test plan
Unit: image header checks. On device: `samples/minimal` updated once by HTTP pull and once by `smpmgr`. A deliberately broken image (no MQTT confirm) rolls back after reboot.

## Notes for the agent
Origin: zled `fota.c`, `fota_image.c`, `smp_hooks.c`, `prj.conf` (MCUmgr block), `sysbuild/`. Read zled ADR-0001, ADR-0002 and ADR-0004 and home-network ADR-0007.

## Out of scope
SMP authentication (SPEC-0002). Settings over SMP (ISSUE-0006).
