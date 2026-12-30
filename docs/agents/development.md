---
id: agent/development
type: agent
title: Build, test, flash and release the module
status: ready
group: workflow
related: [SPEC-0001, ISSUE-0001, ISSUE-0008]
created: 2026-12-18
updated: 2026-12-30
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

# the same with MQTT (CONFIG_NODE_MQTT, samples/minimal/mqtt.conf; app image only under sysbuild)
west build -p -b esp32c6_devkitc/esp32c6/hpcore --sysbuild $M/samples/minimal -d $M/build -- -DZEPHYR_EXTRA_MODULES=$M -DEXTRA_CONF_FILE=mqtt.conf

# unit tests on native_sim (ASan + UBSan)
west twister -T $M/tests -p native_sim/native/64 --inline-logs --enable-ubsan -O $M/twister-out -x ZEPHYR_EXTRA_MODULES=$M

# flash the sample (USB): MCUboot + app
west flash -d $M/build
```

The sample logs `node core <version>` at boot. Check the board first (`esptool --port /dev/ttyACM0 read-mac`): the Nodes in the field (zled, water-meter) must not get the sample.

## Application prerequisites (FOTA)

- A `VERSION` file in the Application (HTTP FOTA compares image versions; the build fails without `zephyr/app_version.h`).
- Signing key: `SB_CONFIG_BOOT_SIGNATURE_KEY_FILE="<path>"` in the Application's `sysbuild.conf`, an ECDSA P-256 key (home-network ADR-0007). Nothing else: the module's sysbuild hooks make MCUboot the bootloader and add `CONFIG_MCUBOOT_DOWNGRADE_PREVENTION=y`.
- The module's `mcuboot.conf` is applied after the Application's `sysbuild/mcuboot.conf`, so its values win. To change one, turn all module defaults off with `SB_CONFIG_NODE_MCUBOOT_DEFAULTS=n` and set them yourself.
- With MCUboot's default (dev) key the CMake step warns and diagnostics carry `"devkey":true`. Release images are built with the release key, never re-signed afterwards (the flag is set at build time).
- `CONFIG_NODE_FOTA_SMP=n` removes the SMP server; `CONFIG_NODE_FOTA_HTTP=n` the HTTP pull.

## Settings over SMP

`CONFIG_NODE_SMP_SETTINGS` (default y with `CONFIG_NODE_FOTA_SMP`) adds MCUmgr's settings group. Only a write of `app/<key>` (`node/<key>` for a Field with `NODE_FF_NODE_KEY`) of a Field flagged `NODE_FF_SMP_WRITABLE` is allowed; a secret never is (`NODE_FIELD_SECRET` with the flag fails the build, a hand-written descriptor is refused at run time). The value is checked with the Field's own rules, stored and applied at once (`node_config_set()`, `on_change`). Reads, deletes, loads, saves and commits are refused. A refusal is `MGMT_ERR_EACCESSDENIED` (rc 13); the reason ("not writable over SMP", "not 1-65535", ...) is in the Node's log only, as the Zephyr pin cannot send it to the client.

- `scripts/smp_setting.py <host> <key> <value> [--reset]` writes one (needs `pip install smpclient`); a bare key is `app/<key>`, a module Field under `node/` needs its full name (`node/roam_rssi`).
- On device: `scripts/smp_setting.py <node> port 1884` succeeds and `node config get port` shows 1884 without a restart; a read of `app/port` (smpclient `ReadSetting`) is refused with rc 13.

## On-device FOTA checks

1. HTTP pull: put the signed image on a web server, set `fw_url` (page or `node fota url <url>`), press "Update now" or run `node fota`; check the version after the restart.
2. SMP: `smpmgr --ip <node> upgrade zephyr.signed.bin`.
3. Rollback: install a new image (HTTP pull or SMP) while the Wi-Fi AP is up, then switch the AP off before the Node restarts into it, so the new image never confirms; after 5 min the Node reboots into the previous image.

## Release

The tag is pushed by the owner only; an agent prepares steps 1 and 2 and stops there.

1. Bump `VERSION` (SemVer 2.0.0, contract in `CLAUDE.md`; `EXTRAVERSION = rc.1` for a `-rc.1` pre-release) and move `[Unreleased]` in `CHANGELOG.md` under `## [X.Y.Z] - YYYY-MM-DD` (the full version: `## [0.1.0-rc.1] - ...` for a pre-release). Commit.
2. Check locally, then wait for CI green on `main` (sample build, SBOM, unit tests, release check tests):
   ```bash
   python3 -m unittest discover -s scripts/tests
   python3 scripts/release_check.py vX.Y.Z --notes /tmp/notes.md   # the release notes it will use
   ```
