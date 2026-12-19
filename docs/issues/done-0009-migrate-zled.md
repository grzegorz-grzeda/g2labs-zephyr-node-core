---
id: ISSUE-0009
type: issue
title: Migrate zled to the Node core (v0.1.0)
status: done
spec: SPEC-0001
group: core
labels: [migration, zled]
depends_on: [ISSUE-0002, ISSUE-0003, ISSUE-0004, ISSUE-0005, ISSUE-0006, ISSUE-0007, ISSUE-0008]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-19
source: grill 2026-12-18
---

# ISSUE-0009: Migrate zled to the Node core (v0.1.0)

Releases module `v0.1.0` and moves zephyr-ha-led onto it with no visible change, as part of SPEC-0001 (D6, D7, D17).

## Acceptance criteria
- [x] zled `west.yml` pins `g2labs-zephyr-node-core` `v0.1.0`. The shared files listed in SPEC-0001 Problem are deleted from zled.
- [x] zled declares its fields (LED, relays, climate sensor, boot policies) and entities through the descriptors, with the light kept on the raw JSON hook.
- [x] Discovery payloads and topics match the golden capture, except for the added version attribute. Compare per topic as a set (topic -> payload), not the publish sequence: the module publishes Application entities, hooks, then the core entities, in another order than zled.
- [x] Flash and RAM no more than 5 % above zled `main` before the migration (N1).
- [x] FOTA on `iot-11`, then `iot-06`: no reconfiguration, no duplicate entities, image confirmed after MQTT. Each upload path used at least once.
- [x] zled CHANGELOG and docs updated. home-network Node docs `iot-06` and `iot-11` updated.
- [x] zled `SECURITY.md` links to the module's `SECURITY.md` for flaws in the Node core (README "Security", ISSUE-0008).

## Test plan
zled unit tests stay green. Golden comparison. On-device FOTA as above, recorded in this issue.

## Notes for the agent
Relays, Boot policy, effects, Progress and the climate sensor stay in zled. Changes land in both repos. Commit each separately.

## Out of scope
water-meter (ISSUE-0010).

## Log
- 2026-12-19: zled migrated (zephyr-ha-led `c38f282`, module pinned to `206dd0a`). zled unit tests 46/46; FLASH 1036980 B (+0.38 %), sram0_0_seg 338736 B (+1.20 %) vs `d278448`. Signature RSA-2048 with MCUboot's default key kept on purpose (the field MCUboot); `"devkey":true` expected.
- 2026-12-19: broker capture before the update: the goldens in zled `tests/unit/src/zled_goldens.h` equal the 23 retained Discovery configs of `iot-06` byte for byte (climate sensors absent: no SHT3x fitted).
- 2026-12-19: `iot-11`, then `iot-06`: zled `0.21.0-rc.1` over SMP (signed bin sha256 `82e965143e05baf0149293a409df7f304adf7348b650d1ce385cb81701e1050b`). Test swap, image confirmed itself after the MQTT connect. Discovery after: 23 configs each, only `sw_version` and the `node_core` attribute changed; no duplicate entities; no reconfiguration. `smpmgr upgrade` (0.19.1) did not mark the image for test against zled 0.20.1; `image state-write <hash>` + `os reset` did.
- 2026-12-19: module `v0.1.0` released; zled `v0.21.0` (`05e2c38`, pins `v0.1.0`) released with CI. HTTP pull: release asset `zephyr-ha-led-v0.21.0.signed.bin` (SHA256SUMS OK) served temporarily from rpi-01, `fw_url` set over SMP, MQTT `update/install` on `iot-11`, then `iot-06`: progress published, image confirmed after MQTT, `installed_version` 0.21.0, diag `"node":"0.1.0"`. Discovery: 23 configs each, only `sw_version` changed. `fw_url` restored to the default afterwards. HA's own release download (`www/zled`, release automation) is not set up on rpi-01 yet; that is home-network work, not this issue.
