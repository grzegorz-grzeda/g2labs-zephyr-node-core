---
id: ISSUE-0013
type: issue
title: Roaming decision function, Candidate table and roaming Fields
status: ready
spec: SPEC-0003
group: wifi
labels: [wifi, roaming]
depends_on: []
release: 0.3.0
created: 2026-12-30
updated: 2026-12-30
source: grill 2026-12-30
---

# ISSUE-0013: Roaming decision function, Candidate table and roaming Fields

Delivers the pure logic of SPEC-0003 (D2–D5, D7, D9; ADR-0004) with no driver calls, plus the Kconfig options and the `node/` Fields.

## Acceptance criteria
- [ ] Candidate table (`CONFIG_NODE_WIFI_CANDIDATES_MAX`, default 8): update from a scan result, smoothed RSSI, last seen, failed connects, switches; evicts the oldest unseen row when full; only Stored networks enter it.
- [ ] Decision function for: connect attempt (rank by RSSI, next on failure, retry after 10 s, Setup mode with no Stored network), Background scan result (switch rule of D4), failed switch (back to the previous Candidate, block the failed one for `hold_down`), and the next scan delay (normal / fast).
- [ ] 0 or 1 Stored network or `roam_enable` off: the decisions equal today's `node_wifi_next()`, never a scan.
- [ ] Kconfig per SPEC-0003 R3 with the defaults of D4; Fields `roam`, `roam_rssi`, `roam_hyst`, `roam_scan`, `roam_hold` under `node/` with the R3 ranges, smp-writable; the `node/` settings handler loads them.
- [ ] Unit tests per SPEC-0003 Testing strategy (decision cases and Field ranges).

## Test plan
twister `tests/unit` on `native_sim`; `samples/minimal` build.

## Notes for the agent
Time is passed in as an argument (ms uptime), so tests script it. Keep the function in its own file like `node_wifi_step.c`.

## Out of scope
Driver calls (ISSUE-0014), the page (ISSUE-0015).
