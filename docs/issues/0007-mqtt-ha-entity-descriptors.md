---
id: ISSUE-0007
type: issue
title: MQTT and Home Assistant Discovery from Entity descriptors
status: ready
spec: SPEC-0001
group: core
labels: [mqtt, home-assistant, api]
depends_on: [ISSUE-0003, ISSUE-0005]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0007: MQTT and Home Assistant Discovery from Entity descriptors

Delivers the MQTT connection and base Discovery, and Entity descriptors for Application entities, as part of SPEC-0001 (D9).

## Acceptance criteria
- [ ] MQTT connect with the MQTT tab fields, last will, availability, reconnect back-off, watchdog on the MQTT thread.
- [ ] Base Discovery: diagnostic sensors (RSSI, IP, uptime, reset cause), Restart button, Firmware update entity with module and Application version attributes. The update entity's install starts the HTTP pull (ISSUE-0005).
- [ ] `NODE_ENTITY` for sensor, binary_sensor, switch, button, number and select, with state getters and command handlers. `node_mqtt_publish()`.
- [ ] Raw Discovery JSON hook for entities the descriptors do not cover.
- [ ] `unique_id` = `<uid prefix>_<Device ID>_<suffix>`. Topics as in zled today (ADR-0003).
- [ ] `CONFIG_NODE_MQTT` turns all of it off.
- [ ] Image confirmation on the first broker connection: `node_health_image_ok()` when `node_confirm_due(true, …, true)` (ISSUE-0005); until this lands, a `CONFIG_NODE_MQTT=y` build never confirms and rolls back after 5 min.
- [ ] Unit tests: Discovery JSON from descriptors matches golden payloads captured from zled and water-meter.

## Test plan
Golden files: capture the retained Discovery messages of `iot-06` and `iot-14` from the broker before migrating (`mosquitto_sub -v -t 'homeassistant/#'`). Unit tests compare generated payloads against them.

## Notes for the agent
Origin: zled and water-meter `mqtt_ha.c`. Identical blocks are the core. Light, relay and meter entities stay in the Applications.

Reconnect on a `host` change: since ISSUE-0006, `host`/`user`/`port` written over SMP (unauthenticated) or on the page apply at once through `on_change`. If MQTT reconnects on such a change, the stored password goes to the new host without a restart. That is the credential-redirect threat in SPEC-0002. Decide consciously: reconnect only after a restart, or clear/hold the password when `host` changes over SMP.

## Out of scope
TLS to the broker (zled ISSUE-0003).
