/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Golden topics and payloads for ISSUE-0007 (wire compatibility, ADR-0003).
 *
 * Derived by compiling the origin apps' snprintf formats verbatim in a host C program with fixed
 * inputs: Device ID 404cca57c89c, Application version 0.20.1, discovery prefix homeassistant;
 * zled: uid prefix zled, topic prefix zled (zephyrproject/apps/zephyr-ha-led/src/mqtt_ha.c);
 * water-meter: uid prefix wmeter, topic prefix wmeter
 * (zephyrproject/apps/zephyr-water-meter/src/mqtt_ha.c). Line numbers below are in those files.
 * Deliberate differences are marked DESIGN (design-0007 / SPEC-0001 D8).
 *
 * Retained Discovery captured from the broker (iot-06, iot-14) is the final authority; that
 * comparison runs on the devices in ISSUE-0009, not here.
 */

#ifndef GOLDENS_H_
#define GOLDENS_H_

#define G_ID      "404cca57c89c"
#define G_APP_VER "0.20.1"

/* ---- zled ---- */

/* mqtt_ha.c:794 t_base, :641 client id, :802 t_restart, :803 t_install */
#define Z_BASE      "zled/404cca57c89c"
#define Z_CLIENT_ID "zled-404cca57c89c"
#define Z_T_RESTART "zled/404cca57c89c/restart"
#define Z_T_INSTALL "zled/404cca57c89c/update/install"

/* mqtt_ha.c:205-214, publish_sensor_discovery() with sensors[] (:185-198), idx 0..5 */
#define Z_DIAG_TOPIC(key) "homeassistant/sensor/zled_404cca57c89c_" key "/config"
static const char *const z_diag_json[6] = {
	"{\"name\":\"Wi-Fi signal\",\"unique_id\":\"zled_404cca57c89c_rssi\",\"device_class\":"
	"\"signal_strength\",\"unit_of_measurement\":\"dBm\",\"state_class\":\"measurement\","
	"\"entity_category\":\"diagnostic\",\"state_topic\":\"zled/404cca57c89c/diag\","
	"\"value_template\":\"{{ value_json.rssi }}\",\"availability_topic\":"
	"\"zled/404cca57c89c/status\",\"device\":{\"identifiers\":[\"zled_404cca57c89c\"]}}",

	"{\"name\":\"Wi-Fi network\",\"unique_id\":\"zled_404cca57c89c_ssid\",\"icon\":\"mdi:wifi\","
	"\"entity_category\":\"diagnostic\",\"state_topic\":\"zled/404cca57c89c/diag\","
	"\"value_template\":\"{{ value_json.ssid }}\",\"availability_topic\":"
	"\"zled/404cca57c89c/status\",\"device\":{\"identifiers\":[\"zled_404cca57c89c\"]}}",

	"{\"name\":\"IP address\",\"unique_id\":\"zled_404cca57c89c_ip\",\"icon\":"
	"\"mdi:ip-network\",\"entity_category\":\"diagnostic\",\"state_topic\":"
	"\"zled/404cca57c89c/diag\",\"value_template\":\"{{ value_json.ip }}\","
	"\"availability_topic\":\"zled/404cca57c89c/status\",\"device\":{\"identifiers\":"
	"[\"zled_404cca57c89c\"]}}",

	"{\"name\":\"Uptime\",\"unique_id\":\"zled_404cca57c89c_uptime\",\"device_class\":"
	"\"duration\",\"unit_of_measurement\":\"s\",\"entity_category\":\"diagnostic\","
	"\"state_topic\":\"zled/404cca57c89c/diag\",\"value_template\":"
	"\"{{ value_json.uptime }}\",\"availability_topic\":\"zled/404cca57c89c/status\","
	"\"device\":{\"identifiers\":[\"zled_404cca57c89c\"]}}",

	"{\"name\":\"Last reset\",\"unique_id\":\"zled_404cca57c89c_reset\",\"icon\":"
	"\"mdi:restart\",\"entity_category\":\"diagnostic\",\"state_topic\":"
	"\"zled/404cca57c89c/diag\",\"value_template\":\"{{ value_json.reset }}\","
	"\"availability_topic\":\"zled/404cca57c89c/status\",\"device\":{\"identifiers\":"
	"[\"zled_404cca57c89c\"]}}",

	"{\"name\":\"Last time sync\",\"unique_id\":\"zled_404cca57c89c_synced\",\"device_class\":"
	"\"timestamp\",\"entity_category\":\"diagnostic\",\"state_topic\":"
	"\"zled/404cca57c89c/diag\",\"value_template\":\"{{ value_json.synced }}\","
	"\"availability_topic\":\"zled/404cca57c89c/status\",\"device\":{\"identifiers\":"
	"[\"zled_404cca57c89c\"]}}",
};

