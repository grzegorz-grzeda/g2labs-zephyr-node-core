---
id: ISSUE-0006
type: issue
title: SMP settings group from smp_writable fields
status: ready
spec: SPEC-0001
group: core
labels: [smp, security]
depends_on: [ISSUE-0005]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0006: SMP settings group from smp_writable fields

Delivers write-only settings over SMP with the allowlist derived from Field descriptors, as part of SPEC-0001 (D15).

## Acceptance criteria
- [ ] Writes are allowed only to fields flagged `smp_writable`, validated with the field's own rules, and stored at once.
- [ ] Reads, deletes, loads, saves and commits are refused.
- [ ] A field that is both `secret` and `smp_writable` fails the build (`BUILD_ASSERT`).
- [ ] `CONFIG_NODE_SMP_SETTINGS` turns the group off.
- [ ] Unit tests: allowlist derivation, rejection of non-listed keys, validation errors reported.

## Test plan
Unit on `native_sim` for the access hook logic. A compile-fail test for the secret + writable combination, in twister with `build_only` and an expected failure, or a documented manual check if twister cannot express it. On device: `smp_setting.py` writes a field and a read is refused.

## Notes for the agent
Origin: zled `smp_hooks.c` and `scripts/smp_setting.py`. The access hook is `CONFIG_MCUMGR_GRP_SETTINGS_ACCESS_HOOK`.

## Out of scope
Authentication (SPEC-0002).
