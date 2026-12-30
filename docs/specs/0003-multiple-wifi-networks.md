---
id: SPEC-0003
type: spec
title: Multiple Wi-Fi networks with signal-based roaming
status: ready
group: wifi
labels: [wifi, roaming, web]
related: [ADR-0004, ADR-0003, SPEC-0001, arch/overview]
created: 2026-12-30
updated: 2026-12-30
source: grill 2026-12-30 Q1–Q15, plus the Setup mode pre-scan added at the end
---

# SPEC-0003: Multiple Wi-Fi networks with signal-based roaming

A Node holds up to 4 Stored networks and stays connected through the access point with the best signal. The Configuration page lists, adds, edits and removes networks, and shows the networks it can see.

## Problem

The module stores more than one network only in theory (`wifi_credentials`, 2 entries by default), the Configuration page edits only the first one, and Zephyr's `CONNECT_STORED` tries the entries in list order without looking at the signal. A Node placed between two access points stays on the weak one until it drops.

## Goals / Non-goals

Goals:
- Up to 4 Stored networks, entered and edited on the Configuration page.
- Connect to the strongest visible Candidate, and switch to a clearly better one while connected (ADR-0004).
- Roaming settings with Kconfig defaults, editable on the page and over SMP.
- Behaviour unchanged for Nodes with 0 or 1 Stored network.

Non-goals:
- WPA3/SAE and enterprise networks. As today: an empty password means an open network, otherwise WPA2-PSK.
- 802.11k/v/r and fast roaming.
- Manual network priorities. Only the signal decides.
- Telemetry history or new Home Assistant entities (`rssi` and `ssid` diagnostics already exist).

## Users and stories

- As the owner, I add a second network for a Node that sits between two access points, and the Node uses the stronger one.
- As the owner, in Setup mode I pick my network from a list instead of typing the SSID.
- As the owner, I see on the Status tab which network and AP the Node uses, and what it sees.

## Decisions

| # | Decision | Source |
|---|---|---|
| D1 | Stored networks stay in Zephyr `wifi_credentials` (settings backend). The module raises `CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES` to 4 in its snippet; an Application may change it. No migration for deployed Nodes. | grill Q1 |
| D2 | 0 or 1 Stored network: the old path (`CONNECT_STORED`, retry 10 s, no scans). 2 or more: scan, rank the known visible Candidates by RSSI, connect to the best by SSID and BSSID, on failure the next one, then retry 10 s. | grill Q2, ADR-0004 |
| D3 | A Candidate is SSID + BSSID, so the Node also moves between APs of the same SSID. | grill Q3 |
| D4 | Roaming rule while connected (2+ Candidates): Background scan every `scan_interval` (300 s), every `CONFIG_NODE_WIFI_ROAM_FAST_SCAN_S` (60 s) while weak. Switch when the current smoothed RSSI < `roam_threshold` (−70 dBm), a Candidate ≥ current + `hysteresis` (8 dB), for `CONFIG_NODE_WIFI_ROAM_CONFIRM_SCANS` (2) scans in a row, and ≥ `hold_down` (600 s) since the last switch. A failed switch returns to the previous Candidate and blocks the failed one for `hold_down`. | grill Q4, ADR-0004 |
| D5 | Telemetry in RAM only, up to `CONFIG_NODE_WIFI_CANDIDATES_MAX` (8) rows: last RSSI, smoothed RSSI, last seen, failed connects, switches. Shown on the page and in the log. | grill Q5 |
| D6 | No new Home Assistant entities; `rssi` and `ssid` stay. BSSID only on the page and in the log. | grill Q6, Q11 |
| D7 | `roam_enable`, `roam_threshold`, `hysteresis`, `scan_interval`, `hold_down` are Fields under `node/`, smp-writable, defaults from Kconfig. Confirm scans and the fast interval are Kconfig only. | grill Q7 |
| D8 | Configuration page: a Wi-Fi networks card with the Stored networks (SSID, signal, connected / visible / not visible), Add / Edit / Delete, and a Scan button whose results fill the SSID. An empty password on edit keeps the stored one. | grill Q8 |
| D9 | No Candidate visible: retry forever, as today. Setup mode only when no network is stored. | grill Q9 |
| D10 | Saving networks uses the same protection as today's Wi-Fi field. Passwords never go back to the browser (only "set" / "none") and never reach the log. | grill Q12 |
| D11 | Changing an SSID = delete + add. Adding a network while connected does not disconnect; it joins the next scan. Deleting the connected network disconnects and selects again. Deleting the last one opens Setup mode on the next attempt, as today. | grill Q13 |
| D12 | Open (empty password) or WPA2-PSK, as today. | grill Q14 |
| D13 | Setup mode scans once before the AP comes up and keeps the result, so the page shows the visible networks at once. The Scan button refreshes it; a phone on the setup AP may lose the link for about 2 s. | grill Q15, owner addition |
| D14 | MINOR release (new Fields only, no wire-contract break). | grill Q10 |

