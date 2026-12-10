# v0.2.0-dev validation record

## v0.5.0 publication validation

The owner authorized version 0.5.0, publication of v0.5-API, tag/release v0.5, and a PR merged into main. Final firmware versions are 0.5.0 / 0.5.0+migration. Behavior is unchanged from the API implementation recorded below. All four environments rebuild successfully, the same native suites and 17 Python tests pass, and layout/normal-artifact private-literal audits pass. No hardware upload, erase, reset or private credential change is part of publication. Hardware API/load/OTA validation remains pending.

| Environment | Static RAM | Linked flash | Firmware BIN | OTA staging estimate |
|---|---:|---:|---:|---:|
| mpuw1801 | 50,100 B | 500,327 B | 504,480 B | 2,637,824 B |
| mpuw1801_ota | 50,104 B | 500,331 B | 504,480 B | 2,637,824 B |
| mpuw1801_migration | 50,612 B | 501,591 B | 505,744 B | 2,637,824 B |
| mpuw1801_migration_ota | 50,616 B | 501,595 B | 505,744 B | 2,637,824 B |

The executable limit remains 1,044,464 B and normal-image headroom is 539,984 B. The release contains source/documentation only; private settings, migration artifacts and local build/test output remain excluded. Existing legacy power endpoints remain public; bearer protection applies to /api/v1 only. Follow the hardware procedure below, checking for firmware 0.5.0 rather than the earlier development suffix.

## v0.5.0-dev API implementation — local validation

Implemented on new branch `v0.5-API` from clean released/merged v0.4.1. API source, policies, guide and client reviewed from power-on-delay-smart-relay commit `489579d7a8d15da49803f3daaca8b0b057234aea`; [API_GUIDE.md](../API_GUIDE.md) describes compatibility and MPUW1801-specific persistence/upgrade behavior. No device access, upload, erase, reset, credential rotation, commit or publication was performed for this iteration.

Local checks pass:

- **5,799** core/storage/network/power checks, including schema-1 to schema-2 read compatibility, unchanged recovery identity version, imported startup delay without boot-time writes, schema-2 delay authority, key-record corruption/reset suppression and unchanged credential fixtures.
- **4,969** schedule/storage/DST checks, including collection replacement and retained execution guards; production NTP adapter and reference compile-time schedule/API policy assertions.
- **1,190** production API/key/service checks using real ArduinoJson and BearSSL/PBKDF2 with simulated sockets, filesystem, time and hardware. Cover every resource, typed/unknown-field validation, authorization before body reads, bearer hashing/non-disclosure, key slots/revocation/expiry and persistence failures, NTP-unavailable rejection, local-date DST boundaries, clock rollback, in-flight revocation, password/session invalidation, Wi-Fi operation IDs, queued-config conflicts, guarded hostname reboot, schedule ETags, a full 32-entry/seven-day replacement, fragmented/slow requests and control-task servicing. Native builds use address/undefined-behavior sanitizers. They do not prove live lwIP/flash timing.
- **362** production portal checks, the **211** legacy HTTP split points plus raw API routing for PUT/PATCH/DELETE, and the real PBKDF2 known-answer fixture.
- **17** Python tests, including six reference client transport/ETag/error tests; example CLI help and shell/PowerShell syntax checks. Tests never connect to the device or invoke an upload.
- All four PlatformIO builds, normal BIN/ELF private-secret-literal scans, flash layout/DOUT checks and whitespace validation.

| Environment | Static RAM | Linked flash | Firmware BIN | OTA staging estimate |
|---|---:|---:|---:|---:|
| mpuw1801 | 50,104 B | 500,331 B | 504,480 B | 2,637,824 B |
| mpuw1801_ota | 50,116 B | 500,335 B | 504,480 B | 2,637,824 B |
| mpuw1801_migration | 50,616 B | 501,595 B | 505,744 B | 2,637,824 B |
| mpuw1801_migration_ota | 50,628 B | 501,599 B | 505,744 B | 2,637,824 B |

The executable window remains **1,044,464 B**, with **539,984 B** headroom for the normal image. OTA staging space is a separate layout estimate, not a promise that executables larger than the executable window will run. All environments retain LittleFS offsets `[0x300000, 0x3FA000)`, size 1,024,000 B, 256-byte pages/8,192-byte blocks, DOUT and 80 MHz. Static RAM leaves approximately 31 KiB before runtime allocations; the maximum schedule JSON arena/body and crypto/storage call depth need on-device testing. Large key-record serialization uses shared scratch rather than nested stack buffers. No on-device heap/stack watermark has been measured.

### Recommended hardware validation after separately authorized deployment

Use the **normal** environment for an existing v0.4.1 device; no migration, format or filesystem upload. Keep household AC disconnected while the programming harness is attached. These steps are recommendations, not actions performed by the agent.

