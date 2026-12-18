---
id: ISSUE-0004
type: issue
title: Configuration page and HTTP API registry
status: ready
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
- [ ] HTTP Basic admin auth, CSRF token, same-origin check, failed-login back-off. Open only on the setup AP before a password is set.
- [ ] Core tabs Status, Wi-Fi, MQTT, Firmware, Time. Application tabs and fields from descriptors, with per-field render/validate callbacks.
- [ ] Save validates every field and stores it. Secrets show only "set / not set". Restart if any `reboot_required` field changed.
- [ ] API token: make, show once, revoke. `node_api_register("/api/<name>", handler)` puts a handler behind the token check.
- [ ] `scripts/web_form.py` moved in.
- [ ] Unit tests: validation of each field type, CSRF rejection, a secret never rendered.

## Test plan
Unit on `native_sim` for render and validate (pure functions on a buffer). On device: `samples/minimal` page works on the setup AP and on the home network with a password.

## Notes for the agent
Origin: zled `web.c`. Keep the HTML/CSS output byte-compatible for the core tabs, since the owner knows the page. Read zled ADR-0003 (setup AP and page access).

## Out of scope
FOTA buttons beyond a placeholder Firmware tab (ISSUE-0005).