/* mqtt_ha.c:425 update topic: object id WITHOUT _fw; unique_id below has _fw. */
#define Z_UPDATE_TOPIC "homeassistant/update/zled_404cca57c89c/config"

/*
 * mqtt_ha.c:426-435 with the DESIGN addition (design-0007, SPEC D8): json_attributes_topic and
 * json_attributes_template inserted right before "availability_topic". The origin bytes are
 * everything else, unchanged.
 */
#define Z_UPDATE_JSON_HEAD                                                                         \
	"{\"name\":\"Firmware\",\"unique_id\":\"zled_404cca57c89c_fw\",\"entity_category\":"      \
	"\"diagnostic\",\"device_class\":\"firmware\",\"state_topic\":"                          \
	"\"zled/404cca57c89c/version\",\"latest_version_topic\":\"zled/latest\",\"release_url\":"  \
	"\"https://github.com/grzegorz-grzeda/zephyr-ha-led/releases\",\"title\":"               \
	"\"zephyr-ha-led\",\"command_topic\":\"zled/404cca57c89c/update/install\","                \
	"\"payload_install\":\"install\","                                                         \
	"\"json_attributes_topic\":\"zled/404cca57c89c/diag\",\"json_attributes_template\":"       \
	"\"{{ {'node_core': value_json.node} | tojson }}\","                                       \
	"\"availability_topic\":\"zled/404cca57c89c/status\",\"device\":"
#define Z_DEVICE_SHORT "{\"identifiers\":[\"zled_404cca57c89c\"]}"
/* The light's device block, mqtt_ha.c:152-155 */
#define Z_DEVICE_FULL                                                                              \
	"{\"identifiers\":[\"zled_404cca57c89c\"],\"name\":\"zled 404cca57c89c\",\"model\":"     \
	"\"nanoESP32-C6\",\"sw_version\":\"0.20.1\"}"
#define Z_UPDATE_JSON      Z_UPDATE_JSON_HEAD Z_DEVICE_SHORT "}"
#define Z_UPDATE_JSON_FULL Z_UPDATE_JSON_HEAD Z_DEVICE_FULL "}"

/*
 * DESIGN (review 1): without CONFIG_NODE_FOTA_HTTP the update entity cannot install: the zled
 * payload above minus "command_topic":"<base>/update/install","payload_install":"install",
 */
#define Z_UPDATE_JSON_NO_INSTALL                                                                   \
	"{\"name\":\"Firmware\",\"unique_id\":\"zled_404cca57c89c_fw\",\"entity_category\":"      \
	"\"diagnostic\",\"device_class\":\"firmware\",\"state_topic\":"                          \
	"\"zled/404cca57c89c/version\",\"latest_version_topic\":\"zled/latest\",\"release_url\":"  \
	"\"https://github.com/grzegorz-grzeda/zephyr-ha-led/releases\",\"title\":"               \
	"\"zephyr-ha-led\","                                                                       \
	"\"json_attributes_topic\":\"zled/404cca57c89c/diag\",\"json_attributes_template\":"       \
	"\"{{ {'node_core': value_json.node} | tojson }}\","                                       \
	"\"availability_topic\":\"zled/404cca57c89c/status\",\"device\":" Z_DEVICE_SHORT "}"

/* mqtt_ha.c:437-445 */
#define Z_RESTART_TOPIC "homeassistant/button/zled_404cca57c89c_restart/config"
#define Z_RESTART_JSON                                                                             \
	"{\"name\":\"Restart\",\"unique_id\":\"zled_404cca57c89c_restart\",\"entity_category\":"  \
	"\"config\",\"device_class\":\"restart\",\"command_topic\":"                              \
	"\"zled/404cca57c89c/restart\",\"availability_topic\":\"zled/404cca57c89c/status\","      \
	"\"device\":{\"identifiers\":[\"zled_404cca57c89c\"]}}"

