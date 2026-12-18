---
id: ISSUE-0006
type: issue
title: SMP settings group from smp_writable fields
status: done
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
- [x] Writes are allowed only to fields flagged `smp_writable` (`NODE_FF_SMP_WRITABLE`), validated with the field's own rules, stored and applied at once (`node_config_set()`, `on_change` fires).
- [x] Reads, deletes, loads, saves and commits are refused.
- [x] A field that is both `secret` and `smp_writable` fails the build (compile-time check in `NODE_FIELD_SECRET`); a hand-written descriptor with both is refused at run time.
- [x] `CONFIG_NODE_SMP_SETTINGS` turns the group off.
- [x] Unit tests: allowlist derivation, rejection of non-listed keys, validation errors reported (`node_config_errmsg_buf()`, shared with the shell; the Configuration page uses it only for length and time zone messages). Reasons are logged on the Node; the client gets `MGMT_ERR_EACCESSDENIED`.

## Test plan
Unit on `native_sim` for the access hook logic. A compile-fail test for the secret + writable combination: `tests/build_fail` (twister `build_only`) builds only when the negative source fails with a compile-time check's error. On device: `smp_setting.py` writes a field and a read is refused.

## Notes for the agent
Origin: zled `smp_hooks.c` and `scripts/smp_setting.py`. The access hook is `CONFIG_MCUMGR_GRP_SETTINGS_ACCESS_HOOK`.

## Out of scope
Authentication (SPEC-0002).

## Evidence
- Unit (twister, ASan + UBSan): 466/466. `test_smp_settings`: decide for every op, name tricks, unknown, unflagged and secret Fields, length 127/128, NUL; `node_smp_settings_write` end to end (applies at once, on_change, refusals keep the old value); error messages; `tests/web` Access secrets not writable.
- `tests/build_fail`: a SECRET Field flagged SMP-writable fails to compile (two cases plus a positive control).
- `samples/minimal` builds with the settings group (FLASH 958372 B) and with `CONFIG_NODE_SMP_SETTINGS=n`; the raw MCUmgr group without the hook is an `#error`.
- Review: 2 rounds; blocking items were a false security claim (credential redirect now in SPEC-0002) and comments.
- **Manual check pending (ISSUE-0009):** `scripts/smp_setting.py` write to a device, refused secret, refused read.
