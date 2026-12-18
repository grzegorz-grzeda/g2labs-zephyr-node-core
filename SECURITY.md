# Security policy

## Supported versions

Only the latest release (see [VERSION](VERSION) and GitHub Releases) gets fixes. Applications
pick a fix up by bumping the module tag in their `west.yml` and releasing.

## Reporting a vulnerability

Report privately through GitHub: **Security → Report a vulnerability** on this repository
(private advisory). Do not open a public issue. Expect an acknowledgement within 7 days.

Include: module version, Application and its version, board, steps to reproduce, impact.

## Status

The module is used privately in the owner's Applications and is not placed on the EU market.
Before it is, the Cyber Resilience Act duties (vulnerability handling, reporting, SBOM,
secure updates) apply to the shared code here. The module holds no signing keys: each
Application sets its own. Known gaps today: unauthenticated SMP (SPEC-0002), plaintext MQTT
and HTTP, no secure boot or flash encryption.