1. Record existing nonsecret status, hostname, startup delay and schedules; privately retain recovery access. After an authorized update, verify a fresh `0.5.0-dev` boot, stable station connectivity, admin login, unchanged OTA availability/settings and saved power intention. Confirm schema-1 settings load before any save; then save a friendly name and verify schema 2 and persistence after restart. Transfer success alone does not establish successful boot.
2. Open Configure → API keys, generate a no-expiration test key and use the read-only examples for status/config/time/schedules. Confirm missing, wrong and revoked keys get 401, cookie-only access cannot authorize the API, and the key is shown only once. Reboot and verify key persistence. Legacy public controls must remain compatible.
3. Deliberately test relay and timer writes using only low-voltage output indication. Check countdown replacement/cancellation, manual button override, saved ON/OFF restoration behavior and OTA/reboot busy rejection. Verify the button works during slow partial API requests. Do not hold GPIO2 LOW through reset.
4. Use a temporary schedule to check CRUD and collection replacement, stale/missing ETag rejection and per-day guards. Verify NTP settings/time-zone streaming and a fresh-sync wait after reboot with NTP blocked. Check expiring keys are unavailable without trusted time while a no-expiration key and admin login remain usable. Observe expiration and revocation without secret-bearing logs.
5. Test config/password/Wi-Fi writes deliberately: failed inputs retain settings, failed Wi-Fi tests retain the prior saved network, successful changes report operation status, password rotation signs out browser sessions, and hostname changes defer reboot until stable GPIO2 release. Keep physical recovery available during network changes.
6. Poll status and exercise full 32-entry schedule requests, key generation/password hashing, portal rendering and slow clients while monitoring free heap, maximum free block, fragmentation, reset reason and response latency. Confirm no watchdog resets or progressive memory loss. Run a separately authorized OTA check with output commanded OFF throughout, then verify the new boot and connectivity independently. Hardware power-loss/storage-fault and mains switching validation remain separate pending work.

API keys protect `/api/v1` only; legacy power routes intentionally remain public. All keys are full-admin. This is local HTTP, without transport encryption. Flash durability, actual radio/captive-browser behavior and mains relay operation cannot be established by the host test suite.

## v0.4.1 publication validation

The owner reports the development firmware seems to be working and requested version 0.4.1, a commit and publication of v0.4.0-delay-schedule. Version strings are now 0.4.1 / 0.4.1+migration; behavior and storage formats are unchanged. The broad working report does not independently establish mains relay operation or exhaustive scheduler/NTP/OTA edge-case validation.

All four PlatformIO environments rebuild successfully. Repeated local tests pass: 4,816 core checks, 4,967 scheduler/storage/DST checks, the production NTP adapter through host stubs, imported compile-time schedule assertions, 362 portal-handler checks, 211 transport split points, the production PBKDF2 fixture and 11 Python tests. Layout/DOUT/80 MHz checks and normal BIN/ELF private-literal audits pass. No device deployment or configuration reset was performed for publication.

| Environment | Static RAM | Linked flash | Firmware BIN | OTA staging estimate |
|---|---:|---:|---:|---:|
| mpuw1801 | 44,832 B | 458,283 B | 462,432 B | 2,682,880 B |
| mpuw1801_ota | 44,836 B | 458,287 B | 462,432 B | 2,682,880 B |
| mpuw1801_migration | 45,264 B | 459,467 B | 463,616 B | 2,678,784 B |
| mpuw1801_migration_ota | 45,268 B | 459,471 B | 463,616 B | 2,678,784 B |

The executable limit stays 1,044,464 B. Private headers/uploader settings, credential-bearing migration binaries and local test/build outputs remain excluded from Git and are not release assets. Prior detailed records below retain their original development-version measurements. Branch publication does not create a release tag or GitHub release; original release tags remain unchanged.

## v0.4.1-dev weekly schedules and NTP

Implemented on v0.4.0-delay-schedule after reviewing the related relay repository's schedule source/policy/tests and bundled zones. [SCHEDULES.md](SCHEDULES.md) records source provenance and operation. Added up to 32 weekly outlet OFF/ON cycles, 5-minute slots, 5/10/15/30/60-second delays, Sunday-first days with ALL/NONE daily semantics, overlap rejection and protected create/edit/delete routes. Scheduled cycles leave the ESP running, use the existing non-blocking countdown and persist target ON without saving the temporary OFF phase. Existing startup delay is unchanged and remains NTP-independent. Manual power commands cancel countdowns; active-countdown/OTA/reboot occurrences are consumed and skipped.

Added configurable NTP host, 1-6-hour interval (hourly default), 461 named zones/DST rules, and a protected live local clock with no-battery-backed-RTC/drift notes. Fresh from-SNTP synchronization is required on every boot; a retained timestamp does not enable schedules. After initial sync, schedules continue using the device clock during later Wi-Fi loss. Missed minutes are not replayed. Per-entry local-day high-water guards survive edits/deletions but are RAM-only and reset at reboot, so the same matching minute can execute again after reboot and fresh sync. Bundled rules are streamed from flash rather than copied wholesale into RAM. Existing credential records/flash layout are unchanged; the optional 441-byte SC01/CRC schedule file uses atomic LittleFS writes. Missing records mean zero schedules. Corruption disables scheduling; explicit protected saves may recover the record. Reset markers suppress stale schedules and commit an empty record before removal; finish Wi-Fi setup after reset before schedule edits.

Local verification passes:

