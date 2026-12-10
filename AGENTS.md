# MPUW1801 Smart Plug Firmware

## Active iteration: v0.5.0 on v0.5-API

This section supersedes historical iteration/authorization notes below. The owner requested a new branch and the API from power-on-delay-smart-relay, including guide/scripts/examples. Branch v0.5-API starts from released/merged v0.4.1. The owner subsequently authorized version 0.5.0, committing/publishing the branch, creating tag/release v0.5, and opening/merging a PR into main. Device upload, erase, configuration reset and private credential changes remain unauthorized. Keep migration binaries and private credentials out of Git and release assets. Hardware validation remains pending.

The reference API source/docs/client were reviewed at relay commit 489579d7a8d15da49803f3daaca8b0b057234aea. /api/v1 uses its bearer format, resource fields, schedule ETags and key-expiration policies; adapters preserve MPUW1801 hardware and existing managers. ArduinoJson is pinned to 6.21.6. BoundedWiFiServer routes API requests before consuming headers/body, passing only the request-line prefix to the bounded parser. Authenticate before body allocation, reauthenticate before dispatch, keep legacy replay behavior, and service button/network/timer/schedule work during bounded API reads. Never log request bodies or secrets. Limits: 4096 body, 2048 headers, 512 line, nesting 5, header 5 seconds / total 10 seconds. Full 32-entry schedule replacement must fit these limits and the JSON arena.

API keys: five full-admin slots, esp_ plus 64 hex, SHA-256 only in atomic 808-byte AK01/CRC /api-keys.dat. Web enrollment/revocation requires the existing admin session and CSRF. No-expiration keys work offline; expiring keys wait for fresh NTP after every boot. Latch expired keys and retry failed expiration writes without routine log writes. Reset markers suppress stale keys and commit an empty record before clearing. Invalid key storage fails closed; explicit protected key issuance may repair it. Shared encoded-key scratch avoids large serialized-record locals on the 4 KiB continuation stack; storage transactions and /write.tmp are serialized. This still needs hardware stack/heap stress validation.

Config schema 2 is 281 bytes, adding displayName and startupDelaySeconds to the atomic network record. Continue reading 212-byte schema 1, importing delay from valid PD01 without writing at boot. Recovery identity stays schema 1; never tie it to plug::SCHEMA. /power.dat retains last-command authority; schema 2 owns configured delay, keeping PATCH config atomic. /schedules.dat and /web-auth.dat formats are unchanged. Protect pending Wi-Fi transactions against conflicting config patches. Schema-2 downgrade limits are documented in API_GUIDE.md; do not promise old firmware can read it.

The legacy public UI and /status, /on, /off, /toggle remain unauthenticated. API key protection applies only to /api/v1. API hostname changes use the existing guarded reboot; OTA remains independently authenticated. All existing GPIO, startup/OTA safety, open AP preference and no-RTC constraints below remain applicable. See API_GUIDE.md, examples/ and docs/VALIDATION.md. Host tests/builds do not establish physical API, stack/heap, Wi-Fi reconnect, OTA boot or mains-relay correctness.

Publication iteration: firmware version 0.4.1 / 0.4.1+migration on v0.4.0-delay-schedule. The owner reports that the development firmware seems to be working and explicitly authorized committing and publishing this branch to GitHub. This overrides earlier no-push statements for this publication only. No device upload, flash erase, configuration reset, merge, release tag or GitHub release is authorized. The owner's general working report does not independently confirm mains relay validation or every scheduler/RTC/OTA edge case; retain the documented hardware limits.

