# Glossary

## Product

- **Node core**: this module; everything a home Node needs besides its own device logic (Wi-Fi, Setup mode, Configuration page, FOTA, clock, health, MQTT and Discovery). _Avoid_: platform, framework, zled (zled is one Application).
- **Application**: firmware that uses the Node core and adds device logic, e.g. zephyr-ha-led (zled) or zephyr-water-meter.
- **Node**: one physical device running an Application, named by its home-network Node ID (e.g. `iot-14`).

## Identity and settings

- **Device ID**: the chip's Wi-Fi MAC in lowercase hex; names topics, `unique_id`s and the mDNS host.
- **Host prefix**: the Application's word before the Device ID in the mDNS host (`zled-<Device ID>`) and the setup AP name (`zled-<last 6 chars>`).
- **UID prefix**: the Application's word before the Device ID in Home Assistant `unique_id`s (`wmeter_<id>_…`).
- **Field descriptor**: one table row declaring a setting: key, type, limits, default, label, tab and flags.
- **Field group**: an ordered list of Field descriptors shown as one card on one tab of the Configuration page; core groups come before Application groups.
- **Secret field**: a field whose value never leaves the device (passwords, API token, Wi-Fi credentials).
- **Stored network**: Wi-Fi credentials saved on the device, used for auto-connect; up to 4 (SPEC-0003).
- **Candidate**: one visible access point of a Stored network (SSID + BSSID), with its signal kept in RAM.
- **Roaming**: the Node switching to a clearly stronger Candidate while connected (ADR-0004). _Avoid_: failover.
- **Background scan**: a periodic Wi-Fi scan while connected, feeding the Candidate table; only with 2+ Stored networks.
- **Hold-down**: the minimum time between two Roaming switches, also how long a Candidate that failed stays blocked.
- **Factory reset**: erasing the settings partition with a 10 s BOOT hold; the Node then starts in Setup mode.

## Access

- **Setup mode**: open access point `<host prefix>-<last 6 Device ID chars>` with DHCP and catch-all DNS, so the Configuration page opens as a captive portal; entered when no network is stored.
- **Configuration page**: the Node's web page (port 80) with every setting, behind the Admin password on the home network.
- **Admin password**: the Configuration page's password (user `admin`, HTTP Basic).
- **API token**: the secret for an Application's `/api/*` endpoints, sent as `Authorization: Bearer`; shown once when made.

## Updates

- **FOTA**: firmware update over the network, by HTTP pull or SMP push, into slot 1 followed by an MCUboot swap.
- **HTTP pull**: the Node downloads the image from its `fw_url` (e.g. served by Home Assistant).
- **SMP push**: a PC uploads the image over SMP (MCUmgr) on UDP port 1337.
- **Image confirmation**: marking a new image permanent, done after Wi-Fi and MQTT are up (Wi-Fi only without MQTT); otherwise after 5 min the Node reboots and MCUboot rolls back.
- **Dev key**: MCUboot's public default signing key; an image signed with it is flagged (`"devkey":true` in diagnostics) and must not reach the field.
- **Downgrade prevention**: MCUboot refuses an image with a lower version than the running one.

## Home Assistant

- **Discovery**: Home Assistant MQTT discovery; retained config messages that create entities.
- **Entity descriptor**: one `NODE_ENTITY_DEFINE` row declaring a Home Assistant entity for Discovery: component, suffix, name, extra JSON, command and state topics, value template. Commands arrive through `NODE_MQTT_SUB_DEFINE` handlers, state leaves through `NODE_MQTT_PUBLISHER_DEFINE` publishers.
- **Diagnostics**: link and health values (RSSI, IP, uptime, reset cause, versions) shown as HA diagnostic sensors.
