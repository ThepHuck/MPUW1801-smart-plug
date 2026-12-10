# Changelog

## 0.5.0

- Add the related relay project's `/api/v1` resources and bearer-key format: status, config, password, Wi-Fi operations, time/time zones, schedule collection and individual CRUD, relay, countdown and key management. Preserve the public legacy power API.
- Add five persistent named API-key slots, one-time secret display, hashed storage, revocation and no-expiration/day/date policies. Require fresh NTP for expiring keys; preserve monotonic expiration and local-date DST semantics. Add admin-session/CSRF-protected key management to Configure.
- Enforce bounded HTTP/JSON intake, authenticate before buffering bodies, service controls during reads, reject ambiguous framing and use schedule ETags/If-Match. Preserve OTA safety and GPIO2 reboot-release guards.
- Add friendly name and schema-2 configuration so name/hostname/startup-delay changes persist together. Read schema 1 and import the existing delay without automatic writes; retain separate recovery identity schema, credentials, power intention and schedules. Reset clears API keys while retaining admin/recovery credentials.
- Add API guide, Python client, PowerShell/curl wrappers, safe schedule example and JSON fixtures. Add production-handler/key/crypto/storage compatibility tests. All four environments compile; physical API and load validation remain pending. No deployment or publication performed.

## 0.4.1

- Port the related relay project's 32-entry weekly power-cycle schedules, edit/delete/new forms, day selectors, five-minute slots, delay choices and overlap validation.
- Add protected NTP server, 1–6 hour sync interval, 461-zone DST-aware selection and a live local clock, with explicit no-battery-backed-RTC and drift notes. Require a fresh NTP sync after every boot; continue on the device clock after later Wi-Fi loss.
- Persist schedules/time settings atomically in a separate CRC-checked LittleFS file. Preserve existing credential and startup-delay formats, block stale schedule resurrection after reset, and leave upgrades with no schedules configured.
- Integrate scheduled outlet OFF/ON countdowns with public timer status, manual cancellation and OTA/reboot guards. Skip missed/busy occurrences; keep per-day execution guards across edits/deletions while running.
- Add scheduler, DST, NTP-adapter, atomic recovery and protected-route regression tests. No firmware deployment is implied by this development version.

## 0.4.0-dev — unreleased

- Add authenticated startup-delay configuration, default 60 seconds, following the relay project's non-blocking timer and manual override pattern. Restore ON only for a saved ON command; otherwise stay OFF.
- Persist delay and last user command atomically in a separate CRC-checked LittleFS record, preserving credential formats. First upgrade with no saved state stays OFF.
- Show live countdown or configured delay on the public main page, polling status once per second; add timer and power-persistence status fields without changing existing API fields.
- Cancel countdowns for manual controls, OTA and reboot; safety OFF preserves user state for the next boot. Keep reset markers authoritative over stale ON records.
- Add countdown, rollover, recovery, write-failure, atomic replacement and protected configuration tests. Hardware validation remains pending.

## 0.3.1-dev — unreleased

- Add Change admin password forms to main and advanced configuration, with current-password verification, new-password confirmation, CSRF and rate limiting. Keep username fixed as admin.
- Atomically replace the salted verifier only when the existing record is valid; retain the old password/session on persistence failure, and invalidate all browser configuration sessions after success.
- Preserve Wi-Fi/OTA/recovery credentials and configuration-reset retention without rebooting. Add storage and handler regressions for password rotation.
- Increase bounded HTTP intake to 4 KiB for three maximum-length URL-encoded password fields, retaining body/header/time limits and fragmentation handling.

## 0.3.0-dev — unreleased

- Fix connection resets before form handlers when browser POST headers and body arrive in separate TCP buffers; retain bounded intake and replay validated requests to the framework.
- Add credential-free password-enrollment and HTTP intake diagnostics, plus fragmented-request transport regression tests.
- Require first-use configuration-password setup and subsequent session login with fixed username admin, while keeping main power control public.
- Store a salted PBKDF2-HMAC-SHA256 verifier atomically in LittleFS; protect alternate configuration routes and fail closed on damaged authentication records.

- Start feature/v0.3.0-web-interface from the current main baseline.
- Add a public responsive power-toggle page and Configure button, inspired by the relay project.
- Add CSRF-protected LAN/AP hostname and Wi-Fi configuration, preserving saved secrets and existing API behavior.
- Validate hostname labels; apply hostname-only changes through a safe reboot and queue network changes with setup AP recovery available.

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
