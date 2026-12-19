/*
 * SPDX-License-Identifier: Apache-2.0
 */

/* Fixed inputs of the goldens (goldens.h): zled's and water-meter's names. */

#ifndef NAMES_H_
#define NAMES_H_

#include "goldens.h"
#include "node_mqtt_fmt.h"

static const struct node_mqtt_names zled_names = {
	.uid = "zled",
	.id = G_ID,
	.prefix = "zled",
	.disc = "homeassistant",
	.product = "zled",
	.model = "nanoESP32-C6",
	.app_version = G_APP_VER,
	.release_url = "https://github.com/grzegorz-grzeda/zephyr-ha-led/releases",
	.release_title = "zephyr-ha-led",
};

static const struct node_mqtt_names wmeter_names = {
	.uid = "wmeter",
	.id = G_ID,
	.prefix = "wmeter",
	.disc = "homeassistant",
	.product = "Water meter",
	.model = "nanoESP32-C6 + QMC5883L",
	.app_version = G_APP_VER,
	.release_url = "https://github.com/grzegorz-grzeda/zephyr-water-meter/releases",
	.release_title = "zephyr-water-meter",
};

#endif /* NAMES_H_ */