Current iteration is 0.4.1 (migration 0.4.1+migration) on v0.4.0-delay-schedule. Schedule management (/schedules, /schedules/time, /schedules/save, /schedules/delete, /clock) uses the existing admin session and CSRF middleware; public power API remains unchanged. Ported relay semantics: 32 entries, hour 0-23, minutes 0-55 in steps of 5, delays 5/10/15/30/60, Sunday-first weekdays; NONE/ALL mean daily; reject overlapping day/time entries. /schedules.dat uses a new 441-byte SC01/CRC atomic record, separate from all credentials/power settings. Missing records mean no schedules; invalid records disable scheduling until an explicit protected save succeeds. Reset markers suppress old schedules and commit an empty schedule record before clearing; finish Wi-Fi setup after a reset before editing schedules. NTP defaults pool.ntp.org / hourly / Etc/UTC, intervals 1-6 hours, 461 flash-resident named zones/DST rules. No battery-backed RTC: trust only a fresh from-SNTP callback after every boot, not a retained wall clock. Continue on libc clock after later Wi-Fi loss; no automatic missed-time catch-up. Per-entry day high-water guards survive edits/deletions but not reboot; busy/active-timer events are consumed and skipped. Scheduled cycles keep ESP running, persist target ON without transient OFF writes, and use the existing PowerManager countdown; they may turn ON a previously OFF outlet. Manual controls and OTA safety cancel countdowns. No routine clock/guard writes. Existing startup restoration remains NTP-independent. No upload, reset, push, merge or tag is authorized by this task.

Current iteration: version 0.4.0-dev (migration 0.4.0-dev+migration) on feature/v0.3.0-web-interface. New power behavior supersedes unconditional startup OFF after initialization: GPIO13 always initializes OFF, then a non-blocking startup timer restores ON only when the last successfully persisted user command was ON. Default delay 60 seconds, 1-4294967 seconds, configured through authenticated/CSRF-protected POST /configure/power-delay. Manual commands cancel the timer and apply immediately. OTA/reboot safety OFF cancels timers without overwriting remembered user state; output remains OFF throughout OTA. A dedicated 13-byte PD01/CRC /power.dat stores delay and last command using atomicWrite, without changing credential schemas. Missing/corrupt/unmounted state never automatically turns ON. Reset markers force OFF even if deleting old power state was interrupted; before clearing the marker, commit OFF while preserving delay edits made during provisioning. First upgrade from firmware without power-state storage stays OFF. No countdown/heartbeat flash writes; identical saved commands skip writes. Public root polls /status every second to display remaining countdown or configured delay. GPIO2 boot/reboot requirements and mains-validation limitation remain unchanged. No device upload or release tag is authorized by this task.

Current version is 0.3.1-dev (migration: 0.3.1-dev+migration) on feature/v0.3.0-web-interface. The user confirmed first-use password saving works after the HTTP fragmentation fix. Admin password rotation is available on /configure, /wifi and advanced configuration via authenticated POST /configure/password: current-password verification, 8-128 printable ASCII new password plus confirmation, session CSRF and one-second attempt limit. Atomic replacement requires a valid existing verifier. Change in-memory verifier and invalidate all configuration/AP browser sessions only after persistence succeeds; preserve all network/OTA/recovery settings and do not reboot. Password rotation is locally tested/compiled but not hardware-validated. HTTP replay storage is now 4 KiB to accommodate three encoded password fields; body/header/deadline limits remain unchanged. No uploads or device credential changes were performed by the agent.

HTTP transport fix: never gate full HTTP requests with WiFiClient::peekBytes(), which only exposes the first lwIP receive buffer in the installed core. BoundedWiFiServer consumes fragments into the existing 2 KiB server buffer, then BufferedWiFiClient replays only validated bytes through shared read/peek cursors. Preserve the five-second intake deadline, request bounds and close-after-response pipeline guard. Clear consumed/abandoned bytes and never log request contents. Regression coverage includes split headers/body, every split point and malformed/oversized/slow requests. Hardware validation of password enrollment remains pending; no device action was performed.

