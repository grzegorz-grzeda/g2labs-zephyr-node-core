# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Design docs: SPEC-0001 (extract the Node core from zled), SPEC-0002 (authenticated SMP, draft), ADR-0001 to ADR-0003, architecture overview, ISSUE-0001 to ISSUE-0011.
- Module skeleton: `zephyr/module.yml`, `Kconfig` menu `NODE`, `node_version()`, `samples/minimal` (ESP32-C6, MCUboot via sysbuild), unit tests on `native_sim`, GitHub Actions CI (ISSUE-0001).
- Settings from Field descriptors: `node/config.h` (`NODE_FIELD_*`, `NODE_FIELDS_DEFINE`, compile-time checks of storage, limits and key length), the only `app/` settings handler (zled-compatible bytes, ADR-0003), core fields for MQTT, Firmware and Time with Kconfig defaults, `node config list|get|set|clear` shell (secrets never printed, not settable from the shell), `node_device_id()` and the host and uid prefixes (ISSUE-0002).
- `form` and POSIX TZ code moved in from zled, with their unit tests and the glibc TZ vector check in CI (ISSUE-0002).

### Changed

- Loading stored settings is stricter than in zled: malformed numbers, a minus sign on unsigned fields, an embedded NUL or an invalid time zone keep the default instead of being half-parsed; out-of-range numbers are clamped (ISSUE-0002).

### Known issues

- An empty optional string setting (e.g. `ntp`) reverts to its default after a restart, as in zled (ISSUE-0012).
