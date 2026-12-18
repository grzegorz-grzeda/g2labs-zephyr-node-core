---
id: ISSUE-0012
type: issue
title: An empty optional string setting survives a restart
status: draft
spec: SPEC-0001
group: core
labels: [settings, bug]
related: [ADR-0003]
created: 2026-12-18
updated: 2026-12-18
source: ISSUE-0002 review round 1
---

# ISSUE-0012: An empty optional string setting survives a restart

Saving an empty value through the settings NVS backend deletes the key, so the Kconfig default comes back after a restart. Example: `ntp` set to empty ("router's server only") turns back into `pool.ntp.org`. zled has the same bug today, so it is not a regression of the module. Part of SPEC-0001.

## Acceptance criteria
- [ ] An optional STR field set to "" keeps "" after `settings_load` on NVS.
- [ ] Values written by zled still load the same (ADR-0003). A rollback to zled firmware loads a sensible value.
- [ ] The golden test `test_load_reads_settings_written_by_zled` uses `""` for `ntp` again.

## Test plan
NVS round trip on native_sim: set "" → reload → "".

## Notes for the agent
Options: store a one-byte marker for "explicitly empty" (decide how zled reads it on rollback), or keep a `node/empty` bitmap. Decide with the owner before implementing.

## Out of scope
Secrets (clearing them is `node_config_clear`).
