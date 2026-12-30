---
id: ISSUE-0015
type: issue
title: Wi-Fi networks card, scan list and roaming settings on the Configuration page
status: ready
spec: SPEC-0003
group: web
labels: [web, wifi]
depends_on: [ISSUE-0014]
release: 0.3.0
created: 2026-12-30
updated: 2026-12-30
source: grill 2026-12-30
---

# ISSUE-0015: Wi-Fi networks card, scan list and roaming settings on the Configuration page

The page half of SPEC-0003 (D8, D10, D11, D13): the owner manages the Stored networks in the browser.

## Acceptance criteria
- [ ] Wi-Fi tab: a networks card listing up to 4 Stored networks with SSID, signal and status (connected / visible / not visible) and Add / Edit / Delete; the full list hides Add.
- [ ] Edit: an empty password keeps the stored one; an SSID change is delete + add; a password is never sent to the browser (only "set" / "none").
- [ ] Scan button lists visible networks (SSID, signal, open / secured) and a click fills the SSID; in Setup mode the list is there on the first load (pre-scan).
- [ ] Roaming Fields as a card on the Wi-Fi tab (from their descriptors).
- [ ] Status tab: current SSID, BSSID, RSSI and the Candidate table.
- [ ] Same auth, CSRF and same-origin checks as `/save`; new routes named here and added to SPEC-0003 Interfaces.
- [ ] Unit tests for the network form (empty password keeps, SSID change, delete of the last network, length checks); `scripts/web_form.py` handles the new forms.

## Test plan
twister; `samples/minimal` build; the page in a browser against a flashed sample.

## Out of scope
New HA entities (SPEC-0003 D6).
