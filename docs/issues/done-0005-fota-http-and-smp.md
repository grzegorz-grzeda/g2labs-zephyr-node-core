---
id: ISSUE-0005
type: issue
title: FOTA over HTTP pull and SMP/UDP with health-gated confirmation
status: done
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
- [x] HTTP pull from the `fw_url` field, started from the Firmware tab, with progress and errors shown there.
- [x] SMP over UDP port 1337: img and os groups. `os reset` tells HA it is going offline first (hook to ISSUE-0007, a no-op without MQTT).
- [x] Image confirmation: without `CONFIG_NODE_MQTT`, on the first L4 connection of the Wi-Fi station (never the setup AP); with MQTT, on the first broker connection (wired in ISSUE-0007). An already confirmed image is left alone; a failed confirm keeps the 5-min revert timer.
- [x] `CONFIG_NODE_FOTA_HTTP=n` removes the HTTP pull (thread, shell, Firmware tab button). `CONFIG_NODE_FOTA_SMP=n` removes the SMP server (MCUmgr, UDP 1337) entirely. An HTTP pull and an SMP upload never run at the same time.
- [x] Module ships sysbuild hooks (`zephyr/module.yml` `sysbuild-cmake`/`sysbuild-kconfig`, opt-out `SB_CONFIG_NODE_MCUBOOT_DEFAULTS=n`): MCUboot as default bootloader, ECDSA P-256 signatures (home-network ADR-0007), `DOWNGRADE_PREVENTION`; board default partitions (no overlay, as zled). The Application sets only the key path. No key in the repo. A dev-key build warns at CMake time and is flagged in diagnostics.
- [x] `fota.c`, `fota_image.c` and `test_fota` moved in.

## Test plan
Unit: image header checks. On device: `samples/minimal` updated once by HTTP pull and once by `smpmgr`. A deliberately broken image that never confirms (without MQTT: one that never gets the Wi-Fi L4 connection, or the AP switched off) rolls back after 5 min. Record the download time of a full image.

## Notes for the agent
Origin: zled `fota.c`, `fota_image.c`, `smp_hooks.c`, `prj.conf` (MCUmgr block), `sysbuild/`. Read zled ADR-0001, ADR-0002 and ADR-0004 and home-network ADR-0007.

## Out of scope
SMP authentication (SPEC-0002). Settings over SMP (ISSUE-0006).

## Evidence
- Unit (twister, ASan + UBSan): 415/415. `test_fota` moved from zled; new: FOTA state machine, URL checks, confirmation policy and action, download completeness, SMP/HTTP interlock, devkey diagnostics, Firmware tab status goldens.
- `samples/minimal` builds signed with ECDSA P-256, `DOWNGRADE_PREVENTION=y` from the module's sysbuild hooks (no `sysbuild/` in the sample), FLASH 958100 B. Also builds with `CONFIG_NODE_FOTA_SMP=n` (MCUmgr off) and `CONFIG_NODE_FOTA_HTTP=n`.
- Review: 2 rounds; 4 blocking findings fixed (SMP really off, P-256 default, confirm seam, docs).
- **Manual check pending (ISSUE-0009):** HTTP pull, `smpmgr` upload, 5-min rollback, download time of a full image.
