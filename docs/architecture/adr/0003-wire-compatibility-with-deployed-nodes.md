---
id: ADR-0003
type: adr
title: Wire compatibility with Nodes already deployed
status: ready
related: [SPEC-0001]
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18 Q7
---

# ADR-0003: Wire compatibility with Nodes already deployed

## Context

`iot-06` and `iot-11` (zled) and `iot-14` (water-meter) run in production. They will get module-based firmware over FOTA. Home Assistant identifies entities by `unique_id`. A change would create duplicate entities and cut the water meter's Energy history. Settings live under the `app/` subtree, so renamed keys would make a device forget its MQTT and other settings after the update.

## Decision

The following stay exactly as they are: the settings keys of existing fields (`app/...`), MQTT topics, `unique_id` (`<uid prefix>_<Device ID>_<suffix>`, with the prefix supplied by the Application, e.g. `wmeter`), the mDNS host (`<host prefix>-<Device ID>`), SMP port 1337 and the HTTP routes. New fields introduced by the module use the `node/` subtree. Breaking any of these is a MAJOR release and needs a new ADR with a migration path.

## Consequences

- Updating to the module needs no reconfiguration. This is checked with golden Discovery payloads and an on-device FOTA test.
- Module field keys are inconsistent (`app/` for old fields, `node/` for new ones). This is accepted.