Latest v0.3.0 requirement: configuration is password protected, independent of recovery/OTA/Wi-Fi credentials. With no /web-auth.dat, clicking Configure prompts first-use password+confirmation; username is permanently admin. Subsequent visits require a ten-minute configuration session. Protect /configure, /wifi, and mounted advanced configuration mutators against bypasses; keep public root and power endpoints unauthenticated. Retain CSRF and fixed-message diagnostics. /web-auth.dat stores versioned salted PBKDF2-HMAC-SHA256 (10,000 rounds) plus CRC through atomicWrite; invalid records fail closed. The password survives ordinary configuration reset; forgotten-password recovery currently requires explicit physical serial storage recovery. No device upload, password setup or private credential modification occurred. Earlier blank-portal policy is superseded for configuration pages, not the open AP itself.

Current development: v0.3.0-dev on feature/v0.3.0-web-interface, branched from the user's clean main workspace. Main power controls remain unauthenticated. /configure is intentionally available on the trusted LAN and AP without a password, with CSRF protection, for hostname and Wi-Fi settings. Preserve station/OTA credentials when omitted, validate lowercase hostname labels, open fallback AP before testing changed networks, and defer hostname-related reboots until GPIO2 release. Existing advanced recovery/configuration routes remain AP-only. Do not upload or push without further authorization. Earlier v0.2.0 entries below are historical context.

2026-12-10 provisioning update: follow power-on-delay-smart-relay's direct /wifi AP-only, setup-CSRF form, AP+STA / 192.168.4.1 wildcard DNS, 500 ms queued attempt, SDK auto-reconnect and save-after-connect flow. Do not repeatedly call WiFi.begin while the AP is active; do not reboot for Wi-Fi-only changes. Keep setup available offline/after failure and close ~30 seconds after successful connection/save. The old offline AP expiry is superseded; ap_lifetime stays in schema/API for compatibility only. Retain the owner's open AP / blank portal password preferences unless they explicitly choose otherwise. Advanced hostname/OTA changes still reboot under GPIO2 release guard. See docs/RELAY_PROVISIONING.md.

Latest owner override: captive setup portal authentication uses a blank password, with no username/password prompt. Preserve the AP-only active-window guard, browser sessions and CSRF. Stored recovery credentials still protect scripted management and credential rotation; do not erase or rewrite private credentials to implement blank portal access.

Current owner override: the setup AP intentionally has no Wi-Fi password; the owner explicitly accepted the risks. Preserve recovery-password portal/management authentication, AP-interface restrictions, and CSRF. Earlier instructions requiring WPA2 are superseded for the setup AP only.

## Project overview

This project replaces the abandoned cloud-dependent firmware on the 100 Percent HomeLink MPUW1801 smart plug with locally controlled, open-source firmware.

The original manufacturer's application no longer allows authentication or provisioning. The objective is to restore the hardware's functionality without any external cloud dependencies.

## Development environment

- Windows 11
- Visual Studio Code
- PlatformIO
- Arduino ESP8266 framework
- PowerShell
- WSL available for binary analysis
- Git and GitHub
- Repository: https://github.com/ThepHuck/MPUW1801-smart-plug
- Current baseline: v0.1.1
- Baseline commit: 104665e
- Development branch: feature/wifi-provisioning (verify actual branch)
- Serial programmer: IOTMCU ESP LINK v1.0
- Serial port: COM3
- Serial monitor baud: 115200
- ROM bootloader baud: 74880

## Hardware specifications

- Model: MPUW1801
- Wi-Fi module: Ai-Thinker ESP-12F
- Processor: ESP8266EX
- Flash capacity: 4 MB
- Crystal frequency: 26 MHz
- CPU operating frequency: 80 MHz in replacement firmware
- PlatformIO board: esp12e
- Flash mode: DOUT
- Linker script: eagle.flash.4m1m.ld
- Single multifunction physical button
- Red power-state LED
- Blue Wi-Fi status LED
- AC relay
- Buzzer
- Original current-monitoring functionality

## Reverse-engineered GPIO assignments

