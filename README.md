# MPUW1801 local smart plug firmware

Standalone ESP8266 firmware for the 100 Percent HomeLink MPUW1801. It operates without cloud services or externally hosted web assets.

`v0.1.1` at `104665e` is the immutable, hardware-tested diagnostic baseline. The current branch, `feature/wifi-provisioning`, implements **0.2.0-dev**. The user has confirmed that the initial normal image boots under programmer power on previously erased filesystem storage; provisioning/migration is not yet hardware-validated. Subsequent diagnostics/RSSI changes have local build and simulated validation only. Actual mains relay operation remains unverified.

## Hardware constraints

- GPIO2: active-low button, `INPUT_PULLUP`. It must be HIGH during reset. All gestures begin after successful boot.
- GPIO12: active-low blue status LED.
- GPIO13: active-low commanded power/red LED; HIGH before enabling its output and OFF at startup.
- GPIO4, GPIO14, GPIO15: inputs, undriven. Buzzer and current monitoring are out of scope.
- ESP-12F, 4 MB, 80 MHz, DOUT, `eagle.flash.4m1m.ld`.

Never attach household AC while the programming harness is connected. Exposed-board testing uses safe low-voltage power. Remove the harness and fully reassemble the enclosure before any separately approved mains test. See [AGENTS.md](AGENTS.md) for harness details.

## Provisioning and recovery

Current provisioning flow follows the relay project: the captive page opens **http://192.168.4.1/wifi** directly, without a login/cookie step. Enter the station SSID/password, choose Connect and save, then Refresh connection status. Wi-Fi-only saves do not reboot. Setup remains available offline/after failure and closes about 30 seconds after a successful connection. This supersedes older timeout/login descriptions below. Open setup Wi-Fi and blank portal access remain as requested. See [docs/RELAY_PROVISIONING.md](docs/RELAY_PROVISIONING.md).

Latest owner override: setup Wi-Fi and portal access require no password. At the landing page choose **Open configuration**; no username/password entry is required. AP-only active-window restrictions, browser sessions and CSRF remain enabled. Stored recovery credentials are retained for scripted management and credential rotation; older login instructions below describe the previous authentication policy.

The setup Wi-Fi AP is open (no Wi-Fi password), per the owner's explicit request. The recovery password still protects portal login and management; AP-interface restrictions and CSRF checks remain in force. Earlier references to a WPA2-protected setup AP describe the previous configuration.

The device has three independent credential settings:

| Credential | Use | Configuration reset |
|---|---|---|
| Recovery password | WPA2 setup AP; portal login and HTTP Digest management | Retained |
| Station SSID/password | Local Wi-Fi network | Cleared |
| OTA password digest | ArduinoOTA authentication | Cleared; OTA disabled |

Record the recovery password privately before deployment. There is no shared default AP password. The password policy is **12–63 printable ASCII characters**, with **16 randomly generated alphanumeric characters recommended**. Previously generated longer passwords remain valid. Normal firmware contains no compiled-in station, recovery, or OTA secrets. A new blank installation must establish its recovery identity through the explicit bootstrap procedure below.

After boot, hold the button for approximately five seconds to open `MPUW1801-Setup-<chip-id>`. Release before 15 seconds unless resetting configuration is intended. Join using the recovery password, open `http://192.168.4.1/login`, and sign in using the HTML form as `admin` with that same password. Captive DNS may open the page automatically; the numeric address remains the fallback. Login and configuration pages require the AP interface and an active provisioning window.

The browser portal uses host-only, HttpOnly, SameSite=Strict session cookies, per-session CSRF tokens and a ten-minute session lifetime. Login and password-change attempts are limited to one per second, without blocking delays. Sessions expire when the AP restarts/stops, on logout, at reboot, or after changing the recovery password. Two browser sessions are supported; a third login replaces the oldest slot. See [docs/PORTAL_AUTH.md](docs/PORTAL_AUTH.md) for captive-browser behavior and the older Digest prompt.

In **Change recovery AP password**, enter the current password, the new password, and its confirmation. The new password is atomically persisted in the existing identity record before it is applied. On success all portal sessions/CSRF tokens are invalidated and the protected AP restarts after about one second. **Your AP connection will disconnect.** Record the new password privately, reconnect using it, then sign in again. Wi-Fi/OTA credentials and commanded outlet state are preserved; no device reboot is required. A failed save leaves the old password/AP session usable. Submitting the unchanged password causes no write or disconnection. Recovery password changes survive configuration resets.

This changes the device's recovery identity and management login password only. It does not edit local private headers, `secrets.ini`, or the uploader's OTA password. The longer original bootstrap key in an existing migration header remains untouched; record the new device password privately. Mounted storage is required to rotate it.

