# g2labs-zephyr-node-core

Zephyr module with the shared core of G2Labs home Nodes on ESP32-C6: Wi-Fi and Setup mode, Configuration page, FOTA (HTTP pull and SMP/UDP), clock, health, MQTT and Home Assistant Discovery. Applications add their device logic and declare their settings and entities as tables.

Status: pre-release (`0.x`). Node core code from zled: settings (Field descriptors), Wi-Fi and Setup mode, Configuration page, FOTA (HTTP pull, SMP/UDP), settings over SMP, MQTT and Home Assistant Discovery (Entity descriptors). First release `v0.1.0` comes with the zled migration (ISSUE-0009). See [docs/README.md](docs/README.md) and SPEC-0001.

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

## Configuration page: card notes

`NODE_FIELDS_DEFINE_NOTE(id, tab, title, flags, note, fields...)` is `NODE_FIELDS_DEFINE_EX` with a card note: the page calls `note(out)` once per render, right after the card's `</h2>`, before the grid or the first Field (zled's "SHT3x found."). Write with `node_html_printf()`; writing nothing leaves the card unchanged.

```c
static void sensor_note(struct node_html *out)
{
	node_html_printf(out, "<p>%s</p>", sht3x_present() ? "SHT3x found." : "No SHT3x.");
}

NODE_FIELDS_DEFINE_NOTE(app_g70_climate, "Light", "Temperature and humidity", NODE_FG_GRID,
			sensor_note, NODE_FIELD_UINT("th_interval", "Read every (s)", cfg.th_s, 10,
						     3600, 0));
```

## MQTT and Home Assistant

Turn it on in the Application's `prj.conf`; `CONFIG_NODE_MQTT` selects what it needs (`MQTT_LIB`, `NET_CONNECTION_MANAGER`, `ZVFS_EVENTFD`), so there is no second snippet and no ordering against `node-core`:

```
CONFIG_NODE_MQTT=y
CONFIG_NODE_RELEASE_URL="https://github.com/grzegorz-grzeda/zephyr-ha-led/releases"
CONFIG_NODE_RELEASE_TITLE="zephyr-ha-led"
CONFIG_NODE_DEVICE_MODEL="nanoESP32-C6"
```

The device is named `<CONFIG_NODE_PRODUCT_NAME> <Device ID>`, `unique_id` values are `<CONFIG_NODE_UID_PREFIX>_<Device ID>_<suffix>`, the client id is `<CONFIG_NODE_HOST_PREFIX>-<Device ID>` and `<base>` is `<topic prefix>/<Device ID>`. The core publishes the Firmware update entity, the Restart button, six diagnostic sensors, `<base>/status`, `<base>/diag` and `<base>/version`, handles `<base>/restart` and `<base>/update/install`, and confirms a new image on the first broker connection. `host`, `port`, `user` and the topic and discovery prefixes apply after a restart, as in zled (flagged `NODE_FF_REBOOT`); the password is read for each connection. Without `CONFIG_NODE_FOTA_HTTP` the Firmware entity cannot install; without `CONFIG_NODE_DIAG` the diagnostic sensors are left out.

Application entities and topics (`<node/mqtt.h>`; all ordered by id):

```c
#include <node/mqtt.h>

/* Discovery from a descriptor (layout of water-meter's publish_entity()) */
NODE_ENTITY_DEFINE(a10_relay1, .component = "switch", .suffix = "relay1", .name = "Relay 1",
		   .cmd = "relay/1/set", .state = "relay/1/state");

/* Commands: <base>/relay/+/set, handled in the MQTT thread */
static void on_relay(const char *topic, const char *payload, size_t len) { /* ... */ }
NODE_MQTT_SUB_DEFINE(relay_set, "relay/+/set", on_relay);

/* State: called on every connection and after node_mqtt_dirty(&relays) from any thread */
static int publish_relays(void) { return node_mqtt_publish("relay/1/state", "ON", true); }
NODE_MQTT_PUBLISHER_DEFINE(relays, publish_relays);

/* Entities the descriptor cannot express: raw JSON (zled's light) */
static int light_disc(struct node_mqtt_disc *d)
{
	const char *base = node_mqtt_disc_base(d); /* "<topic prefix>/<Device ID>" */
	const char *uid = node_mqtt_disc_uid(d);   /* "<uid prefix>_<Device ID>" */

	snprintf(d->buf, d->len, "{\"unique_id\":\"%s\",\"command_topic\":\"%s/set\",...,"
		 "\"device\":%s}", uid, base, node_mqtt_disc_device(d, true));
	return node_mqtt_disc_publish(d, "light", "", d->buf);
}
NODE_MQTT_DISCOVERY_DEFINE(a00_light, light_disc);
```

- `full_device = true` on one descriptor puts the full device block there; otherwise a hook asking for it (`node_mqtt_disc_device(d, true)`, or `node_mqtt_disc_entity()` with a flagged descriptor) gets it, else the Firmware entity.
- `node_mqtt_dirty()` may be called from any thread, not from an ISR.
- `node_mqtt_publish()` works only in the MQTT thread (publishers, handlers, hooks): elsewhere it returns `-EPERM`. Use `node_mqtt_dirty()` to get there.
- `node_mqtt_number()` parses HA's numbers ("300", "300.0"); handlers get the payload NUL-terminated, at most 255 bytes.
- Without `CONFIG_NODE_MQTT` the macros still compile and link (their entries stay unused), `node_mqtt_dirty()` does nothing and `node_mqtt_publish()`, `node_mqtt_disc_publish()`, `node_mqtt_disc_entity()` return `-ENOTSUP`.

`samples/minimal` shows it: `west build ... samples/minimal -- -DEXTRA_CONF_FILE=mqtt.conf`.

## Security

Vulnerabilities in the module's code are handled here: [SECURITY.md](SECURITY.md) (supported versions, private reporting, response time). Each Application's `SECURITY.md` links to it, e.g.:

```markdown
The Node core (Wi-Fi, Setup mode, Configuration page, FOTA, SMP, MQTT) comes from
[g2labs-zephyr-node-core](https://github.com/grzegorz-grzeda/g2labs-zephyr-node-core);
flaws in that code are reported there:
[SECURITY.md](https://github.com/grzegorz-grzeda/g2labs-zephyr-node-core/blob/main/SECURITY.md).
```

## Layout

- `zephyr/module.yml`, `Kconfig` (menu `NODE`), `CMakeLists.txt`: the module.
- `include/node/`: public headers. `src/`: sources.
- `snippets/node-core`: Zephyr configuration the core needs.
- `samples/minimal`: smallest Application, built for `esp32c6_devkitc/esp32c6/hpcore` with MCUboot.
- `tests/unit`, `tests/web`, `tests/mqtt`: ztest on `native_sim`.
- `scripts/`: host helpers (`release_check.py` with its tests in `scripts/tests`, `web_form.py`, `smp_setting.py`).

Build, test, flash and release: [docs/agents/development.md](docs/agents/development.md). Security: [SECURITY.md](SECURITY.md).

License: Apache-2.0.