/* mqtt_ha.c:239-252, relay n = 1 */
#define Z_RELAY1_AUTO_TOPIC "homeassistant/number/zled_404cca57c89c_relay1_auto/config"
#define Z_RELAY1_AUTO_JSON                                                                         \
	"{\"name\":\"Relay 1 auto-off\",\"unique_id\":\"zled_404cca57c89c_relay1_auto\","         \
	"\"entity_category\":\"config\",\"icon\":\"mdi:timer-outline\",\"min\":0,\"max\":86400,"  \
	"\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"s\",\"device_class\":"             \
	"\"duration\",\"command_topic\":\"zled/404cca57c89c/relay/1/auto/set\",\"state_topic\":"  \
	"\"zled/404cca57c89c/relay/1/auto\",\"availability_topic\":\"zled/404cca57c89c/status\","  \
	"\"device\":{\"identifiers\":[\"zled_404cca57c89c\"]}}"

/* mqtt_ha.c:816 light topic: object id without suffix; unique_id "zled_<id>" (:147) */
#define Z_LIGHT_TOPIC "homeassistant/light/zled_404cca57c89c/config"

/*
 * mqtt_ha.c:134-154 publish_discovery(): the light, effect_list = led.c:61-66 fx_names (23), the
 * full device block. Topic :816 (Z_LIGHT_TOPIC).
 */
#define Z_LIGHT_EFFECTS                                                                            \
	"\"None\",\"Rainbow\",\"Breathe\",\"Chase\",\"Fire\",\"Candle\",\"Strobe\",\"Twinkle\","     \
	"\"Comet\",\"Theater\",\"Scanner\",\"Wipe\",\"Meteor rain\",\"Color cycle\",\"Aurora\","    \
	"\"Gradient\",\"Lava\",\"Sunrise\",\"Sunset\",\"Police\",\"Sparkle\",\"Heartbeat\","       \
	"\"Progress\""
#define Z_LIGHT_JSON                                                                               \
	"{\"name\":null,\"unique_id\":\"zled_404cca57c89c\",\"schema\":\"json\","               \
	"\"command_topic\":\"zled/404cca57c89c/set\",\"state_topic\":"                          \
	"\"zled/404cca57c89c/state\",\"availability_topic\":\"zled/404cca57c89c/status\","      \
	"\"brightness\":true,\"supported_color_modes\":[\"rgb\"],\"effect\":true,"              \
	"\"effect_list\":[" Z_LIGHT_EFFECTS "],\"device\":" Z_DEVICE_FULL "}"

/* mqtt_ha.c:409-414 */
#define Z_VERSION_IDLE "{\"installed_version\":\"0.20.1\",\"in_progress\":false}"
#define Z_VERSION_42                                                                               \
	"{\"installed_version\":\"0.20.1\",\"in_progress\":true,\"update_percentage\":42}"
#define Z_VERSION_0                                                                                \
	"{\"installed_version\":\"0.20.1\",\"in_progress\":true,\"update_percentage\":0}"

/* ---- water-meter ---- */

/* mqtt_ha.c:124-129 device() */
#define W_DEVICE_FULL                                                                              \
	"{\"identifiers\":[\"wmeter_404cca57c89c\"],\"name\":\"Water meter 404cca57c89c\","      \
	"\"model\":\"nanoESP32-C6 + QMC5883L\",\"sw_version\":\"0.20.1\"}"
#define W_DEVICE_SHORT "{\"identifiers\":[\"wmeter_404cca57c89c\"]}"

/* mqtt_ha.c:159-162 publish_entity("sensor", "total", ..., full device) */
#define W_TOTAL_TOPIC "homeassistant/sensor/wmeter_404cca57c89c_total/config"
#define W_TOTAL_JSON                                                                               \
	"{\"name\":\"Water total\",\"unique_id\":\"wmeter_404cca57c89c_total\",\"device_class\":"  \
	"\"water\",\"unit_of_measurement\":\"m³\",\"state_class\":\"total_increasing\","          \
	"\"suggested_display_precision\":4,\"state_topic\":\"wmeter/404cca57c89c/meter\","        \
	"\"value_template\":\"{{ value_json.total }}\",\"availability_topic\":"                   \
	"\"wmeter/404cca57c89c/status\",\"device\":" W_DEVICE_FULL "}"

