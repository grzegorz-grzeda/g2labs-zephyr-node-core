---
id: ISSUE-0014
type: issue
title: Wi-Fi scan, connect by Candidate and Background roaming
status: done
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
- [x] The `node-core` snippet sets `CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES=4`.
- [x] With 0/1 Stored network: the existing `CONNECT_STORED` path, unchanged, no scans in the log.
- [x] With 2+: scan before each connect attempt, connect by SSID + BSSID to the best Candidate, next one on failure, retry 10 s.
- [x] Background scan while connected on the normal / fast interval; a switch per the decision; a failed switch returns to the previous Candidate.
- [x] Deleting the connected network disconnects and selects again (D11), via a call the page can use.
- [x] Setup mode scans once before the AP comes up and keeps the results; a scan on request while the AP runs (D13).
- [x] Log: one line per switch (old → new SSID/BSSID, RSSI); never a password.
- [x] Diagnostics JSON adds `bssid` and the Stored network count (R5).
- [x] SPEC-0003 open questions on BSSID connect and the RSSI source answered here.

## Test plan
Unit tests stay green; `samples/minimal` build; on-device check is ISSUE-0016.

## Out of scope
The page (ISSUE-0015).

## Log
- 2026-12-30: `node_wifi.c` rewritten around the system work queue: the net_mgmt callback keeps the strongest `CONFIG_NODE_WIFI_SCAN_MAX` (10) scan results and queues link events; attempts, Background scans and switches run as work items under one lock. A switch is `NET_REQUEST_WIFI_DISCONNECT`, then the connect to the target on the disconnect event. A second network added while connected (`node_wifi_networks_changed()`) adopts the current link into Roaming at the next scan (`node_roam_adopt()`). `node_wifi_forget()` deletes a network and, when the link uses it, disconnects and selects again after 1 s. Setup mode scans for up to 8 s before the AP comes up. Diagnostics: `"bssid"` and `"networks"` after `"channel"`; `NODE_DIAG_JSON_MAX` 640 → 704 (worst case 682).
- Open questions of SPEC-0003: connect by BSSID works on the ESP32 driver (`params->bssid` sets `sta.bssid_set`; a connect while connected is `-EALREADY`, hence disconnect first). The current AP's RSSI comes from the scan; when the scan missed it, from `NET_REQUEST_WIFI_IFACE_STATUS`.
- Checked: unit tests 629/629, `samples/minimal` builds. Not checked on a device yet: ISSUE-0016.
- Review (2026-12-30): a scan ends after 10 s without `SCAN_DONE` (the 5-event net_mgmt queue can drop it with many APs); before, `scanning` stayed set and the Node with 2+ networks never tried again. Not yet seen on a device: ISSUE-0016.