- **4,816** existing core/storage/network/power checks.
- **4,967** new scheduler/storage/DST checks: all time/delay/day combinations, validation/CRC corruption, weekly matching, repeated minutes/days, editing/deletion guards, max entries, busy/active timer skips, manual cancellation, failed writes, atomic interruption points, no reset resurrection, DST repeated/skipped hours and fractional-offset zones.
- Production NTP adapter through host stubs: boot-local clock trust, non-SNTP callback rejection, configured host/TZ application, 1/6-hour interval hook and pending/synchronized clock text. No actual UDP NTP traffic is validated by these tests.
- Imported reference schedule compile-time assertions.
- **362** production portal-handler checks, including schedule authentication, CSRF, busy guards, NTP/time-zone validation, page/forms/clock notes, weekly CRUD, overlapping/disjoint times, failure retention and public power compatibility. The adapter uses simulated streaming; real browser/live TCP behavior remains pending.
- Existing **211-split** production transport regression, real PBKDF2 known-answer fixture and **11 Python tests**.
- All four firmware builds; layout/DOUT/private-literal audits and git diff --check. The final ELF contains a strong sntp_update_delay_MS_rfc_not_less_than_15000 override and a single flash-resident TIME_ZONE_DATA table. Representative scheduler/storage HTTP call-frame sizes were inspected in target disassembly; this is not an on-device stack-watermark/soak test.

| Environment | Static RAM | Linked flash | Firmware BIN | OTA staging estimate |
|---|---:|---:|---:|---:|
| mpuw1801 | 44,836 B | 458,287 B | 462,432 B | 2,682,880 B |
| mpuw1801_ota | 44,848 B | 458,291 B | 462,448 B | 2,682,880 B |
| mpuw1801_migration | 45,268 B | 459,471 B | 463,616 B | 2,678,784 B |
| mpuw1801_migration_ota | 45,280 B | 459,475 B | 463,632 B | 2,678,784 B |

The separate executable limit stays **1,044,464 B**, giving normal OTA executable headroom **582,016 B**; staging capacity is not the executable limit. All environments retain LittleFS at [0x300000,0x3FA000), DOUT and 80 MHz. Normal BIN/ELF artifacts contain none of the private local legacy/bootstrap literals. Existing configured devices use the normal firmware; no migration, format, reset or filesystem upload is required. Runtime NTP/zone data needs no extra library dependency or cloud account; a LAN NTP host is supported.

No device upload, erase, reset, private credential change, commit, push, merge or release tag was performed. Hardware validation remains pending: real NTP/UDP connectivity and retry/reconnect behavior, time-zone/DST behavior on ESP8266 libc, local-clock browser polling, streamed dropdowns/captive clients, OTA boot/reconnection, heap/fragmentation/max-block/button responsiveness and physical output timing. Use the low-voltage procedure in SCHEDULES.md; keep mains disconnected while the harness is attached. Actual mains relay operation remains unverified.

## v0.4.0-dev startup power-on delay

The owner reassigned this unreleased power-on-delay iteration from 0.3.2 to 0.4.0-dev to match the roadmap. Firmware behavior and storage formats are unchanged. All four environments were rebuilt and artifact audits repeated after the version-only update; behavioral test results below are from the unchanged implementation.

Reviewed the public relay project's current source and adapted its non-blocking startup countdown, 60-second default, 1-4294967-second range, rounded remaining time, manual cancellation and offline operation. MPUW1801 adds last-saved-command gating: initialize GPIO13 OFF on every boot and restore ON only when a valid saved user command was ON. Missing/corrupt/unmounted storage and unusable main configuration suppress automatic ON. The first upgrade from older firmware stays OFF because earlier versions did not persist state. Version strings are 0.4.0-dev / 0.4.0-dev+migration; no release tag was created.

Power state and delay use a separate atomic 13-byte PD01/CRC record without changing credential schema 1. Manual changes write before applying output; repeating saved commands avoids flash writes. No countdown/heartbeat/status flash writes are added. OTA/reboot safety OFF cancels restoration but retains the user preference. Failed persistence leaves manual control operational with `power_state_persisted: false`; future restoration may use an older successfully saved command, including an older ON after a failed OFF save. This limitation is exposed in status/serial and documented in POWER_ON_DELAY.md. Reset markers suppress stale ON and commit OFF before being removed; delay edits during reprovisioning survive. Manual ON/OFF/toggle cancels the countdown immediately. A saved delay change applies on next boot without altering an active countdown.

Protected /configure/power-delay validates session/CSRF, busy guards and whole-number bounds. The public root displays an authoritative countdown while active and the configured delay otherwise, polling existing public /status every second. New status fields are startup_delay_seconds, timer_active, timer_remaining_seconds, last_power_state, power_storage_health and power_state_persisted. Existing fields, endpoint methods and response types remain intact. The existing AP captive redirect and configuration authentication are preserved.

