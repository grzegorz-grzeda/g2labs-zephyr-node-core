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

`CONFIG_NODE_SMP_SETTINGS` (default y with `CONFIG_NODE_FOTA_SMP`) adds MCUmgr's settings group. Only a write of `app/<key>` of a Field flagged `NODE_FF_SMP_WRITABLE` is allowed; a secret never is (`NODE_FIELD_SECRET` with the flag fails the build, a hand-written descriptor is refused at run time). The value is checked with the Field's own rules, stored and applied at once (`node_config_set()`, `on_change`). Reads, deletes, loads, saves and commits are refused. A refusal is `MGMT_ERR_EACCESSDENIED` (rc 13); the reason ("not writable over SMP", "not 1-65535", ...) is in the Node's log only, as the Zephyr pin cannot send it to the client.

- `scripts/smp_setting.py <host> <key> <value> [--reset]` writes one (needs `pip install smpclient`).
- On device: `scripts/smp_setting.py <node> port 1884` succeeds and `node config get port` shows 1884 without a restart; a read of `app/port` (smpclient `ReadSetting`) is refused with rc 13.

## On-device FOTA checks

1. HTTP pull: put the signed image on a web server, set `fw_url` (page or `node fota url <url>`), press "Update now" or run `node fota`; check the version after the restart.
2. SMP: `smpmgr --ip <node> upgrade zephyr.signed.bin`.
3. Rollback: install a new image (HTTP pull or SMP) while the Wi-Fi AP is up, then switch the AP off before the Node restarts into it, so the new image never confirms; after 5 min the Node reboots into the previous image.

## Release

1. Bump `VERSION` (SemVer contract in `CLAUDE.md`), move `[Unreleased]` in `CHANGELOG.md` under the new version.
2. CI green on `main`: sample build and unit tests.
3. `git tag vX.Y.Z && git push origin main vX.Y.Z`.
4. Bump the tag in each Application's `west.yml` that should take it, and release that Application.

The release job (tag check, GitHub release, SBOM) comes with ISSUE-0008.
