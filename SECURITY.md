# Security policy

## Supported versions

| Version | Fixes |
| --- | --- |
| latest `0.MINOR` (e.g. `0.3.x` once `0.3.0` is out) | yes, as a new PATCH release |
| older `0.x` minors | no: move to the latest minor (`0.x` may break the API, SPEC-0001 D8) |
| pre-releases (`-rc.N`) | no |

The current version is in [VERSION](VERSION) and on GitHub Releases. Applications pick a fix
up by bumping the module tag in their `west.yml` and releasing. Each release carries the
SBOM of `samples/minimal`; an Application's own `west spdx` SBOM lists the module commit it
was built with ([docs/agents/development.md](docs/agents/development.md#sbom)).

## Reporting a vulnerability

Report privately through GitHub: **Security → Report a vulnerability** on this repository
(private vulnerability reporting is enabled; the report stays a private advisory). Do not open
a public issue. Expect an acknowledgement within 7 days.

Include: module version (diagnostics `"node"`, or the tag in the Application's `west.yml`),
Application and its version, board, steps to reproduce, impact.

A flaw found in an Application that sits in this module's code (Wi-Fi, Setup mode,
Configuration page, FOTA, SMP, MQTT) is reported here; the Application's own `SECURITY.md`
links to this file.

## Status

The module is used privately in the owner's Applications and is not placed on the EU market.
Before it is, the Cyber Resilience Act duties (vulnerability handling, reporting, SBOM,
secure updates) apply to the shared code here. The module holds no signing keys: each
Application sets its own. Known gaps today: unauthenticated SMP (SPEC-0002), plaintext MQTT
and HTTP, no secure boot or flash encryption.