Local sanitized tests pass **4,816 core/storage/network/power checks**, **296 production portal-handler checks**, the **211-split transport regression** and the production PBKDF2 known-answer fixture. All **11 Python tests** pass. Added coverage exercises ON/OFF/missing/corrupt/unavailable state, immediate manual override, interrupted countdown/reboot, delay edits, no-write expiry/deduplication, failed persistence/retry, atomic replacement interruption points, reset-marker suppression (including interrupted deletion), preserved provisioning delay, both short/max delay rollover (including service after the maximum-delay expiry window), protected route validation and rendered active/inactive timer text. Browser JavaScript/live DOM behavior is not executed by the native adapter and requires device/browser validation.

All four environments compile. Layout/DOUT/80 MHz audits, normal BIN/ELF private-literal scans and git diff --check pass. LittleFS remains at flash offsets [0x300000,0x3FA000); automatic formatting remains disabled.

| Environment | Static RAM | Linked flash | Firmware BIN | OTA staging estimate |
|---|---:|---:|---:|---:|
| mpuw1801 | 41,440 B | 419,287 B | 423,440 B | 2,719,744 B |
| mpuw1801_ota | 41,444 B | 419,291 B | 423,440 B | 2,719,744 B |
| mpuw1801_migration | 41,872 B | 420,471 B | 424,624 B | 2,719,744 B |
| mpuw1801_migration_ota | 41,876 B | 420,475 B | 424,624 B | 2,719,744 B |

The separate executable image limit remains 1,044,464 B (normal headroom 621,024 B); staging capacity is not the maximum executable image size. Use the normal firmware for an existing configured device; no credential migration, reset or filesystem upload is necessary. All binaries remain ignored/private local artifacts.

No upload, flash erase, configuration reset, device credential modification, push, merge or release tag was performed. [POWER_ON_DELAY.md](POWER_ON_DELAY.md) lists the low-voltage hardware validation procedure: saved ON/OFF power cycles, initial upgrade OFF, countdown/manual overrides, offline operation, current-vs-next delay, OTA safety/reconnection, status/browser polling and authorized reset recovery. Physical GPIO/output timing, real flash durability, live heap/latency and mains relay switching remain unverified; keep mains disconnected while the harness is attached.

## v0.3.1-dev admin password rotation

User confirmed that first-use password saving works on hardware after the fragmentation fix. Added Change admin password forms to /configure, /wifi and advanced /config. POST /configure/password requires an active configuration session, session CSRF, current-password verification and a different new password with matching confirmation (8-128 printable ASCII). Login and rotation share the one-second attempt limiter. OTA, reboot and network operations block rotation. Persist a new random salt/verifier atomically before updating the active verifier or invalidating configuration/AP browser sessions. The existing file format, reset retention and Wi-Fi/OTA/recovery configuration are preserved; no reboot is queued. A missing/corrupt record cannot be overwritten through the replacement path.

Sanitized local suites pass 4,693 core/storage checks, 261 production portal-handler checks, and the transport regression covering all 211 split points. The real PBKDF2 fixture and all 11 Python tests pass. Added cases cover wrong current password, confirmation/length/control/NUL validation, unchanged password rejection, CSRF/session/busy/rate guards, failed persistence retaining the current password/session, successful rotation invalidating the old session, old-password rejection/new-password login, independent credential preservation and persisted replacement surviving reload/reset. Transport tests also cover three maximum-length percent-encoded password fields with browser headers; intake storage is 4 KiB, with existing body/header/time bounds retained.

All four build environments succeed; layout/DOUT audits and normal artifact secret scans pass. Normal serial: RAM 40,996 B, linked flash 415,299 B, BIN 419,456 B. Normal OTA: RAM 41,008 B, linked flash 415,303 B, BIN 419,456 B. Migration serial/OTA RAM: 41,440 / 41,444 B; linked flash 416,487 / 416,491 B; BIN 420,640 B. All estimated OTA staging capacities are 2,723,840 B. Static RAM increased primarily for the bounded request buffer; on-device heap and hashing latency still require verification.

No upload, reset, private credential change, push, merge or release tag was performed. After a separately authorized normal firmware update, verify that existing login works, wrong-current/mismatched-password attempts preserve it, successful change signs out other sessions, old login fails and new login works after a normal reboot. Confirm station/OTA settings and public power controls still work, and monitor heap/heartbeat/button response during password derivation. GPIO2 must remain released during reboot; mains relay validation remains pending.

## Password-save HTTP transport correction

The user reported ERR_CONNECTION_RESET during first-use password save, repeated enrollment prompts, no serial exception, and status with connected Wi-Fi and healthy LittleFS. Inspection of the installed ESP8266 core found that ClientContext::peekBytes copies only the first lwIP buffer even when available() reports the complete receive chain. The old guard required a complete POST without consuming bytes, so separately buffered headers/body never passed inspection and the socket was closed at the five-second deadline before hashing/persistence. This is a reproducible firmware transport defect; migration and filesystem recovery are unnecessary.

BoundedWiFiServer now reads fragments into its existing 2 KiB buffer. BufferedWiFiClient shares a replay cursor across framework client copies and overrides read/peek/stream-buffer APIs, exposing only validated bytes. Consumed/abandoned input is zeroed. Existing deadlines, size/header/body limits, authentication, CSRF, atomic storage, GPIO and OTA behavior remain intact. Fixed serial messages distinguish enrollment derivation/persistence stages from intake rejection; no submitted fields are logged.

