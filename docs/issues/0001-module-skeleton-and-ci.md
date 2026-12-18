---
id: ISSUE-0001
type: issue
title: Module skeleton, samples/minimal and CI
status: ready
spec: SPEC-0001
group: core
labels: [build, ci]
release: 0.1.0
created: 2026-12-18
updated: 2026-12-18
source: grill 2026-12-18
---

# ISSUE-0001: Module skeleton, samples/minimal and CI

Delivers an empty but buildable west module with CI, as part of SPEC-0001. Nothing functional moves yet.

## Acceptance criteria
- [ ] `zephyr/module.yml`, `Kconfig` (menu `NODE`), `CMakeLists.txt`, `west.yml` (Zephyr revision as zephyr-water-meter pins today), `VERSION` `0.0.0`, `README.md`, `SECURITY.md`, `CLAUDE.md`, `.editorconfig`, `.gitignore`.
- [ ] `samples/minimal` builds for `esp32c6_devkitc/esp32c6/hpcore` with sysbuild and MCUboot, in CI.
- [ ] `tests/unit` runs under twister on `native_sim` in CI, with one placeholder test.
- [ ] CI is GitHub Actions on push and PR, with the same container and Zephyr revision as the Applications.
- [ ] `docs/agents/development.md`: build, test, flash and release commands.

## Test plan
CI run green. A local `west build -b esp32c6_devkitc/esp32c6/hpcore samples/minimal --sysbuild` succeeds.

## Notes for the agent
Copy the CI setup and `.editorconfig` from zephyr-ha-led. Read zephyr-ha-led `docs/agents/development.md` for its build commands. Do not create the GitHub repo or push without the owner's yes.

## Out of scope
Any code from the Applications.
