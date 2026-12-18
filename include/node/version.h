/*
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef NODE_VERSION_H_
#define NODE_VERSION_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Version of the Node core module.
 *
 * @return SemVer string from the module's VERSION file, e.g. "0.1.0" or "0.1.0-rc1".
 */
const char *node_version(void);

#ifdef __cplusplus
}
#endif

#endif /* NODE_VERSION_H_ */
