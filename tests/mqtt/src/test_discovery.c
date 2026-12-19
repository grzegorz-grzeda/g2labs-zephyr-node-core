/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * ISSUE-0007: base Discovery (6 diagnostic sensors, Restart button, Firmware update entity),
 * device blocks and the buffer budget. Goldens: goldens.h, derived from the origin apps'
 * snprintf formats (file:line there); the retained messages captured from the broker are
 * compared on the devices in ISSUE-0009.
 */

#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>
#include <node/diag.h>

#include "goldens.h"
#include "names.h"
#include "node_mqtt_fmt.h"

ZTEST_SUITE(mqtt_discovery, NULL, NULL, NULL, NULL, NULL);
ZTEST_SUITE(mqtt_budget, NULL, NULL, NULL, NULL, NULL);

static char topic[NODE_MQTT_TOPIC_MAX];
static char json[1152];

/* ---- device block ---- */

ZTEST(mqtt_discovery, test_short_device_block_has_identifiers_only)
{
	char buf[256];

	zassert_equal(node_mqtt_fmt_device(buf, sizeof(buf), &zled_names, false),
		      strlen(Z_DEVICE_SHORT));
	zassert_str_equal(buf, Z_DEVICE_SHORT);
	zassert_true(node_mqtt_fmt_device(buf, sizeof(buf), &wmeter_names, false) > 0);
	zassert_str_equal(buf, W_DEVICE_SHORT);
}

ZTEST(mqtt_discovery, test_full_device_block_names_product_model_and_app_version)
{
	char buf[256];

	zassert_equal(node_mqtt_fmt_device(buf, sizeof(buf), &zled_names, true),
		      strlen(Z_DEVICE_FULL));
	zassert_str_equal(buf, Z_DEVICE_FULL);
	zassert_true(node_mqtt_fmt_device(buf, sizeof(buf), &wmeter_names, true) > 0);
	zassert_str_equal(buf, W_DEVICE_FULL);
}

/* ---- diagnostic sensors ---- */

ZTEST(mqtt_discovery, test_six_diag_sensors_match_zled_byte_for_byte)
{
	static const char *const topics[6] = {
		Z_DIAG_TOPIC("rssi"),   Z_DIAG_TOPIC("ssid"),  Z_DIAG_TOPIC("ip"),
		Z_DIAG_TOPIC("uptime"), Z_DIAG_TOPIC("reset"), Z_DIAG_TOPIC("synced"),
	};

	zassert_equal(NODE_MQTT_DIAG_SENSORS, 6);
	for (int i = 0; i < 6; i++) {
		int rc = node_mqtt_fmt_diag_sensor(&zled_names, i, topic, sizeof(topic), json,
						   sizeof(json));

		zassert_equal(rc, (int)strlen(z_diag_json[i]), "sensor %d: rc %d", i, rc);
		zassert_str_equal(topic, topics[i], "sensor %d", i);
		zassert_str_equal(json, z_diag_json[i], "sensor %d", i);
	}
}

ZTEST(mqtt_discovery, test_diag_sensor_index_out_of_range_is_einval)
{
	zassert_true(node_mqtt_fmt_diag_sensor(&zled_names, 5, topic, sizeof(topic), json,
					       sizeof(json)) > 0, "the last sensor exists");
	zassert_equal(node_mqtt_fmt_diag_sensor(&zled_names, 6, topic, sizeof(topic), json,
						sizeof(json)),
		      -EINVAL);
	zassert_equal(node_mqtt_fmt_diag_sensor(&zled_names, -1, topic, sizeof(topic), json,
						sizeof(json)),
		      -EINVAL);
}

/* ---- restart and update ---- */

ZTEST(mqtt_discovery, test_restart_button_matches_zled)
{
	zassert_equal(node_mqtt_fmt_restart(&zled_names, topic, sizeof(topic), json, sizeof(json)),
		      strlen(Z_RESTART_JSON));
	zassert_str_equal(topic, Z_RESTART_TOPIC);
	zassert_str_equal(json, Z_RESTART_JSON);
}

ZTEST(mqtt_discovery, test_update_topic_object_id_has_no_fw_but_unique_id_does)
{
	zassert_true(node_mqtt_fmt_update(&zled_names, false, true, topic, sizeof(topic), json,
					  sizeof(json)) > 0);
	zassert_str_equal(topic, Z_UPDATE_TOPIC);
	zassert_not_null(strstr(json, "\"unique_id\":\"zled_404cca57c89c_fw\""));
}

ZTEST(mqtt_discovery, test_update_entity_is_zled_plus_module_version_attributes)
{
	zassert_equal(node_mqtt_fmt_update(&zled_names, false, true, topic, sizeof(topic), json,
					   sizeof(json)),
		      strlen(Z_UPDATE_JSON));
	zassert_str_equal(json, Z_UPDATE_JSON);
}

