---
id: ADR-0001
type: adr
title: Node core as a separate repo consumed as a west module
status: ready
related: [SPEC-0001]
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18 Q4
---

# ADR-0001: Node core as a separate repo consumed as a west module

## Context

zled and zephyr-water-meter have separate histories, releases and CHANGELOGs, and zephyr-intercom will follow. water-meter already uses a `west.yml` manifest. The shared code needs one home.

## Decision

The Node core lives in its own repo, `g2labs-zephyr-node-core`, with `zephyr/module.yml`, `Kconfig` and `CMakeLists.txt`. Each Application lists it in `west.yml` pinned to a tag `vX.Y.Z`. Rejected alternatives: a monorepo with all Applications (couples their releases) and a git submodule (west already manages modules and their revisions).

## Consequences

- An Application upgrades the core deliberately by bumping its pin. Two Applications can run different core versions.
- An API break needs a release here, then a pin bump and fixes in each Application.
- The module version shows up in the Application's SBOM and diagnostics.
