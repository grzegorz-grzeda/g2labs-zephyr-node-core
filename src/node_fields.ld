/* SPDX-License-Identifier: Apache-2.0 */
/* Field groups (NODE_FIELDS_DEFINE), sorted by id; page actions and API routes (<node/web.h>). */
#include <zephyr/linker/iterable_sections.h>

ITERABLE_SECTION_ROM(node_field_group, Z_LINK_ITERABLE_SUBALIGN)
ITERABLE_SECTION_ROM(node_web_action, Z_LINK_ITERABLE_SUBALIGN)
ITERABLE_SECTION_ROM(node_api, Z_LINK_ITERABLE_SUBALIGN)
