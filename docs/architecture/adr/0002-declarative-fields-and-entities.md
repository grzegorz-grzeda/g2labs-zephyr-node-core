---
id: ADR-0002
type: adr
title: Settings and HA entities declared as descriptor tables
status: ready
related: [SPEC-0001, arch/overview]
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18 Q3, Q9, Q15
---

# ADR-0002: Settings and HA entities declared as descriptor tables

## Context

In zled and water-meter, one setting is written four times: a struct member, a branch in the settings handler, a form field with its validation, and an entry in the SMP writable list. Home Assistant entities are hand-built JSON strings. This is where the two copies drift most (`config.c`, `web.c`, `mqtt_ha.c`).

## Decision

An Application declares a table of **Field descriptors**: key, type, limits, Kconfig default, label, tab and flags (`secret`, `smp_writable`, `reboot_required`). The module derives load/clamp/save, form rendering, validation, shell commands and the SMP allowlist from it. A `secret` field with `smp_writable` fails the build. Home Assistant entities are declared as **Entity descriptors**: component, name, device class, unit, state getter and command handler. The module derives Discovery, subscriptions and publishing from them.

Escape hatches: a per-field render/validate callback, and a raw Discovery JSON hook for entities the descriptors cannot express (zled's light with effects). Rejected alternative: per-tab callbacks with helper functions only, which keeps the duplication inside each Application.

## Consequences

- Adding a setting or entity is one table row. Security properties (secrets never exported) are enforced in one place.
- The descriptor format is an API. Changing it is a breaking change (SemVer).
- The format grows only when a second Application needs a feature, so it does not become a framework.