The sanitized production transport test reproduces old peek behavior and exercises all 211 split points of a first-use POST, including split headers and separately queued body buffers. It also checks shared client cursors, stream consumption, zeroing, timeout, malformed and oversized requests, and isolation of later unvalidated pipelined input. Existing 4,679 core/storage and 220 portal-handler checks, the production PBKDF2 fixture, and 11 Python tests pass. All four environments compile; artifact layout/DOUT/private-literal audits pass. Normal OTA: 38,656 B static RAM, 412,967 B linked flash, 417,120 B BIN, 2,727,936 B estimated OTA staging. Normal serial uses 38,660 B RAM. Migration BINs are 418,304 B, staging 2,723,840 B; RAM is 39,088 B (serial) / 39,092 B (OTA).

No upload, erase, reset, private credential change or Git publishing was performed. Actual browser enrollment, subsequent login, persistence after reboot, public power API, captive/AP use and continued OTA connectivity require hardware verification. After an authorized normal firmware update, refresh the login form (CSRF changes at boot). Expect `[config-auth]` progress through `Authentication record saved`; then verify login survives a normal button-released reboot. If failure remains, capture the new diagnostics and compare uptime; reset_reason may describe a historical restart.

## v0.3.0 configuration authentication

First-use enrollment and later session login use fixed username admin, 8–128 character passwords, confirmation on enrollment, CSRF, a one-second attempt limit and ten-minute cookie sessions. Main power control remains public. Alternate configuration routes are gated; explicit unmounted-storage bootstrap is retained. The separate atomic /web-auth.dat record stores a random salt and PBKDF2-HMAC-SHA256 verifier, not plaintext. Missing records permit first setup; corrupt/unavailable records fail closed. Configuration resets retain this password.

All four firmware environments compile. Host suites pass 4,679 core/storage checks and 220 production portal-handler checks; all 11 Python tests pass. The real production config_auth.cpp, compiled natively against the installed BearSSL SHA256/HMAC sources, matches Python hashlib's PBKDF2-HMAC-SHA256 result for a public known-answer fixture (10,000 iterations). Added tests cover absent/valid/corrupt verifier records, no overwrite, failed persistence, reset retention, enrollment confirmation, fixed username, wrong password, first-use failure/retry and subsequent login. HTTP adapter password derivation is a test double; the native crypto fixture validates the production derivation separately.

Normal build: 38,644 B static RAM, 411,615 B linked flash, 415,760 B BIN and 2,727,936 B estimated OTA staging. All environment layout/DOUT audits and normal-artifact private literal scans pass. No device upload, configuration password setup, reset, push or existing private credential change was performed. Real browser session behavior, login latency and retention across device reboots remain pending authorized hardware checks. The HTTP interface still depends on trusted local networking; login does not add TLS.

## v0.3.0-dev initial web interface

Created feature/v0.3.0-web-interface from the user's clean main branch. Public station root now exposes a responsive toggle and Configure button. /configure supports password-free trusted-LAN/AP hostname and Wi-Fi forms with CSRF. Hostname-only updates preserve station/OTA credentials and reboot safely; changed networks open AP recovery and queue a connection test. Firmware identifies as 0.3.0-dev (migration adds +migration).

All four environments compile. Sanitized host suites pass 4,663 core/network checks and 196 production portal-handler checks; all 11 Python tests pass. Added tests exercise public root controls, configuration access without HTTP authentication, hostname validation/normalization, CSRF rejection, retained Wi-Fi/OTA credentials, guarded hostname reboot requests, and queued network replacement. Artifact layout, DOUT and private-literal audits pass. Normal static RAM is 37,740 B, linked flash 405,219 B, BIN 409,376 B, estimated OTA staging 2,736,128 B. Migration serial figures are 38,176 B RAM, 406,407 B linked flash, 410,560 B BIN, 2,732,032 B staging. The existing executable-size limit remains unchanged.

No upload, device configuration change, push, merge or tag occurred. Real browser rendering, physical button/state synchronization and hostname/network transition behavior remain pending hardware validation. Earlier entries below describe v0.2.0 builds.

## Latest update: relay-style provisioning, 2026-12-10

Compared the public relay project's current `src/main.cpp` and adapted its direct AP-only `/wifi` form, setup CSRF, 500 ms queued attempts, SDK auto-reconnect, save-after-connect and 30-second successful-connection AP grace period. The MPUW1801's owner-selected open AP/blank portal password is retained; the reference project's shared Wi-Fi password was not installed. No device upload, reset, serial access or private credential modification occurred.

Local regression suites pass: 4,663 core/storage/network checks, 171 production portal-handler checks, and 11 Python tests. New coverage includes direct cookie-free Wi-Fi setup, CSRF/interface rejection, no reboot on Wi-Fi-only save, delayed attempts, offline AP retention without repeated forced station restarts, and closure after successful connection. All four final firmware environments compile. Layout/DOUT audits and normal-artifact private literal scans pass; `git diff --check` passes.

