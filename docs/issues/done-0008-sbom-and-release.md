---
id: ISSUE-0008
type: issue
title: Release process, SBOM and SECURITY.md
status: done
spec: SPEC-0001
group: core
labels: [release, cra]
depends_on: [ISSUE-0001]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-19
source: grill 2026-12-18
---

# ISSUE-0008: Release process, SBOM and SECURITY.md

Delivers the release path for the module, as part of SPEC-0001 (D8, C1).

## Acceptance criteria
- [x] Tagging `vX.Y.Z` runs CI, checks that `VERSION` and the CHANGELOG heading match the tag, and creates a GitHub release with its CHANGELOG section. (2026-12-19: tag `v0.1.0` on `870f217`, run 50484920746: test, build, release success; release `v0.1.0` with `sbom-v0.1.0.spdx.tar.gz`)
- [x] The module version is exposed as `NODE_VERSION_STRING` (from `VERSION`).
- [x] `SECURITY.md`: how to report, which versions get fixes. Applications link to it.
- [x] `docs/agents/development.md` describes how an Application's `west spdx` SBOM lists the module.

## Test plan
A dry-run tag on a fork or a `v0.0.1-rc.1` pre-release.

## Notes for the agent
Follow the release flow of zephyr-ha-led. Do not push tags without the owner's yes.

## Out of scope
Signing Application images.

## Evidence
- `scripts/release_check.py` (tag SemVer, `VERSION`, one dated CHANGELOG section with a `- ` entry, `--notes`): 19 unit tests in `scripts/tests/test_release_check.py` (ok; pre-releases `rc.1`, `alpha-1.0a`, `0a`, `x.7.z.92`; tag/VERSION mismatch incl. `EXTRAVERSION = rc1` vs `-rc.1`; missing/undated/impossible-date/duplicate heading; empty section and section without an entry; 11 malformed tags incl. a trailing newline and `v1.0.0-1.01`; malformed `VERSION` lines (also a `FATAL_ERROR` in `CMakeLists.txt`); Unreleased only; notes stop at the next `## [` and at link definitions; no notes file on failure; missing `PATCHLEVEL`); CI runs them in the `test` job. On the repo today: `v0.1.0` fails with "VERSION says 0.0.0, tag is v0.1.0".
- Workflow `release` job on `v*` tags, `needs: [build, test]`, `contents: write` on that job only; `build` makes and uploads the SPDX SBOM of `samples/minimal` (`sbom-<tag>` on tags, `sbom-<12-char SHA>` otherwise; checked locally with `GITHUB_REF_NAME=12/merge`) and fails unless `build.spdx` has `PackageName: node_core` and `zephyr.spdx` lists `./src/node_*` files. actionlint clean.
- `NODE_VERSION_STRING`: `CMakeLists.txt` parses `VERSION` (incl. `EXTRAVERSION`) into it; `node_version()` returns it; `tests/unit` `test_version` compares it with `VERSION` read by the test's own CMake; diagnostics `"node"` and the Firmware entity's `node_core` attribute carry it (ISSUE-0003, ISSUE-0007).
- Local `west spdx` of `samples/minimal`: `g2labs-zephyr-node-core-sources` and `-deps` packages, version = module commit (details in `docs/agents/development.md` "SBOM").
- **Pending (owner):** the test plan's tag dry run (`v0.0.1-rc.1` on a fork, or the first real tag); tags are pushed by the owner only.
