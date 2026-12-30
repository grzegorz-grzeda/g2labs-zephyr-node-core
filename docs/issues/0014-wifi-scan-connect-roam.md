---
id: ISSUE-0014
type: issue
title: Wi-Fi scan, connect by Candidate and Background roaming
status: ready
spec: SPEC-0003
group: wifi
labels: [wifi, roaming]
depends_on: [ISSUE-0013]
release: 0.3.0
created: 2026-12-30
updated: 2026-12-30
source: grill 2026-12-30
---

# ISSUE-0014: Wi-Fi scan, connect by Candidate and Background roaming

Wires the ISSUE-0013 decisions to Zephyr Wi-Fi management in `node_wifi.c` and `node_provision.c`, as part of SPEC-0003 (D1–D4, D9, D13).

## Acceptance criteria
- [ ] The `node-core` snippet sets `CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES=4`.
- [ ] With 0/1 Stored network: the existing `CONNECT_STORED` path, unchanged, no scans in the log.
- [ ] With 2+: scan before each connect attempt, connect by SSID + BSSID to the best Candidate, next one on failure, retry 10 s.
- [ ] Background scan while connected on the normal / fast interval; a switch per the decision; a failed switch returns to the previous Candidate.
- [ ] Deleting the connected network disconnects and selects again (D11), via a call the page can use.
- [ ] Setup mode scans once before the AP comes up and keeps the results; a scan on request while the AP runs (D13).
- [ ] Log: one line per switch (old → new SSID/BSSID, RSSI); never a password.
- [ ] Diagnostics JSON adds `bssid` and the Stored network count (R5).
- [ ] SPEC-0003 open questions on BSSID connect and the RSSI source answered here.

## Test plan
Unit tests stay green; `samples/minimal` build; on-device check is ISSUE-0016.

## Out of scope
The page (ISSUE-0015).
