/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/ztest.h>
#include <node/version.h>

ZTEST_SUITE(node_version, NULL, NULL, NULL, NULL, NULL);

/* The module reports the version in its VERSION file (parsed separately by this test's CMake). */
ZTEST(node_version, test_matches_version_file)
{
	const char *v = node_version();

	zassert_not_null(v);
	zassert_str_equal(v, EXPECTED_NODE_VERSION, "module says %s, VERSION file says %s", v,
			  EXPECTED_NODE_VERSION);
}
