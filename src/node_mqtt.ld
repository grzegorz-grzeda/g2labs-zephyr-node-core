/* SPDX-License-Identifier: Apache-2.0 */
/* MQTT entities, Discovery hooks, subscriptions and publishers (<node/mqtt.h>), sorted by id. */
#include <zephyr/linker/iterable_sections.h>

ITERABLE_SECTION_ROM(node_entity, Z_LINK_ITERABLE_SUBALIGN)
ITERABLE_SECTION_ROM(node_mqtt_discovery, Z_LINK_ITERABLE_SUBALIGN)
ITERABLE_SECTION_ROM(node_mqtt_sub, Z_LINK_ITERABLE_SUBALIGN)
ITERABLE_SECTION_ROM(node_mqtt_publisher, Z_LINK_ITERABLE_SUBALIGN)
