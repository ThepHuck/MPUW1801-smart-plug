# Changelog

## 0.2.0-dev — unreleased

- Adapt relay project's direct /wifi provisioning flow, cookie-free setup CSRF, SDK reconnection, 500 ms queued attempts, progress page and successful-connection AP grace period.
- Keep setup available offline/after failure, avoid Wi-Fi-only save reboots and repeated station restarts during provisioning, and increase HTTP response/intake timeouts for captive browsers.

- Add protected recovery-password rotation with current-password verification, confirmation, atomic identity persistence, reset retention, and delayed AP restart preserving Wi-Fi/OTA settings.
- Accept 12–63-character recovery passwords and recommend 16 random alphanumeric characters; generate that length only for new private seed files.
- Replace browser setup Digest prompts with an AP-only HTML login, short-lived cookie sessions and per-session CSRF; retain Digest for scripted management.
- Handle common captive probes with login redirects, and test the production portal handlers against a host HTTP adapter.

- Add explicit serial bootstrap instructions/tooling for normal firmware installed onto erased storage, with erased-filesystem migration regression tests.
- Add secret-free boot, filesystem, migration, and AP refusal diagnostics; expose build environment and migration state.
- Return JSON `null` for disconnected station RSSI and verify matching LittleFS boundaries across every build artifact.

- Add bounded, versioned LittleFS configuration, CRC validation, atomic replacement, backup recovery, and a persistent reset marker.
- Add protected local provisioning with separate station, recovery AP, and configurable OTA credentials; keep recovery identity through configuration resets.
- Add non-blocking station attempts, configurable 30-second timeout, optional automatic fallback AP, default ten-minute configured AP expiry, and indefinite unconfigured provisioning.
- Add debounced runtime short/long presses, reset-on-release, and GPIO2 release guards for application reboots.
- Preserve the original HTTP power API and GPIO polarity; add Digest-authenticated management and memory-only diagnostics.
- Add bounded non-blocking HTTP intake, AP-only configuration, CSRF protection, and secret-free responses.
- Add temporary migration environments, explicit filesystem initialization, private recovery-key generation, and migration/recovery documentation.
- Pin the existing ESP8266 platform version; remove private credentials from normal builds and read uploader authentication only for explicit OTA uploads.
- Add host behavior tests and build/artifact capacity auditing. Hardware validation remains pending; no deployment or release tag has been created.

## 0.1.1 — validated baseline

- Local HTTP control/status, debounced physical control, active-low outputs, Wi-Fi station connectivity, heartbeat diagnostics, and password-protected ArduinoOTA.
- Immutable release tag points to `104665e`; actual mains relay validation remains pending.
