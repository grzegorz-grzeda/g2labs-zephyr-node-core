---
id: agent/development
type: agent
title: Build, test, flash and release the module
status: ready
group: workflow
related: [SPEC-0001, ISSUE-0001]
created: 2026-12-18
updated: 2026-12-18
source: ISSUE-0001
---

# Build, test, flash and release the module

Commands for working on the Node core: the `samples/minimal` build for the ESP32-C6, the unit tests on `native_sim`, flashing the sample and the release steps. CI (`.github/workflows/build.yml`) runs the same build and tests on every push and pull request.

## Environment

- West T2 workspace `~/zephyrproject`, venv `~/zephyrproject/.venv`, SDK `~/zephyr-sdk-1.0.1` (`ZEPHYR_SDK_INSTALL_DIR`).
- Zephyr is pinned in `west.yml` to the same commit as the Applications. `name-allowlist` must keep `tf-psa-crypto`: mbedtls fails without it.
- `west blobs fetch hal_espressif` once per workspace (Wi-Fi blobs).
- The local workspace's manifest is Zephyr's, so it does not know this module: pass `ZEPHYR_EXTRA_MODULES` (sysbuild forwards it to the images). In CI the module is the manifest repo (`west init -l g2labs-zephyr-node-core`), and west lists it as a module by itself: no extra argument there.

## Commands

```bash
cd ~/zephyrproject && source .venv/bin/activate && export ZEPHYR_SDK_INSTALL_DIR=~/zephyr-sdk-1.0.1
M=~/projects/g2labs-zephyr-node-core

# samples/minimal for the board, MCUboot + app via sysbuild
west build -p -b esp32c6_devkitc/esp32c6/hpcore --sysbuild $M/samples/minimal -d $M/build -- -DZEPHYR_EXTRA_MODULES=$M

# unit tests on native_sim (ASan + UBSan)
west twister -T $M/tests -p native_sim/native/64 --inline-logs --enable-ubsan -O $M/twister-out -x ZEPHYR_EXTRA_MODULES=$M

# flash the sample (USB): MCUboot + app
west flash -d $M/build
```

The sample logs `node core <version>` at boot. Check the board first (`esptool --port /dev/ttyACM0 read-mac`): the Nodes in the field (zled, water-meter) must not get the sample.

## Release

1. Bump `VERSION` (SemVer contract in `CLAUDE.md`), move `[Unreleased]` in `CHANGELOG.md` under the new version.
2. CI green on `main`: sample build and unit tests.
3. `git tag vX.Y.Z && git push origin main vX.Y.Z`.
4. Bump the tag in each Application's `west.yml` that should take it, and release that Application.

The release job (tag check, GitHub release, SBOM) comes with ISSUE-0008.
