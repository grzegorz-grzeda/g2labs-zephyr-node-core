/*
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Compiled by expect_compile_error.cmake, not linked. As is (positive control) it must compile;
 * with -DNODE_TEST_SMP_ONLY or -DNODE_TEST_SMP_AND_OTHERS it must not: a SECRET Field is never
 * writable over SMP (ISSUE-0006).
 */

#include <node/config.h>

static char secret[16];

#if defined(NODE_TEST_SMP_ONLY)
#define FLAGS NODE_FF_SMP_WRITABLE
#elif defined(NODE_TEST_SMP_AND_OTHERS)
#define FLAGS (NODE_FF_REQUIRED | NODE_FF_SMP_WRITABLE | NODE_FF_KEEP_EMPTY)
#else
#define FLAGS (NODE_FF_REQUIRED | NODE_FF_KEEP_EMPTY)
#endif

NODE_FIELDS_DEFINE(neg_g99, "Neg", NULL, NODE_FIELD_SECRET("negsecret", "Neg", secret, FLAGS));