| Environment | Static RAM | Linked flash | Firmware BIN | OTA staging estimate |
|---|---:|---:|---:|---:|
| mpuw1801 | 37,440 B | 402,515 B | 406,672 B | 2,736,128 B |
| mpuw1801_ota | 37,436 B | 402,519 B | 406,672 B | 2,736,128 B |
| mpuw1801_migration | 37,872 B | 403,699 B | 407,856 B | 2,736,128 B |
| mpuw1801_migration_ota | 37,868 B | 403,703 B | 407,856 B | 2,736,128 B |

The separate ~1 MiB executable limit is unchanged. Physical AP stability/captive-window behavior remains unverified. Test an authorized build with wrong credentials, corrected credentials, refresh/rejoin after radio channel change, persistence over cold boot, and button/power/API operation. AP closure roughly 30 seconds after success is intentional; offline/failure AP expiry is superseded by the relay-style lifecycle. See RELAY_PROVISIONING.md for current operation; older records below describe earlier builds.

Date: 2026-12-09. Branch: `feature/wifi-provisioning`. Starting HEAD and immutable `v0.1.1` commit: `104665e4c48a608e97ad2de19486c803d1c18c06`. Changes are local and uncommitted. The agent performed no device connection, upload, flash erasure, push, merge, or tag operation. The user subsequently manually serial-flashed the initial normal image and confirmed low-voltage boot; see the follow-up investigation below.

## Initial implementation local results (before bootstrap diagnostics follow-up)

All four PlatformIO environments compile successfully with Espressif8266 4.2.1, ESP8266 Arduino core 3.1.2, and Xtensa GCC 10.3.0. DOUT, 80 MHz, esp12e and the existing 4m1m linker layout remain selected. No external runtime library was added.

| Environment | Static RAM / 81,920 B | Linked flash / 1,044,464 B | Firmware BIN | Estimated OTA staging |
|---|---:|---:|---:|---:|
| `mpuw1801` | 35,772 B (43.7%) | 389,911 B (37.3%) | 394,064 B | 2,748,416 B |
| `mpuw1801_ota` | 35,772 B (43.7%) | 389,911 B (37.3%) | 394,064 B | 2,748,416 B |
| `mpuw1801_migration` | 36,056 B (44.0%) | 390,763 B (37.4%) | 394,912 B | 2,748,416 B |
| `mpuw1801_migration_ota` | 36,056 B (44.0%) | 390,763 B (37.4%) | 394,912 B | 2,748,416 B |

Static RAM is the PlatformIO `.data + .rodata + .bss` figure, not measured runtime free heap. The 2 KiB HTTP intake buffer lives in static server storage to avoid consuming half the ESP8266 stack.

Staging is calculated from filesystem offset `0x300000` minus the current BIN rounded up to a 4 KiB boundary. It is **not** permission to install a 2.7 MB application: the executable window still limits application size to approximately 1 MiB. Both images fit both constraints. BIN-based executable headroom is 650,400 B normal and 649,552 B migration. Verify the device's reported `sketch_size` and `free_sketch_space` during hardware validation; these local estimates do not establish the state of the currently installed v0.1.1 image.

`tools/audit_builds.py` confirms that normal BIN and ELF artifacts contain none of the private local legacy SSID/password/OTA-password or bootstrap recovery-key literals. It reports sizes and pass/fail only. Migration artifacts deliberately contain private material and remain under ignored `.pio/`. Private headers and uploader configuration are also ignored. No hashes of secret material are recorded here.

The WSL/g++ 13.3.0 host suite passes **4,374 behavioral checks**, including 3,000 deterministic random HTTP-input cases, with AddressSanitizer and UndefinedBehaviorSanitizer enabled. It compiles the production storage and network modules, plus portable configuration, gesture, migration, AP policy, and HTTP intake code against filesystem/radio fakes.

Covered behavior includes:

- 50 ms debounce, startup-low arming, release-only toggles, 5/15-second thresholds, long-press consumption, and millisecond rollover.
- Field bounds, embedded NUL rejection, hostname/credential policy, record round trips, every-byte corruption, truncation, unknown schema handling, and migration value preservation.
- Explicit formatting only, unchanged saves causing no writes, backup recovery, initialization interruption, save interruption, and reset-marker precedence over stale credentials throughout re-provisioning.
- One automatic AP window per outage, configured expiry, disabled automatic fallback, manual reopening, indefinite unconfigured access, connection-test failure, save failure, and radio calls advancing the clock during AP startup.
- Complete/partial HTTP requests, request/line/body limits, duplicate Content-Length, multipart/chunked input, and malformed framing.

Python uploader tests use a local transport fixture and no network. They cover private credential loading without command-line auth, firmware-only command selection, missing credentials, and malformed INI input without secret echo. The real uploader transport, browser Digest handshake, and TCP intake integration have only been compiled/inspected; device integration remains pending.

`git diff --check` passes. `v0.1.1` still references its original annotated tag object and baseline commit.

## Recommended authorized hardware validation order

All steps below are pending. Obtain explicit authorization before any upload or destructive storage initialization. Keep the harness and household AC mutually exclusive.

