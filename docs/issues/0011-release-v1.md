---
id: ISSUE-0011
type: issue
title: Release v1.0.0 after the stability window
status: ready
spec: SPEC-0001
group: core
labels: [release]
depends_on: [ISSUE-0010]
release: 1.0.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0011: Release v1.0.0 after the stability window

Declares the module API stable, as part of SPEC-0001 (D17).

## Acceptance criteria
- [ ] `iot-06`, `iot-11` and `iot-14` ran module-based firmware for about 2 weeks with no reboot loop, lost setting or entity change caused by the module (HA history and diagnostics).
- [ ] API reviewed. Anything to rename is renamed before the tag.
- [ ] `v1.0.0` tagged and both Applications pinned to it.
- [ ] SPEC-0001 renamed `done-` with `status: done`.

## Test plan
Review of HA diagnostics (uptime, reset cause) for the three Nodes over the window.

## Notes for the agent
The owner archives `g2labs-node` on GitHub. Remind them, but do not do it.

## Out of scope
SPEC-0002.