## Requirements

Functional:
- R1 Selection and roaming per D2–D4 and D9, as a pure decision function plus a thin Wi-Fi driver layer.
- R2 Candidate table per D5, filled from every scan (boot, Background, Setup mode, Scan button).
- R3 Fields per D7. Ranges: `roam_threshold` −90…−50 dBm, `hysteresis` 3…20 dB, `scan_interval` 60…3600 s, `hold_down` 60…3600 s. Kconfig: `CONFIG_NODE_WIFI_ROAM` (default y), `CONFIG_NODE_WIFI_ROAM_THRESHOLD`, `_HYSTERESIS`, `_SCAN_S`, `_HOLD_DOWN_S`, `_FAST_SCAN_S`, `_CONFIRM_SCANS`, `CONFIG_NODE_WIFI_CANDIDATES_MAX`.
- R4 Configuration page per D8, D10, D11, D13; the roaming Fields as a card on the Wi-Fi tab; the Candidate table on the Status tab.
- R5 Diagnostics JSON adds `bssid` and the number of Stored networks; the `rssi`/`ssid` HA sensors are unchanged.

Non-functional:
- N1 No dynamic allocation. RAM for the Candidate table and scan buffer under 1 KiB.
- N2 No Background scan at all with 0 or 1 Stored network or `roam_enable` off.

Security:
- S1 Wi-Fi passwords stay Secret fields: not on the page, not over SMP, not in diagnostics or logs (SPEC-0001 S1).

## Interfaces and contracts

- Settings: Zephyr `wifi_credentials` keys unchanged; new Field keys under `node/` (`roam`, `roam_rssi`, `roam_hyst`, `roam_scan`, `roam_hold`; ≤ `NODE_FIELD_KEY_MAX`). Exact names fixed in ISSUE-0013.
- HTTP: new routes on the Configuration page for the network list, scan and network save/delete. Names fixed in ISSUE-0015; existing routes unchanged (ADR-0003).
- C API: `include/node/wifi.h` gets the decision types and function (ISSUE-0013); `node_wifi_next()` stays for the 0/1 path.

## Testing strategy

- Unit (`native_sim`): the decision function with scripted scans: best-RSSI pick, fallback order, hysteresis, confirm scans, hold-down, blacklist after a failed switch, 0/1-network path unchanged, table eviction. Field ranges and defaults. Network form parsing (empty password keeps, SSID change = delete + add).
- Build: `samples/minimal` for `esp32c6_devkitc/esp32c6/hpcore`.
- On-device (manual, recorded in ISSUE-0016): a Node with 2 Stored networks (or 2 APs with one SSID) picks the stronger at boot, switches when the near AP is turned off and back, never flaps over an hour; a Node with 1 network shows no scans in the log; Setup mode lists networks on the first page load.

## Rollout

1. ISSUE-0013 → ISSUE-0014 → ISSUE-0015, then ISSUE-0016 tags the next MINOR (after ISSUE-0010's `v0.2.0`, so `v0.3.0` unless the order changes).
2. zled pins the tag; `iot-06` / `iot-11` update over FOTA (still one network each, so no change in behaviour); home-network Node docs updated by the owner's session.

## Acceptance criteria

- [ ] ISSUE-0013 … ISSUE-0016 done.
- [ ] A Node with 1 Stored network behaves as on `v0.1.x` (no scans, same keys).
- [ ] A Node with 2+ networks connects to and roams to the strongest Candidate per D4, verified on a device.
- [ ] The Configuration page adds, edits, deletes and scans networks; Setup mode shows the list on the first load.
- [ ] CI green.

## Risks / Open questions

- Scan disruption on ESP32-C6 (single radio): if MQTT or the Application suffers, raise the default `scan_interval` or scan only while weak.
- Connect by BSSID through Zephyr's `wifi_connect_req_params.bssid` on the ESP32 driver: to be checked in ISSUE-0014; fallback is connect by SSID only (then the driver picks the AP).
- RSSI of the current AP while connected: from `NET_REQUEST_WIFI_IFACE_STATUS` versus from the scan; ISSUE-0014 picks one and the smoothing uses it.