1. **Prepare recovery before uploading.** Follow MIGRATION.md: private v0.1.1 recovery image, installed OTA password, recorded separate recovery key, low-voltage serial recovery access. Keep GPIO2 released at boot and during the initial v0.1.1-controlled OTA restart.
2. **Observe migration boot independently.** After an authorized migration upload, confirm the version/reset reason and commanded OFF output. An uninitialized filesystem should produce the protected AP and `mount_failed`, not an automatic format. Use the explicitly approved initialization form only when its destructive effect is intended.
3. **Validate persisted migration.** After initialization, verify station IP, original hostname, original OTA authentication, filesystem health, and cold-boot persistence. Verify five-second AP entry using the recorded recovery key before installing the normal image. Stop if any check fails.
4. **Validate the normal image separately.** After a separately authorized normal-image upload, confirm a fresh `0.2.0-dev` boot, station connectivity, unchanged authentication, persistence, and runtime setup access. Transfer success alone is insufficient. Verify another cold start.
5. **Exercise physical gestures offline.** Disconnect the router, test short presses, then holds around 5 and 15 seconds. Confirm no short toggle from long holds, no reboot/reset while GPIO2 remains low, reset only on stable release, startup OFF, and retention of the recovery AP key. Reset must clear Wi-Fi and OTA configuration. Do not hold the button through a hardware power cycle.
6. **Exercise recovery policy.** Observe default 30-second fallback and ten-minute expiry while station retries/button control continue. Verify manual reopening, disabled automatic fallback, configurable timeout/lifetime, and indefinite unconfigured provisioning. Reconnect the router and observe recovery and AP closure. Check AP channel changes and browser reconnection during candidate tests.
7. **Check API and security.** Compare original endpoints' methods, JSON field types and response media types. Check authenticated start/stop/reboot and diagnostics; reject missing/incorrect Digest and CSRF. Confirm AP-only configuration is inaccessible from station clients. Verify no passwords/hashes in HTML, JSON, serial heartbeat, events or uploader logs. Test ordinary phone/browser form requests within the documented HTTP size limits and slow/partial clients without losing physical control.
8. **Rotate settings deliberately.** Test wrong Wi-Fi credentials and successful replacement. Confirm failed attempts and write failures preserve existing settings. Change hostname and OTA password, verify guarded reboot, then authenticate using the new password and target; old authentication should fail after reboot. Re-enable OTA through protected setup after a reset.
9. **Validate OTA failure and power lock.** On low-voltage hardware, verify rejected authentication, interrupted transfer recovery, commanded OFF throughout transfers and after failures, and deferred restart if the button is pressed during completion. Verify filesystem OTA rejection without configuration loss. Actual transfer processing is blocking; ordinary gestures need not run during transfer.
10. **Run a soak test.** Poll status, open/close setup sessions, cycle router availability, and monitor free heap, fragmentation, maximum free block, reconnection count and reset reason. Confirm no progressive memory loss or watchdog resets. Real flash power-loss tests require a separate deliberate destructive-test decision; simulated storage ordering is not a durability guarantee.

Actual mains relay operation remains pending and is outside the above low-voltage checks. Any later mains test requires a removed programming harness and fully reassembled enclosure.

## Remaining limitations

No hardware functionality introduced in v0.2.0 is claimed validated. Browser captive-portal behavior, live HTTP/Digest/CSRF integration, mDNS, radio recovery, OTA reboots, serial maintenance, stack/heap under load, and real LittleFS fault behavior require device work. No automatic application rollback is implemented. A corrupt/missing recovery identity on the normal image requires physical serial recovery instead of an unsecured AP. Existing power endpoints remain unauthenticated for trusted local testing. HTTP/OTA authentication and flash storage are not encrypted firmware signing or encrypted at-rest storage.

## Follow-up: normal firmware on erased filesystem storage

The user confirmed that the initial normal `0.2.0-dev` image (sketch size 394,064 bytes) boots under programmer-only power, reporting unconfigured Wi-Fi, inactive provisioning, `mount_failed`, no OTA, and stable heap readings. This confirms normal application startup only, not migration/provisioning or actual mains relay operation. The reported sketch/free-sketch-space also agrees with the original compiled layout.

Review confirmed that normal firmware was installed before recovery identity/filesystem initialization. An erased partition has no LittleFS superblock, and v0.1.x never created one. With no recovery credential, refusing an open AP is expected. The deployment steps needed to be clearer; missing serial guidance and disconnected RSSI reporting were implementation defects. No automatic-format or partition-layout defect was found. Explicit format/remount was already implemented and remains a deliberate maintenance action.

Current follow-up builds all pass:

| Environment | Static RAM | Linked flash | Firmware BIN | Estimated OTA staging |
|---|---:|---:|---:|---:|
| `mpuw1801` | 35,852 B | 392,835 B | 396,992 B | 2,748,416 B |
| `mpuw1801_ota` | 35,856 B | 392,839 B | 396,992 B | 2,748,416 B |
| `mpuw1801_migration` | 36,288 B | 394,023 B | 398,176 B | 2,744,320 B |
| `mpuw1801_migration_ota` | 36,300 B | 394,027 B | 398,176 B | 2,744,320 B |