3. Owner: `git tag vX.Y.Z && git push origin vX.Y.Z`.
4. CI on the tag runs `build` and `test` as on `main`, then the `release` job (the only job with `contents: write`). `scripts/release_check.py` stops the release if the tag is not `vMAJOR.MINOR.PATCH[-pre]`, `VERSION` differs, or the CHANGELOG section is missing, undated, duplicated or has no `- ` entry. Otherwise `gh release create --verify-tag` publishes the release with that section as notes (a tag with `-` is marked pre-release) and `sbom-vX.Y.Z.spdx.tar.gz` attached.
5. Bump the tag in each Application's `west.yml` that should take it, and release that Application.

Recommended (owner, GitHub **Settings → Rules → Rulesets**): a tag ruleset on `refs/tags/v*` that restricts creation, update and deletion to the owner (bypass list) and blocks force-updates, so a release tag cannot be moved or made by anyone else.

A failed release check leaves no GitHub release: fix `VERSION`/`CHANGELOG.md` on `main`, then the owner deletes the tag (`git push origin :refs/tags/vX.Y.Z`) and tags again. Dry run: a `v0.0.1-rc.1` pre-release on a fork.

## SBOM

The `node-core` snippet sets `CONFIG_BUILD_OUTPUT_META=y`, so a build that uses it has already queried the CMake file API and `west spdx` needs no `--init`:

```bash
west spdx -d build/<image> -s build/spdx   # sysbuild: the Application's image dir, e.g. build/minimal
```

Each module release carries this SBOM for `samples/minimal`. An Application's own SBOM lists the module like any west module (checked on the Zephyr pin with a local `samples/minimal` build, 2026-12-19):

- `zephyr.spdx`: package `g2labs-zephyr-node-core-sources` (purpose SOURCE) with the compiled `src/*.c` files, `PackageDownloadLocation: git+https://github.com/grzegorz-grzeda/g2labs-zephyr-node-core.git@<commit>`, `PackageVersion: <commit>`, `PackageSupplier: Organization: grzegorz-grzeda`, PURL `pkg:github/grzegorz-grzeda/g2labs-zephyr-node-core@<commit>`, `PackageLicenseInfoFromFiles: Apache-2.0`.
- `modules-deps.spdx`: reference package `g2labs-zephyr-node-core-deps` with the same commit, `DEPENDENCY_OF` Zephyr; the sources package is its `VARIANT_OF`.
- `build.spdx`: package `node_core` (`libnode-core.a`) `GENERATED_FROM` those source files.

The version field is the module's **commit**, not the `vX.Y.Z` tag: Zephyr's SPDX walker reads tags only for Zephyr itself. A release tag names exactly one commit (`git rev-parse vX.Y.Z^{commit}`; `git tag --points-at <commit>` in the module checkout goes back), and the running firmware reports the version as `"node"` in diagnostics and `node_core` on the Firmware entity (`NODE_VERSION_STRING` from `VERSION`). Suffixes on the commit (from `zephyr/scripts/zephyr_module.py`): `-dirty` means the module tree had uncommitted changes; `-off` means the checkout is not what the Application's `west.yml` pins (another commit than `manifest-rev`, or another remote URL), e.g. after a local `git checkout` without `west update`. Never ship a build with either suffix.