/* mqtt_ha.c:168-171 binary_sensor "flowing": its value_template sits in extra */
#define W_FLOWING_TOPIC "homeassistant/binary_sensor/wmeter_404cca57c89c_flowing/config"
#define W_FLOWING_JSON                                                                             \
	"{\"name\":\"Water running\",\"unique_id\":\"wmeter_404cca57c89c_flowing\",\"icon\":"     \
	"\"mdi:water\",\"value_template\":\"{{ 'ON' if value_json.flowing else 'OFF' }}\","        \
	"\"state_topic\":\"wmeter/404cca57c89c/meter\",\"availability_topic\":"                   \
	"\"wmeter/404cca57c89c/status\",\"device\":" W_DEVICE_SHORT "}"

/* mqtt_ha.c:184-190 number "reading": command topic total/set, state from meter */
#define W_READING_TOPIC "homeassistant/number/wmeter_404cca57c89c_reading/config"
#define W_READING_JSON                                                                             \
	"{\"name\":\"Set reading\",\"unique_id\":\"wmeter_404cca57c89c_reading\","                \
	"\"entity_category\":\"config\",\"icon\":\"mdi:counter\",\"mode\":\"box\",\"min\":0,"     \
	"\"max\":99999999,\"step\":0.0001,\"unit_of_measurement\":\"m³\",\"command_topic\":"      \
	"\"wmeter/404cca57c89c/total/set\",\"state_topic\":\"wmeter/404cca57c89c/meter\","        \
	"\"value_template\":\"{{ value_json.total }}\",\"availability_topic\":"                   \
	"\"wmeter/404cca57c89c/status\",\"device\":" W_DEVICE_SHORT "}"

/* mqtt_ha.c:198-203 number "min_amp" (MIN_AMP_MAX 20000), state from settings */
#define W_MIN_AMP_TOPIC "homeassistant/number/wmeter_404cca57c89c_min_amp/config"
#define W_MIN_AMP_JSON                                                                             \
	"{\"name\":\"Minimum swing\",\"unique_id\":\"wmeter_404cca57c89c_min_amp\","              \
	"\"entity_category\":\"config\",\"icon\":\"mdi:sine-wave\",\"mode\":\"box\",\"min\":0,"   \
	"\"max\":20000,\"step\":1,\"command_topic\":\"wmeter/404cca57c89c/min_amp/set\","          \
	"\"state_topic\":\"wmeter/404cca57c89c/settings\",\"value_template\":"                    \
	"\"{{ value_json.min_amp }}\",\"availability_topic\":\"wmeter/404cca57c89c/status\","      \
	"\"device\":" W_DEVICE_SHORT "}"

/* mqtt_ha.c:259-268 update, with the same DESIGN addition before "availability_topic" */
#define W_UPDATE_TOPIC "homeassistant/update/wmeter_404cca57c89c/config"
#define W_UPDATE_JSON                                                                              \
	"{\"name\":\"Firmware\",\"unique_id\":\"wmeter_404cca57c89c_fw\",\"entity_category\":"    \
	"\"diagnostic\",\"device_class\":\"firmware\",\"state_topic\":"                          \
	"\"wmeter/404cca57c89c/version\",\"latest_version_topic\":\"wmeter/latest\","             \
	"\"release_url\":\"https://github.com/grzegorz-grzeda/zephyr-water-meter/releases\","     \
	"\"title\":\"zephyr-water-meter\",\"command_topic\":"                                     \
	"\"wmeter/404cca57c89c/update/install\",\"payload_install\":\"install\","                  \
	"\"json_attributes_topic\":\"wmeter/404cca57c89c/diag\",\"json_attributes_template\":"     \
	"\"{{ {'node_core': value_json.node} | tojson }}\","                                       \
	"\"availability_topic\":\"wmeter/404cca57c89c/status\",\"device\":" W_DEVICE_SHORT "}"

#endif /* GOLDENS_H_ */