Enter 2.4 GHz Wi-Fi credentials, a hostname, and optional OTA credentials. A blank Wi-Fi password retains the old password only when the same SSID and “Keep saved password” are selected. Select “Open network” explicitly to clear it. A blank OTA field retains the current digest; disabling OTA is a separate option. Saved passwords and digests are never populated into the page.

Saving queues a connection test after the HTTP response. Successful association and DHCP on the requested SSID are required before saving. Failed tests preserve the previous configuration and retry its network. Successful saves schedule a reboot with power commanded OFF; the new hostname and OTA password apply after that reboot. Check `/config/state`, then verify `/status` at the station IP or new `.local` name. The AP may change radio channel during station association; reconnect to it if the browser loses contact.

| Network policy | Default and bounds |
|---|---|
| Connection/retry timeout | 30 seconds; configurable 5–300 |
| Automatic fallback AP | Enabled; configurable |
| Configured-device AP lifetime | 600 seconds; configurable 60–3600 |
| Unconfigured-device AP lifetime | Indefinite, regardless of automatic fallback setting |

There is one automatic AP window per continuous outage. Expiry leaves station retries running and does not immediately reopen another automatic window. A new outage after connectivity returns permits a new window. A manually opened AP consumes the current outage's window and can always be reopened by another runtime long press or authenticated management request. Automatic AP access closes after about 30 seconds of restored station connectivity. Manual AP access remains open until expiry or an authenticated stop request. An active configuration test postpones expiry until the test ends.

## Button and LED behavior

| Gesture | Action |
|---|---|
| Debounced short press and release, under 5 seconds | Toggle commanded power once |
| Hold to 5 seconds | Enter setup without changing commanded power |
| Hold to 15 seconds, then release | Persist configuration reset, command OFF, return to provisioning |

Long presses consume the short-press action. A low button observed during application initialization is ignored until a stable release. This does not make a LOW boot-strapping pin safe at hardware reset: **never hold the button while powering on or resetting the plug**.

The blue LED is steady when connected, blinks slowly while disconnected, blinks faster during provisioning, and blinks rapidly when reset is armed. All application-controlled reboots wait for a stable GPIO2 release, including OTA completion and remote reboot. Ordinary offline operation and Wi-Fi attempts keep servicing the button. ArduinoOTA's actual transfer routine is blocking; normal button responsiveness during transfer is not guaranteed. Power stays commanded OFF during and after a transfer, including failures.

## HTTP API

The existing trusted-LAN API is preserved:

| Method | Path | Response |
|---|---|---|
| GET | `/` | HTML control page on station; login/configuration redirect on setup AP |
| GET | `/status` | JSON status |
| POST | `/on` | JSON status after ON command |
| POST | `/off` | JSON status after OFF command |
| POST | `/toggle` | JSON status after toggle |

Existing fields retain their names: `device`, `firmware`, `power`, `ip` are strings; `uptime`, `free_heap` are numbers. `rssi` is numeric dBm when the station is connected and JSON `null` when disconnected; an unavailable driver value such as 31 is not reported as signal strength. `power` remains `on` or `off`. Power commands during a pending reboot or OTA remain OFF and return the same JSON response type.

Added status fields are `hostname`, `wifi_state`, `reconnection_count`, `provisioning_state`, `filesystem_health`, `config_schema_version`, `heap_fragmentation`, `max_free_block`, `reset_reason`, `ota_available`, `ota_busy`, `reboot_pending`, `connect_timeout_seconds`, `automatic_fallback_ap`, `ap_lifetime_seconds`, `sketch_size`, and `free_sketch_space`. Reconnection count counts additional station attempts since boot, including candidate tests. Schema version reports the version this firmware supports. OTA availability indicates an initialized service on an available network interface; it does not prove an upload will succeed.

`build_environment` identifies the exact PlatformIO environment and `migration_state` identifies seed/bootstrap progress without credentials. Startup and serial maintenance messages explain mount failures, the disabled automatic-format policy, explicit initialization, and why a protected AP cannot start. Fixed diagnostic messages are stored in flash and never contain supplied keys or authentication hashes.

Scripted management routes retain HTTP Digest authentication (`admin`, current recovery password). An authenticated browser session can also authorize them while on the active AP. Browser-only configuration routes require a portal session:

| Method | Path | Purpose |
|---|---|---|
| GET | `/config/token` | Obtain the current boot's CSRF token |
| POST | `/config/start` | Open/reopen manual provisioning |
| POST | `/config/stop` | Close provisioning; refuses while unconfigured or testing |
| POST | `/reboot` | Queue reboot after stable button release |
| GET | `/diagnostics` | Status and up to 24 timestamped in-memory events |
| GET/POST | `/login` | AP-only HTML sign-in form and sign-in submission |
| POST | `/logout` | AP-only session logout, with CSRF |
| GET | `/config` | AP-only configuration form |
| POST | `/config/save` | AP-only network test and save |
| POST | `/config/recovery-password` | AP-only recovery password change; current/new/confirmation fields |
| GET | `/config/state` | AP-only progress and status |
| POST | `/storage/initialize` | AP-only explicit initialization of unmountable bootstrap storage |