| GPIO | Function | Active state | Status |
|---|---|---|---|
| GPIO0 | Bootloader selection | LOW | Confirmed |
| GPIO2 | Physical button | LOW | Confirmed |
| GPIO4 | Unknown | Unknown | Leave undriven |
| GPIO5 | Not connected | N/A | Confirmed |
| GPIO12 | Blue Wi-Fi LED | LOW | Confirmed |
| GPIO13 | Power-state output / red LED | LOW | Confirmed logic; actual AC relay pending |
| GPIO14 | Unknown | Unknown | Leave undriven |
| GPIO15 | Unknown | Unknown | Leave undriven |
| GPIO16 | Not connected | N/A | Confirmed |
| ADC | Potential current monitoring | Unknown | Deferred |

GPIO2 is a boot-strapping pin. Holding the physical button during reset prevents normal boot and previously produced repeated illegal-instruction exceptions.

Do not implement configuration or factory-reset functionality that requires holding the button during startup. Long-press actions must occur after successful boot.

GPIO13 follows the original firmware's commanded outlet state. Actual AC relay switching must be independently verified.

## Programming harness

The ESP LINK programmer uses target-side serial labels. Connect TXD to TXD and RXD to RXD.

| Wire color | Signal |
|---|---|
| White | 3.3V |
| Gray | GND |
| Purple | TXD |
| Blue | RXD |
| Green | GPIO0 / IO0 |
| Orange | RST |
| Yellow | EN |

Leave programmer IO2 disconnected.

The original PCB also has four factory test pads, left to right: GND, TXD, RXD, GPIO0.

Never connect household AC while the programming harness is attached. All exposed-board development must use safe low-voltage power. Remove the programming harness and fully reassemble the enclosure before mains-powered testing.

## Original factory firmware

The original 4 MB firmware has been backed up and preserved outside the repository.

Multiple flash reads were compared. All differences were confined to sector 1020, 0x3FC000–0x3FCFFF. Repeated reads without restarting the firmware produced identical sector hashes.

Original firmware details:

- Bootloader: 1.4(b1)
- SDK: Espressif Non-OS SDK 1.5.2
- Application version: v52-b1
- Base project model: WP01
- Effective product code: 11
- Active factory application: user2 at 0x101000
- Original firmware contained SmartConfig, WPS, TCP/UDP services and current-monitoring routines.
- ESP-Touch provisioning was attempted on Android and iOS without success.

Factory firmware was subsequently erased and replaced.

Do not commit original firmware dumps or compiled binaries containing private credentials.

## Current validated functionality

Version 0.1.1-diagnostic successfully implements:

- Wi-Fi station connectivity
- DHCP
- Local HTTP web interface
- Physical button control with debounce
- GPIO13 active-low power-state control
- GPIO12 active-low Wi-Fi indicator
- JSON status reporting
- Serial heartbeat every 15 seconds
- Password-protected ArduinoOTA
- Default commanded power state OFF on startup
- Wi-Fi reconnection following OTA reboot

OTA firmware transfer, authentication, reboot, Wi-Fi reconnection and updated firmware version were successfully verified.

Actual AC relay operation remains pending unless the user subsequently confirms it.

## Existing HTTP API

Preserve backward compatibility with these endpoints:

| Method | Endpoint | Purpose |
|---|---|---|
| GET | / | Local web interface |
| GET | /status | JSON device status |
| POST | /on | Command power ON |
| POST | /off | Command power OFF |
| POST | /toggle | Toggle power |

Current JSON fields:

- device
- firmware
- power
- ip
- rssi
- uptime
- free_heap

The existing HTTP API is unauthenticated and is currently intended for trusted local testing. Authentication is planned for a future release.

## Credentials and repository security

Private credentials are stored in:

- include/secrets.h
- secrets.ini
- include/migration_secrets.h (v0.2.0 migration/bootstrap recovery key only)

All private credential files are excluded by .gitignore.

