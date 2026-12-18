---
id: ISSUE-0002
type: issue
title: Settings from Field descriptors
status: ready
spec: SPEC-0001
group: core
labels: [settings, api]
depends_on: [ISSUE-0001]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0002: Settings from Field descriptors

Delivers the Field descriptor table (ADR-0002) with settings load, clamp, save and shell, plus Device ID and the host and uid prefixes, as part of SPEC-0001.

## Acceptance criteria
- [ ] `NODE_FIELD` / `NODE_FIELDS_DEFINE` with types string, secret, u32, bool, tenths and enum, limits, Kconfig default, label, tab and flags `secret`, `smp_writable`, `reboot_required`.
- [ ] Settings handler for the `app/` subtree (existing keys, ADR-0003) and the `node/` subtree, with values clamped on load.
- [ ] `node config get <key>` / `set <key> <value>` shell commands. Secrets are never printed.
- [ ] `node_device_id()`; `CONFIG_NODE_HOST_PREFIX`, `CONFIG_NODE_UID_PREFIX`.
- [ ] `form.c/.h` and its unit test moved in. New unit tests: load/clamp/save round trip, an out-of-range value is clamped, a secret is never returned by `get`.

## Test plan
twister `native_sim` with the settings backend on a RAM or file system. A golden test parses settings exactly as written by zled today.

## Notes for the agent
Origin: zled `config.c`, `form.c`, `app.h`. The key names in zled's `smp_hooks.c` writable list and the form field names are the authoritative list of existing keys.

## Out of scope
Rendering in the web page (ISSUE-0004), SMP (ISSUE-0006).