Management POSTs require `X-CSRF-Token` from `/config/token`, or the form's `csrf` field, matching the session or Digest authentication used. Login POST requires the login form's pre-authentication CSRF token. Password changes additionally require `current_password`, `new_password`, and `confirm_password`. Browser configuration redirects unauthenticated GETs to `/login` and rejects unauthenticated POSTs without issuing a browser HTTP challenge. Scripted management retains 401 Digest challenges; access/CSRF failures return 403, conflicts 409, rate limiting 429, and unavailable storage 503. `/reboot` returns 202. No HTTP factory-reset route exists. `/storage/initialize` requires a portal session, `confirm=INITIALIZE`, and CSRF, and refuses mounted storage.

HTTP intake is non-blocking until a complete request is present, with a 1.5-second intake deadline, 2,048-byte request limit, 512-byte line limit, and 1,536-byte body limit. Multipart requests, chunked bodies, duplicate Content-Length, and unsupported methods are rejected by closing the connection. Responses close the connection. This API does not require multipart or HTTP filesystem uploads.

The existing power API remains unauthenticated by design. Use a trusted local network; HTTP Digest and ArduinoOTA's MD5-based authentication do not provide TLS or firmware signatures. Wi-Fi and recovery secrets must remain readable in device flash to perform their functions. Protect physical access and private artifacts. Diagnostic events never contain request contents, credentials, or hashes and are never written to flash.

## Build and local tests

The platform is pinned to Espressif8266 4.2.1 / Arduino core 3.1.2. All dependencies ship with that framework.

```powershell
pio run -e mpuw1801 -e mpuw1801_ota
pio run -e mpuw1801_migration -e mpuw1801_migration_ota
```

Migration builds require ignored `include/secrets.h` with the currently installed Wi-Fi and OTA credentials, and ignored `include/migration_secrets.h` with a separate recovery key. Use the example headers or generate the latter once:

```powershell
python tools/create_migration_key.py
```

The generator creates 16 random letters/digits, refuses to overwrite an existing key, and never prints it. Open the ignored file privately to record the password. The serial bootstrap helper also accepts 12–63 characters and recommends 16 random alphanumeric characters. No existing credential is regenerated automatically. Do not publish migration BIN, ELF, MAP, build caches, or private headers. All build outputs remain under ignored `.pio/`.

Ordinary compilation does not need `secrets.ini`. A private uploader wrapper reads its `[secrets] ota_password` only when an OTA upload is actually invoked. It calls the installed framework's transport without putting the password in command-line arguments or invoking the upstream debug option logger. Set it to the password accepted by the running firmware, not a new password awaiting reboot. Override `upload_port` when the hostname changes or when recovering through `192.168.4.1`. Do not enable framework HTTP debug logging on a configured device: it can log authentication material.

Hardware-independent tests compile the production configuration, storage, network, and intake-policy code against a fake filesystem and radio. With WSL and g++ installed:

```powershell
wsl sh tools/run_tests.sh
python -m unittest discover -s test -p 'test_*.py'
```

Tests use AddressSanitizer and UndefinedBehaviorSanitizer. They cover gesture thresholds, bounce, startup arming, rollover, configuration encoding/corruption, candidate preservation, migration latches, reset markers, interrupted writes, AP expiry, and malformed/partial HTTP input. The storage fake assumes atomic rename; actual LittleFS flash behavior still needs hardware validation.

After all environments are built, run `python tools/audit_builds.py` for RAM, image sizes, OTA staging estimates, and a scan for local private seed literals in normal BIN/ELF artifacts. The scan prints no secrets. See [docs/VALIDATION.md](docs/VALIDATION.md) for measured results and the pending hardware checklist.

## Migration and physical recovery

Read [docs/MIGRATION.md](docs/MIGRATION.md) before any deployment. It defines the two-stage migration, explicit filesystem initialization, rollback options, and normal-image serial bootstrap. Build success or an OTA uploader's success message is not evidence of a successful boot or preserved network access.

For an already serial-flashed normal image showing `mount_failed` and inactive provisioning, follow [docs/SERIAL_RECOVERY.md](docs/SERIAL_RECOVERY.md). It includes a non-echoing physical initializer, serial migration commands, and the manual normal-image bootstrap alternative.

Serial uploads, OTA uploads, flash erasure, pushes, merges, and release tags require explicit authorization. None were performed during this implementation.
