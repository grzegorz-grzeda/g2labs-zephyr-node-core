---
id: ISSUE-0004
type: issue
title: Configuration page and HTTP API registry
status: done
spec: SPEC-0001
group: core
labels: [web, security]
depends_on: [ISSUE-0003]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0004: Configuration page and HTTP API registry

Delivers the Configuration page skeleton with core tabs and Application tabs drawn from Field descriptors, and the API token, as part of SPEC-0001.

## Acceptance criteria
- [x] HTTP Basic admin auth, CSRF token, same-origin check, failed-login back-off. Open without a password only to setup-AP clients while no admin password is set; with a password set, setup-AP clients log in like everyone else (stricter than zled).
- [x] Core tabs Status, Wi-Fi, MQTT, Time, Firmware, Access (Application tabs between MQTT and Time). Application tabs and fields from descriptors, with per-field render/validate callbacks.
- [x] Save validates every field and stores it. Secrets show only "set / not set". A successful save restarts the Node after 2 s, as zled.
- [x] API token: make, show once, revoke. `NODE_API_DEFINE(id, "/api/<name>", methods, handler)` puts a handler behind the token check; `NODE_WEB_ACTION_DEFINE` adds page buttons.
- [x] `scripts/web_form.py` moved in.
- [x] Unit tests: validation of each field type, CSRF rejection, a secret never rendered.

## Test plan
Unit on `native_sim` for render and validate (pure functions on a buffer). On device: `samples/minimal` page works on the setup AP and on the home network with a password.

## Notes for the agent
Origin: zled `web.c`. Keep the HTML/CSS output byte-compatible for the core tabs, since the owner knows the page. Read zled ADR-0003 (setup AP and page access).

## Out of scope
FOTA buttons beyond a placeholder Firmware tab (ISSUE-0005).

## Evidence
- Unit (twister, ASan + UBSan): 341/341; `tests/web` (101 tests): field and page goldens copied from zled's render code, validation messages, save plan, access and API decisions, per-route API state machine, JSON errors.
- CSRF and same-origin rejection are tested at the `form` seam (`tests/unit` test_form.c); the `/save` wiring is kernel-bound and covered by review.
- `samples/minimal` builds with the page (FLASH 950644 B) and with `CONFIG_NODE_WEB=n` (939220 B).
- Review: 3 rounds, both security findings fixed.
- **Manual check pending:** page, login back-off, token page and a save-and-restart on a device (ISSUE-0009, `iot-11`).
