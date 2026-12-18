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

Then enable it in `prj.conf`:

```
CONFIG_NODE=y
```

and include its headers from `<node/...>`, e.g. `node_version()` from `<node/version.h>`.

## Layout

- `zephyr/module.yml`, `Kconfig` (menu `NODE`), `CMakeLists.txt`: the module.
- `include/node/`: public headers. `src/`: sources.
- `samples/minimal`: smallest Application, built for `esp32c6_devkitc/esp32c6/hpcore` with MCUboot.
- `tests/unit`: ztest on `native_sim`.

Build, test, flash and release: [docs/agents/development.md](docs/agents/development.md). Security: [SECURITY.md](SECURITY.md).

License: Apache-2.0.