ZTEST(mqtt_discovery, test_update_entity_carries_full_device_when_asked)
{
	zassert_equal(node_mqtt_fmt_update(&zled_names, true, true, topic, sizeof(topic), json,
					   sizeof(json)),
		      strlen(Z_UPDATE_JSON_FULL));
	zassert_str_equal(topic, Z_UPDATE_TOPIC);
	zassert_str_equal(json, Z_UPDATE_JSON_FULL);
}

ZTEST(mqtt_discovery, test_update_entity_uses_release_names_and_prefix_of_the_node)
{
	zassert_true(node_mqtt_fmt_update(&wmeter_names, false, true, topic, sizeof(topic), json,
					  sizeof(json)) > 0);
	zassert_str_equal(topic, W_UPDATE_TOPIC);
	zassert_str_equal(json, W_UPDATE_JSON);
}

ZTEST(mqtt_discovery, test_update_entity_without_fota_http_has_no_install)
{
	zassert_equal(node_mqtt_fmt_update(&zled_names, false, false, topic, sizeof(topic), json,
					   sizeof(json)),
		      strlen(Z_UPDATE_JSON_NO_INSTALL));
	zassert_str_equal(topic, Z_UPDATE_TOPIC);
	zassert_str_equal(json, Z_UPDATE_JSON_NO_INSTALL);
	zassert_is_null(strstr(json, "command_topic"));
	zassert_is_null(strstr(json, "payload_install"));
}

/* ---- buffer budget ---- */

ZTEST(mqtt_budget, test_payload_buffer_holds_diag_json_and_discovery)
{
	zassert_true(NODE_MQTT_PAYLOAD_MAX >= NODE_DIAG_JSON_MAX, "%d", NODE_MQTT_PAYLOAD_MAX);
	zassert_true(NODE_MQTT_PAYLOAD_MAX >= 1152, "%d", NODE_MQTT_PAYLOAD_MAX);
}

/* Longest names the module allows (Fields: 31 chars; Kconfig limits the implementer asserts). */
#define S31 "ppppppppppppppppppppppppppppppp"
#define S15 "uuuuuuuuuuuuuuu"
static const struct node_mqtt_names longest = {
	.uid = S15,
	.id = G_ID,
	.prefix = S31,
	.disc = S31,
	.product = S31,
	.model = S31 "mmmmmmmmmmmmmmmm",
	.app_version = "255.255.65535-" "rc.1234567890123",
	.release_url = "http://" S31 S31 S31 "xxxxxxxxxxxxxxxxxxxxxxxxx",
	.release_title = S31 "tttttttttttttttt",
};

ZTEST(mqtt_budget, test_worst_case_base_discovery_fits_1152)
{
	int rc = node_mqtt_fmt_update(&longest, true, true, topic, sizeof(topic), json,
				      sizeof(json));

	zassert_true(rc > 0 && rc < (int)sizeof(json), "update: %d", rc);
	zassert_equal(strlen(json), rc);
	for (int i = 0; i < NODE_MQTT_DIAG_SENSORS; i++) {
		rc = node_mqtt_fmt_diag_sensor(&longest, i, topic, sizeof(topic), json,
					       sizeof(json));
		zassert_true(rc > 0 && rc < (int)sizeof(json), "sensor %d: %d", i, rc);
	}
	rc = node_mqtt_fmt_restart(&longest, topic, sizeof(topic), json, sizeof(json));
	zassert_true(rc > 0 && rc < (int)sizeof(json), "restart: %d", rc);
}

ZTEST(mqtt_budget, test_truncated_payload_is_an_error_never_partial)
{
	char small[100];

	zassert_true(node_mqtt_fmt_update(&zled_names, false, true, topic, sizeof(topic), json,
					  sizeof(json)) > 0, "the full buffer works");
	memset(small, 'x', sizeof(small));
	zassert_equal(node_mqtt_fmt_update(&zled_names, false, true, topic, sizeof(topic), small,
					   sizeof(small)),
		      -ENOSPC);
	zassert_str_equal(small, "");
	zassert_str_equal(topic, "", "no topic for a payload that is not published");
}

ZTEST(mqtt_budget, test_truncated_topic_is_an_error)
{
	char small_topic[20];

	zassert_true(node_mqtt_fmt_restart(&zled_names, topic, sizeof(topic), json,
					   sizeof(json)) > 0, "the full buffer works");
	zassert_equal(node_mqtt_fmt_restart(&zled_names, small_topic, sizeof(small_topic), json,
					    sizeof(json)),
		      -ENOSPC);
	zassert_str_equal(small_topic, "");
	zassert_str_equal(json, "");
}
