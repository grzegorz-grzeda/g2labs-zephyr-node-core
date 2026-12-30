---
id: ISSUE-0015
type: issue
title: Wi-Fi networks card, scan list and roaming settings on the Configuration page
status: done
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
- [x] Wi-Fi tab: a networks card listing up to 4 Stored networks with SSID, signal and status (connected / visible / not visible) and Add / Edit / Delete; the full list hides Add.
- [x] Edit: an empty password keeps the stored one; an SSID change is delete + add; a password is never sent to the browser (only "set" / "none").
- [x] Scan button lists visible networks (SSID, signal, open / secured) and a click fills the SSID; in Setup mode the list is there on the first load (pre-scan).
- [x] Roaming Fields as a card on the Wi-Fi tab (from their descriptors).
- [x] Status tab: current SSID, BSSID, RSSI and the Candidate table.
- [x] Same auth, CSRF and same-origin checks as `/save`: no new route; the Scan button is `act=wifi_scan` on `/save` (SPEC-0003 Interfaces).
- [x] Unit tests for the network form (empty password keeps, SSID change, delete of the last network, length checks); `scripts/web_form.py` handles the new forms.

## Test plan
twister; `samples/minimal` build; the page in a browser against a flashed sample.

## Out of scope
New HA entities (SPEC-0003 D6).

## Log
- 2026-12-30: Wi-Fi tab with `NODE_WEB_NETS_MAX` (= `CONFIG_WIFI_CREDENTIALS_MAX_ENTRIES`, 4) rows. Row 0 keeps zled's names `ssid`/`wpass`, later rows `ssid1`… Each row has a hidden `wold`: the name it showed. `node_web_wifi_plan()` turns the rows into deletes, then stores. A form without `wold` (an older page or script) replaces every Stored network, as before. Add/Edit/Delete is done through the rows: a cleared name deletes, an empty row adds, so the Add button is not needed. The SSID fields offer the scan list (`<datalist>`), so no script fills them. "Visible networks" card with the Scan button: it waits up to 8 s for the scan, then 303 back to the tab. The roaming Fields are now on the Wi-Fi tab (group tab "Wi-Fi"). On the Status tab: an "Access points" table (current marked ●). `CONFIG_NODE_WEB_PAGE_MAX` 16384 → 24576: with full lists the test page needs 20.6 KiB.
- Deviation from SPEC-0003 D11: saving the page restarts the Node, as every save does. So a network added, renamed or deleted on the page takes effect after the restart, with a fresh selection, and not in place. `node_wifi_forget()`/`node_wifi_networks_changed()` from ISSUE-0014 were dropped as unused. Networks added from the shell (`wifi cred add`) are used on the next attempt.
- Checked: unit tests 635/635 (new `test_wifi_rows.c`; render tests for the rows, the lists and the page size); `scripts/web_form.py` posts the new rows unchanged; `samples/minimal` builds with and without MQTT. Not checked in a browser on a device yet: ISSUE-0016.
- Review (2026-12-30): `FORM_MAX_FIELDS` 40 → 64 (the core page posts up to 44 pairs; test `test_full_form_fits_the_parser`). An older form naming a stored network without a password keeps it. `scripts/smp_setting.py` takes `node/<key>` (test in `scripts/tests`).
