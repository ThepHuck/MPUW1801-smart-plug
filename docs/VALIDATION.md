# v0.2.0-dev validation record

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
