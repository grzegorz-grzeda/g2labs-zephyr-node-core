---
id: ISSUE-0016
type: issue
title: On-device roaming check and release
status: needs-info
spec: SPEC-0003
group: wifi
labels: [release, wifi]
depends_on: [ISSUE-0015]
release: 0.3.0
created: 2026-12-30
updated: 2026-12-30
source: grill 2026-12-30
---

# ISSUE-0016: On-device roaming check and release

Closes SPEC-0003 with the on-device checks and the MINOR tag.

## Acceptance criteria
- [ ] Bench Node, 2 Stored networks (or 2 APs with one SSID): connects to the stronger at boot; switches after the near AP is turned off; returns per the rule once it is back; no flapping over 1 h (log).
- [ ] Bench Node with 1 network: no scans in the log, same behaviour as `v0.1.x`.
- [ ] Setup mode: the network list shows on the first page load; adding 2 networks there works.
- [ ] Results recorded in this issue's log; CHANGELOG moved under the version; tag (next MINOR, `v0.3.0` if ISSUE-0010 released `v0.2.0` first).
- [ ] SPEC-0003 renamed `done-` with `status: done`.

## Notes for the agent
Bench board only with a dev-key build. Field Nodes get it through zled's own release, not here.

## Log
- 2026-12-30: ISSUE-0013..0015 and the review fixes are on `main` (f5c766f): unit tests 637/637, `samples/minimal` builds with and without MQTT. Waiting on the owner: the checks above need a bench board with a dev-key build and two APs, one of which is switched off by hand. Not tagged: ISSUE-0010 holds `v0.2.0` and is not released yet.