Sanitized templates are tracked:

- include/secrets.example.h
- secrets.example.ini

Never expose, print, commit, or include actual credentials in documentation or generated code examples.

When rotating the OTA password, the uploader must authenticate using the currently running firmware's password, while the new firmware contains the replacement password.

## Build and upload commands

Serial build:

    pio run -e mpuw1801

Serial upload:

    pio run -e mpuw1801 -t upload

OTA upload:

    pio run -e mpuw1801_ota -t upload

Serial monitoring:

    py -m serial.tools.miniterm COM3 115200 --dtr 0 --rts 0

Avoid the miniterm --raw option on Windows because it previously caused the terminal to hang during shutdown.

Do not perform serial flashing, flash erasure, OTA uploads, Git pushes, merges or release tagging without explicit user authorization.

## Next release: v0.2.0

The current development objective is to eliminate compiled-in Wi-Fi credentials and add local provisioning.

Implement:

- Local Wi-Fi configuration portal
- LittleFS persistent configuration storage
- Configurable device hostname
- Fallback configuration access point
- Non-blocking Wi-Fi connection and reconnection
- Configurable OTA credentials
- Long-press button functionality
- Improved memory and reset diagnostics

Desired physical button behavior:

- Short press: toggle outlet
- Hold approximately 5 seconds: enter configuration mode
- Hold approximately 15 seconds: clear configuration and return to provisioning mode
- Never require a button press during startup

Ensure a long press does not also trigger a short-press relay toggle.

Use safe startup states and preserve existing GPIO polarity.

The device must continue processing physical button actions when Wi-Fi is unavailable.

Provide a migration path for devices currently running v0.1.1 so that existing OTA access is not unintentionally lost.

The configuration AP must not expose saved passwords. Protect configuration access appropriately.

## Future roadmap

| Version | Planned features |
|---|---|
| v0.1.1 | Validated diagnostic baseline |
| v0.2.0 | Wi-Fi provisioning and persistent configuration |
| v0.3.0 | Improved web interface and hostname configuration |
| v0.4.0 | Power-on delay and configurable restoration behavior |
| v0.5.0 | MQTT and HTTP API authentication |
| v0.6.0 | Advanced diagnostics and memory optimization |
| v1.0.0 | Validated stable release |

Buzzer and energy monitoring functionality are optional future enhancements.

## Development guidelines

- Review the existing source before making changes.
- Preserve validated hardware behavior.
- Keep unidentified GPIOs undriven.
- Use non-blocking state machines instead of lengthy blocking delays.
- Minimize unnecessary dynamic String allocation and heap fragmentation.
- Monitor free heap, heap fragmentation, maximum free block size and reset reason.
- Maintain OTA functionality between releases.
- Compile and validate changes before recommending deployment.
- Clearly distinguish compiled, tested and unverified functionality.
- Avoid unnecessary dependencies.
- Keep the firmware completely independent of cloud services.
- Maintain semantic versioning.
- Do not modify or move existing release tags.
- Update documentation as functionality changes.
- Keep changes focused on the current release.

The user's existing related project is https://github.com/ThepHuck/power-on-delay-smart-relay. It may be referenced for API conventions and reusable functionality, but MPUW1801 should remain a standalone project for now.

## v0.2.0 implementation decisions (2026-12-09)

The feature branch now implements `0.2.0-dev`; this is not a hardware-validated release. `v0.1.1` remains the immutable known-good baseline. No flashing, uploads, erasures, pushes, merges, or tags are authorized by the implementation task.

