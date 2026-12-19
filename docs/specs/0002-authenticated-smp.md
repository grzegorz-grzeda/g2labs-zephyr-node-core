---
id: SPEC-0002
type: spec
title: Authenticated SMP for FOTA and settings
status: draft
group: security
labels: [smp, fota, security, cra]
related: [SPEC-0001, arch/overview]
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18 Q16; zled ISSUE-0005
---

# SPEC-0002: Authenticated SMP for FOTA and settings

SMP over UDP has no authentication. Anyone who can reach port 1337 can upload an image or write allowed settings. Signed images and Downgrade prevention keep foreign code out, but not denial of service or a settings change. This spec takes over zled ISSUE-0005 for every Application on the Node core. It is a draft: the problem is recorded, nothing is decided yet.

## Problem

See the summary. Today's mitigations are network segmentation (SMP reachable only from the Main/admin Segment), signed images and Downgrade prevention (SPEC-0001 D16).

## Goals / Non-goals

To be settled in a `/grill`. Candidate options: SMP over DTLS, an SMP user-auth hook with a pre-shared token, or a window where SMP is enabled only after an action on the configuration page or the BOOT button.

## Users and stories
## Decisions
## Requirements
## Interfaces and contracts
## Testing strategy
## Rollout
## Acceptance criteria
## Risks / Open questions

- Credential redirect: settings over SMP never return a stored secret, but an unauthenticated client can write `host` and `user` (both `smp_writable`) to point the Node at a broker it controls. The Node then connects there with the stored MQTT password and hands it over (ISSUE-0006, ISSUE-0007). Options: authenticate SMP, drop `host`/`user` from the SMP allowlist, or clear the stored password when `host` changes over SMP. Decided in ISSUE-0007: host, port, user and the prefixes apply after a restart; the password is read for each connection (as zled); SMP `os reset` can still force it, so the threat stands until SMP is authenticated.

- Client tooling: `smpmgr` / `mcumgr` support for the chosen scheme.
