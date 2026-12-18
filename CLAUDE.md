# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project profile
- Type: iot (Zephyr module, consumed by Applications through `west.yml`)
- Git: main-direct; default branch `main`
- SemVer 2.0.0, tags `vX.Y.Z`, Conventional Commits. `v0.x` may break the C API (bump MINOR). From `v1.0.0` an API break is MAJOR. A wire-contract break (settings keys, MQTT topics, `unique_id`s, mDNS name, SMP port, HTTP routes; ADR-0003) is always MAJOR and needs an ADR.
- Commercial: internal (public on GitHub, Apache-2.0); not sold
- Docs language: English (talk to the owner in Polish)
- Consumers: zephyr-ha-led (`~/zephyrproject/apps/zephyr-ha-led`), zephyr-water-meter (`~/zephyrproject/apps/zephyr-water-meter`)

## Commands

Build, test, flash and release: `docs/agents/development.md`.

## Rules

- Commit directly to `main`. No AI attribution lines in commits.
- Docs follow DOCS-FORMAT (front matter, `docs/README.md` index, specs and issues numbered separately, `done-` prefix when finished). Every issue names its spec. Keep `CHANGELOG.md` and `GLOSSARY.md` in step; use the glossary terms.
- Kconfig prefix `NODE_`, C API prefix `node_`, public headers in `include/node/`.
- C: Zephyr style (tabs, 100 columns), SPDX `Apache-2.0` header, no dynamic allocation in module code, no secrets in logs.
- Every change to logic comes with a unit test in `tests/unit`; twister and the `samples/minimal` build must be green before a commit.
- The module holds no signing keys. Never call a dev-key build production-ready.
- Never commit or push failing or unverified work.