- `include/core.h`: portable configuration validation/encoding, button state machine, recovery policy, and migration eligibility. `src/storage.cpp`: LittleFS persistence. `src/network.cpp`: station/AP lifecycle. `src/portal.cpp`: local portal, protected management, and physical serial maintenance. `src/main.cpp`: safe GPIO startup, orchestration, diagnostics, and OTA.
- Keep the existing 4m1m flash layout, DOUT and 80 MHz settings. LittleFS auto-format is disabled. Formatting is allowed only through an explicitly requested initialization/recovery operation, never as a mount-failure fallback.
- `/identity.dat` stores the separate recovery key. `/config.dat` and `/config.bak` contain schema-1 configuration records with explicit little-endian encoding and CRC32. `/reset.flag` takes precedence over both configuration copies and prevents credential resurrection. A save replaces both copies before clearing a reset marker.
- Default station attempt timeout is 30 seconds, configurable 5–300. Automatic fallback is configurable. Configured AP lifetime defaults to 600 seconds, configurable 60–3600. Only one automatic window is allowed per outage; station retries continue after expiry. Unconfigured provisioning is indefinite when recovery identity is available. Never create an open AP if identity is missing.
- Recovery key also authenticates HTTP Digest management (`admin`, realm `MPUW1801`). Station and OTA credentials are independent. Configuration routes are AP-only, management POSTs require a per-boot CSRF token, and no HTTP factory-reset endpoint exists. Existing power routes remain unauthenticated and backward compatible.
- HTTP intake waits non-blockingly for a complete request before framework parsing: 2,048-byte request, 512-byte line, 1,536-byte body, 1.5-second intake deadline. Reject multipart/chunked input and close response connections to prevent bypassing intake through persistent connections.
- Runtime button: short release toggles; 5 seconds opens setup; 15 seconds arms reset, committed only after release. Startup-low samples are ignored until release. All application reboots wait for stable GPIO2 HIGH. OTA locks commanded power OFF. Actual ArduinoOTA transfer processing remains blocking.
- Normal environments do not import private headers. Migration environments import legacy settings plus a private recovery key, seed only pristine mounted storage, and use AP-only RAM bootstrap on mount failure. Never silently reimport after a committed identity or reset marker. An interrupted seed with committed identity requires portal recovery.
- OTA digests and hostname changes apply after a controlled reboot because ESP8266 ArduinoOTA setters are initialization-only. Firmware OTA preserves LittleFS; filesystem OTA is rejected before data writes. Upload authentication always uses the running password. Successful transfer does not establish a successful boot.
- Routine events use a fixed 24-entry RAM ring with enum-only messages. No diagnostic flash writes and no credential/hash output.
- The uploader wrapper calls the installed ESP8266 transport without secret command-line flags or upstream debug logging. Do not enable framework HTTP debug logs on a configured device; upstream debug traces can contain authentication material.
- Platform pinned to espressif8266 4.2.1 / Arduino 3.1.2; no external runtime libraries added. Normal builds do not require secrets.ini; the upload-only script reads it for an explicit OTA upload target.
- A private recovery key was generated locally into ignored `include/migration_secrets.h` without displaying it. Record it privately before any deployment. Migration binaries and ELF/MAP/cache outputs remain private under ignored `.pio/`; never attach them to releases.

See README.md and docs/MIGRATION.md for operation and stage-specific recovery. See docs/VALIDATION.md for final measured build/test results and outstanding hardware checks. Host simulation validates policy and recovery ordering, not ESP8266 radio, real flash durability, OTA boot success, or mains relay switching.

Local validation completed: all four normal/migration build environments compile; 4,374 sanitized host behavioral checks pass. Normal static RAM is 35,772 bytes, linked flash 389,911 bytes, BIN 394,064 bytes. Migration static RAM is 36,056 bytes, linked flash 390,763 bytes, BIN 394,912 bytes. Estimated OTA staging is 2,748,416 bytes for either current image, with the separate approximately 1 MiB executable limit unchanged. Normal BIN/ELF artifacts pass a private literal scan for legacy/bootstrap secrets. Uploader fixture tests also pass. These are compile/simulation results only; no v0.2.0 device deployment or hardware test has occurred.

## First-install investigation after user serial deployment