Every ELF reports `_FS_start=0x40500000`, `_FS_end=0x405FA000`, `_FS_page=0x100`, and `_FS_block=0x2000`: flash offsets `[0x300000, 0x3FA000)`, 1,024,000 bytes. Every BIN header confirms DOUT / 4 MB. All environments inherit the same 80 MHz board setting and linker script. Normal artifacts again pass the private seed literal scan. The executable window limit is unchanged.

The host suite now passes **4,487 sanitized behavioral checks**. Added checks simulate five erased-storage boots without any format/write, explicitly initialize and remount erased storage, persist legacy settings and recovery identity, preserve existing identity/reset latches, ensure diagnostic messages omit key/password/digest fixtures, and verify disconnected RSSI serializes as `null`. The filesystem fake now models the core's default auto-format behavior, so missing the explicit `LittleFSConfig(false)` would fail the erased-storage test.

Eight Python tests pass: three private uploader tests and five serial bootstrap tests (including suppression of echoed key-bearing serial input, missing physical-window acknowledgement, malformed header privacy, refusal without the initialization flag, and refusing an insecure password prompt). No test opened COM3 or ran an upload. `tools/serial_bootstrap.py --help` was also checked without touching hardware.

New serial diagnostics store fixed messages in flash and identify the build, filesystem policy/state, missing recovery identity, protected AP availability, migration seed outcome, and explicit initialization/remount. Actual firmware initialization and migration on the plug remain unverified. Use [SERIAL_RECOVERY.md](SERIAL_RECOVERY.md) for exact PowerShell commands and separate post-boot verification at each stage.

## Follow-up: recovery-password rotation and captive browser authentication

The user reports successful physical-button configuration-mode activation and association to the protected AP using the existing password, followed by an authorization response in the captive browser. Source review identifies the old HTTP Digest challenge on `/config`: username `admin`, current recovery AP password. Unknown probes redirected to that protected route. This confirms runtime AP entry and association only; the new login/rotation firmware below has not been uploaded or hardware-tested.

Recovery passwords now accept 12–63 printable ASCII characters and recommend 16 random alphanumeric characters. The new-file generator follows that recommendation while refusing to overwrite existing files. Existing local private credentials were not modified, regenerated or displayed. No device configuration reset, serial connection, upload or password change was performed by the agent.

Browser setup now serves an AP-only HTML login page, bounded cookie sessions, session CSRF and logout, with no Digest challenge on setup/probe paths. Digest remains available for scripted management. Recovery-password changes reauthorize using the current password, validate confirmation and length, atomically replace the identity record, invalidate sessions and CSRF, and restart the WPA2 AP after the response grace period. Wi-Fi/OTA records, reset markers and commanded outlet state are preserved. See [PORTAL_AUTH.md](PORTAL_AUTH.md).

All four final builds pass:

| Environment | Static RAM | Linked flash | Firmware BIN | Estimated OTA staging |
|---|---:|---:|---:|---:|
| `mpuw1801` | 37,184 B | 399,559 B | 403,712 B | 2,740,224 B |
| `mpuw1801_ota` | 37,180 B | 399,563 B | 403,712 B | 2,740,224 B |
| `mpuw1801_migration` | 37,616 B | 400,727 B | 404,880 B | 2,740,224 B |
| `mpuw1801_migration_ota` | 37,612 B | 400,731 B | 404,880 B | 2,740,224 B |

Layout and DOUT/4 MB header audits pass unchanged. Normal BIN/ELF artifacts contain none of the private legacy/bootstrap secret literals. Application size remains constrained by the same approximately 1 MiB executable window.

The sanitized core suite passes **4,661 behavioral checks**, including password boundaries, wrong-current/confirmation failures, no-op saves, failed persistence preserving old access, interrupted identity replacement, reset retention, unchanged configuration records, and delaying the radio password change until after persistence and the notice interval. Session tests cover expiry, AP generation/interface checks, logout/clear, cookie parsing, and rate limits.

The separate host HTTP adapter compiles and executes production `src/portal.cpp` handlers. It passes **157 checks** covering probe redirects without 401, HTML login, password non-disclosure in responses, session creation, AP-only/active-window guards, missing session/CSRF rejection, rotation-field forwarding, failed/unauthorized/mismatched saves without AP restart, success notice and invalidation, logout, and preserved Digest management/power API behavior. Its HTTP, MD5 transport and persistence adapters are fakes; actual storage rotation is tested in the core suite and production framework integration is compiled separately.

All **11 Python tests** pass, including generator length/alphabet, no-overwrite/no-output behavior, serial bootstrap's new boundaries and acceptance of older longer tokens. Tests generate temporary fixture credentials only. `git diff --check` passes.

Pending authorized hardware checks: iOS/Android captive-window and full-browser form login, cookie/session transport and expiry, wrong-password and CSRF rejection, success notice followed by AP reconnect using the new password, station/OTA preservation, retention after normal reboot and configuration reset, and heap stability while serving the larger configuration page. Do not claim automatic captive-window launch across all phones or real flash power-loss durability from host simulations. Actual mains relay validation remains pending.
