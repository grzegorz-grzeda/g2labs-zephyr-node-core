# g2labs-zephyr-node-core

Zephyr module with the shared core of G2Labs home Nodes on ESP32-C6: Wi-Fi and Setup mode, Configuration page, FOTA (HTTP pull and SMP/UDP), clock, health, MQTT and Home Assistant Discovery. Applications add their device logic and declare their settings and entities as tables.

Status: skeleton (`v0.0.0`). The module builds and has CI; no Node core code has moved yet. See [docs/README.md](docs/README.md) and SPEC-0001.

## Use in an Application

List the module in the Application's `west.yml`, pinned to a tag:

```yaml
manifest:
  remotes:
    - name: g2labs
      url-base: https://github.com/grzegorz-grzeda
  projects:
    - name: g2labs-zephyr-node-core
      remote: g2labs
      revision: vX.Y.Z
```

Then enable it with the module's snippet in the Application's `CMakeLists.txt` (it sets `CONFIG_NODE=y` and the Zephyr networking, Wi-Fi, settings, clock, watchdog and shell options the core needs):

```cmake
list(APPEND SNIPPET node-core)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
```

The snippet's `.conf` files are merged **after** the Application's `prj.conf`, so a value set there in `prj.conf` is overridden by the snippet (e.g. `CONFIG_MDNS_RESPONDER_TTL`). Merge order (checked on the Zephyr pin, `Merged configuration` lines of the build log):

1. `prj.conf`
2. `EXTRA_CONF_FILE` set as a plain (local) variable in `CMakeLists.txt`: still **before** the snippet
3. the snippet (`node-core.conf`, then `node-core-esp32.conf` on ESP32 boards)
4. `EXTRA_CONF_FILE` as a cache variable: `-DEXTRA_CONF_FILE=...` on the command line, or `set(EXTRA_CONF_FILE overrides.conf CACHE STRING "")` in `CMakeLists.txt`

To change a snippet value, put it in such an overrides file (step 4). Options the snippet does not touch can stay in `prj.conf`.

and start it from `main()`:

```c
#include <node/node.h>

int main(void)
{
	node_init();  /* Device ID, host name, settings, diagnostics, watchdog */
	/* Application inits */
	node_start(); /* clock, BOOT button, Wi-Fi or Setup mode */
	return 0;
}
```

Prerequisites: a `VERSION` file in the Application, and the signing key in its `sysbuild.conf` (`SB_CONFIG_BOOT_SIGNATURE_KEY_FILE`, ECDSA P-256); see [docs/agents/development.md](docs/agents/development.md).

Headers live under `<node/...>`. Application hooks (`node_app_button_short()`, `node_app_factory_armed()`, `node_app_pre_reboot()`, `node_app_diag_extra()`) have weak defaults; define the ones you need.

## Layout

- `zephyr/module.yml`, `Kconfig` (menu `NODE`), `CMakeLists.txt`: the module.
- `include/node/`: public headers. `src/`: sources.
- `snippets/node-core`: Zephyr configuration the core needs.
- `samples/minimal`: smallest Application, built for `esp32c6_devkitc/esp32c6/hpcore` with MCUboot.
- `tests/unit`: ztest on `native_sim`.

Build, test, flash and release: [docs/agents/development.md](docs/agents/development.md). Security: [SECURITY.md](SECURITY.md).

License: Apache-2.0.