The preceding validation record describes the initial implementation. The user subsequently manually serial-flashed the initial normal `0.2.0-dev` image (reported sketch size 394,064) and confirmed successful low-voltage boot with `mount_failed`, unconfigured station, inactive AP, and no OTA. The flash had been fully erased before v0.1.x, which never initialized LittleFS. These readings identify a normal-image first-install procedure issue, not evidence of partition mismatch. The normal image has no embedded recovery key and must refuse an unsecured AP. Migration/provisioning and actual mains switching remain hardware-unverified.

Follow docs/SERIAL_RECOVERY.md for exact commands: serial `mpuw1801_migration` upload, explicit runtime serial INITIALIZE (or authenticated AP initialization), independently verified persisted migration, then normal `mpuw1801` firmware-only upload. The agent must not execute uploads/initialization without separate authorization. Normal-image bootstrap through physical serial is also possible but requires manual Wi-Fi/OTA entry and intentionally latches out later automatic migration seeding.

New secret-free serial diagnostics explain image/environment, mount failure with auto-format disabled, migration progress, explicit format/remount, physical maintenance eligibility, and missing recovery identity. Fixed messages reside in flash. New status fields are `build_environment` and `migration_state`; `rssi` is a number while connected and JSON null while disconnected, as explicitly requested by the user.

The host-only tools/serial_bootstrap.py helper reads the ignored key locally, sets DTR/RTS false before opening serial, prompts for a runtime five-second hold and release, and sends INITIALIZE without echoing credentials. It never sends RECOVER or uploads firmware. Only fake-serial tests/help were run by the agent; COM3 was not opened.

Regression tests now cover repeated erased-storage boots with auto-format disabled, explicit formatting/remount/seeding, preservation of identity/reset latches, secret-free diagnostic messages, and null RSSI. Artifact auditing verifies every environment's ELF LittleFS boundaries [0x300000, 0x3FA000), 1,024,000 bytes, page 256/block 8,192, and DOUT/4 MB image headers. See the latest docs/VALIDATION.md entry for current build sizes and test counts.

## Recovery-password rotation and captive portal login

The user reports successful runtime configuration-mode entry and WPA2 AP association using the existing recovery password. The captive window displayed an authorization response: the old portal redirected probes to a Digest-protected /config route, expecting admin/current recovery password. This confirms AP access only; new login/rotation behavior remains device-unverified. Do not upload, reset, or change private credential files without authorization.

- Current recovery password policy is 12–63 printable ASCII characters, recommending 16 random alphanumeric characters. Existing longer passwords remain valid. The generator applies the recommendation only to new files and never overwrites an existing private header. No private credential file was modified during this task.
- Browser /login and configuration require the active protected AP and AP interface. They use HTML form login (admin/current recovery password), two bounded ten-minute host-only HttpOnly/SameSite=Strict cookie sessions, random per-session CSRF, and one-second login/reauth rate limits. Sessions bind to AP generation and expire on AP restart/closure, logout, reboot or password change.
- Scripted management retains Digest authentication and CSRF. Browser configuration never falls back to a Digest challenge. Captive probe routes redirect to fixed numeric login/config URLs only on the AP, with no 401 or false Internet-success response. Station control/API behavior is retained; AP root becomes the login landing redirect.
- POST /config/recovery-password requires a portal session, CSRF, current_password, new_password and matching confirm_password. It atomically replaces identity only; Wi-Fi/OTA records and reset markers are preserved. Update RAM only after persistence succeeds. On success invalidate sessions/CSRF and schedule the WPA2 AP restart after a one-second response grace period; no device reboot or power command change. Failures keep old access; unchanged passwords cause no write/restart.
- Core/session/storage/radio policies and production portal handlers are tested locally with fakes. Phone captive-window rendering, real cookie transport, radio reconnect and actual flash durability still need authorized device validation. See docs/PORTAL_AUTH.md and the latest docs/VALIDATION.md entry.
