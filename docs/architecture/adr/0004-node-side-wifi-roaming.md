---
id: ADR-0004
type: adr
title: The Node picks and switches its Wi-Fi network by signal
status: ready
related: [SPEC-0003, ADR-0003]
created: 2026-12-30
updated: 2026-12-30
source: grill 2026-12-30 Q2–Q4, Q9
---

# ADR-0004: The Node picks and switches its Wi-Fi network by signal

## Context

Nodes should hold more than one Stored network and stay on the one with the best signal. Today the module calls Zephyr's `NET_REQUEST_WIFI_CONNECT_STORED`. It tries the stored entries in list order, waits 30 s for each and never looks at RSSI. It never leaves a working but weak network. The ESP32 Wi-Fi driver accepts a scan while the station is connected and while the setup AP runs, so the Node can measure the networks around it. The home network has several access points, some with the same SSID. 802.11k/v/r support differs between AP vendors and is not available in Zephyr's ESP32 driver.

## Decision

- With 0 or 1 Stored network the Node behaves as before: `CONNECT_STORED`, retry after 10 s, no scans.
- With 2 or more, the Node decides itself. A Candidate is one visible access point of a Stored network (SSID + BSSID). On every connect attempt it scans, ranks the Candidates by RSSI and connects to the best one by SSID and BSSID. If that fails, it tries the next one, then retries after 10 s, as before. Setup mode still opens only when no network is stored.
- While connected it runs a Background scan every `scan_interval` (default 300 s), or every 60 s when the current RSSI is below `roam_threshold`. It switches when all of these hold: the current smoothed RSSI is below `roam_threshold` (default −70 dBm), a Candidate is at least `hysteresis` above it (default 8 dB), this held for `confirm_scans` scans in a row (default 2), and at least `hold_down` passed since the last switch (default 600 s). A failed switch returns to the previous Candidate and blocks the failed one for `hold_down`.
- Telemetry lives in RAM only: one row per Candidate, no history.
- Stored networks stay in Zephyr `wifi_credentials` (settings backend), with up to 4 entries. The roaming settings are new Fields under `node/` (ADR-0003).

## Consequences

- Deployed Nodes with one network change nothing: same keys, same path, no scans.
- Each scan takes the radio off-channel for about 1–2 s. MQTT may see a short delay. This is the price of measuring, kept rare by the default interval.
- The Node switches APs of the same SSID too, without any help from the APs.
- The rule is a pure function, tested on `native_sim` with scripted scans.
- No fast roaming (802.11r): a switch is a full disconnect and reconnect, a few seconds without network.
