---
id: ISSUE-0012
type: issue
title: An empty optional string setting survives a restart
status: done
spec: SPEC-0001
group: core
labels: [settings, bug]
related: [ADR-0003]
created: 2026-12-18
updated: 2026-12-20
source: ISSUE-0002 review round 1
---

# ISSUE-0012: An empty optional string setting survives a restart

Saving an empty value through the settings NVS backend deletes the key, so the Kconfig default comes back after a restart. Example: `ntp` set to empty ("router's server only") turns back into `pool.ntp.org`. zled has the same bug today, so it is not a regression of the module. Part of SPEC-0001.

## Acceptance criteria
- [x] An optional STR field set to "" keeps "" after `settings_load` on NVS.
- [x] Values written by zled still load the same (ADR-0003). A rollback to zled firmware loads a sensible value.
- [x] zled-era bytes keep loading the same: the golden test `test_load_reads_settings_written_by_zled` keeps its zled values (zled stored "" as a deleted key, covered by `test_load_of_a_deleted_key_keeps_the_default`); its ISSUE-0012 comment is removed.

## Test plan
NVS round trip on native_sim: set "" → reload → "". A raw one-byte `\0` written as zled-era data loads as "". A raw 0-length or missing key still gives the default. SMP settings write of "" behaves like node_config_set. `\0` in the middle of a value, or two NUL bytes, is refused.

## Decisions (owner, 2026-12-20)
- D1: an empty optional STR value is stored as one byte `\0` (not deleted). On load, `len == 1` and that byte `0` means "". zled `d278448` `read_str()` copies the bytes and appends a NUL, so a rollback reads "" too. A rollback to module v0.1.0 (zled 0.21.0) refuses the byte as "not text" and keeps the Kconfig default, the pre-fix behaviour. A `node/empty` bitmap was rejected: zled would ignore it on rollback.
- D2: scope is optional (not REQUIRED) STR Fields only. REQUIRED STR refuse "" anyway; SECRET keeps `node_config_clear` (key deleted); numbers are never empty. Any other value containing a NUL byte is still refused on load.
- D3: bug fix, no API change: module `v0.1.1`, zled pins it and ships `0.21.1`. Field Nodes are updated only on the owner's separate yes.

## Out of scope
Secrets (clearing them is `node_config_clear`). Zephyr's own `settings write` shell (water-meter has `CONFIG_SETTINGS_SHELL=y`) bypasses `node_config_set` and still deletes on "": ISSUE-0010 decides whether that shell stays.
