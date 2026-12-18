---
id: ISSUE-0008
type: issue
title: Release process, SBOM and SECURITY.md
status: ready
spec: SPEC-0001
group: core
labels: [release, cra]
depends_on: [ISSUE-0001]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0008: Release process, SBOM and SECURITY.md

Delivers the release path for the module, as part of SPEC-0001 (D8, C1).

## Acceptance criteria
- [ ] Tagging `vX.Y.Z` runs CI, checks that `VERSION` and the CHANGELOG heading match the tag, and creates a GitHub release with its CHANGELOG section.
- [ ] The module version is exposed as `NODE_VERSION_STRING` (from `VERSION`).
- [ ] `SECURITY.md`: how to report, which versions get fixes. Applications link to it.
- [ ] `docs/agents/development.md` describes how an Application's `west spdx` SBOM lists the module.

## Test plan
A dry-run tag on a fork or a `v0.0.1-rc.1` pre-release.

## Notes for the agent
Follow the release flow of zephyr-ha-led. Do not push tags without the owner's yes.

## Out of scope
Signing Application images.
