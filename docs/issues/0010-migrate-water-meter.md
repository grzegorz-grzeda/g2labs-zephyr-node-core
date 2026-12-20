---
id: ISSUE-0010
type: issue
title: Migrate zephyr-water-meter to the Node core (v0.2.0)
status: ready
spec: SPEC-0001
group: core
labels: [migration, water-meter]
depends_on: [ISSUE-0009]
release: 0.2.0
created: 2026-12-18
updated: 2026-12-19
source: grill 2026-12-18
---

# ISSUE-0010: Migrate zephyr-water-meter to the Node core (v0.2.0)

Moves zephyr-water-meter onto the module, as part of SPEC-0001. Module fixes needed for a second Application go into `v0.2.0`.

## Acceptance criteria
- [ ] water-meter `west.yml` pins `v0.2.0`. The shared files are deleted from water-meter.
- [ ] Meter fields (`lpr`, `min_amp`, …) and entities through descriptors. `unique_id` prefix `wmeter`.
- [ ] Discovery payloads match the golden capture. Energy dashboard history continues across the update.
- [ ] FOTA on `iot-14`: no reconfiguration, counter value preserved, image confirmed after MQTT.
- [ ] water-meter CHANGELOG updated. home-network Node doc `iot-14` updated.
- [ ] water-meter `SECURITY.md` links to the module's `SECURITY.md` for flaws in the Node core (README "Security", ISSUE-0008).

## Test plan
water-meter unit tests stay green. Golden comparison. On-device FOTA recorded here. Check the HA Energy graph the day after.

## Notes for the agent
Watch for differences that turn out to be real (e.g. button or health thresholds). Make them field options rather than forks.

- water-meter has `CONFIG_SETTINGS_SHELL=y`: Zephyr's `settings write` bypasses `node_config_set` and still deletes a key on "" (ISSUE-0012). Decide whether that shell stays.

## Out of scope
zephyr-intercom.
