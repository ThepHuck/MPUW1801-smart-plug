# Relay-style AP and Wi-Fi provisioning (2026-12-10)

Adapted from the current [power-on-delay-smart-relay source](https://github.com/ThepHuck/power-on-delay-smart-relay/blob/master/src/main.cpp). The reference uses AP+station mode, 192.168.4.1/24, wildcard DNS, direct AP-interface access to `/wifi`, a setup CSRF token, a 500 ms queued connection delay, save-after-connect, SDK auto-reconnection, and about 30 seconds of successful-connection grace before closing the AP.

The MPUW1801 now follows that provisioning flow. Its setup SSID remains `MPUW1801-Setup-<chip-id>`. The reference's shared `RelaySetup!` Wi-Fi password is not installed: the owner's explicit open-AP and blank-portal-password choices remain in effect. Private headers, stored credentials and device configuration were not changed by this implementation.

## Use after an authorized deployment

1. Enter configuration mode with the runtime five-second button hold; release before 15 seconds.
2. Join the setup AP and open `http://192.168.4.1/wifi` (or the captive landing page). No login, cookie or password step is needed for Wi-Fi setup.
3. Enter the 2.4 GHz SSID and password. Leave the password empty only for an open station network. Select **Connect and save**.
4. Allow the configured connection timeout (30 seconds by default), then use **Refresh connection status**. If the radio changes channel during association, rejoin the setup AP and reopen the same address.
5. After success, the page shows the station IP. Join your home network and open that IP. The AP closes approximately 30 seconds after successful connection/save.

AP-only access and a setup CSRF token protect against cross-interface/cross-origin submissions. The token does not depend on cookies, so opening a captive browser or reconnecting does not lose a Wi-Fi form session. Wrong credentials and failed writes preserve old saved configuration and leave setup available for another attempt. No automatic format was added; uninitialized storage still requires explicit bootstrap initialization.

Wi-Fi-only saves no longer reboot or command the outlet OFF. Advanced changes to hostname or OTA authentication still require the existing GPIO2-release-guarded reboot. The advanced configuration link retains its blank-password session/CSRF flow; scripted management authentication is unchanged.

## Disconnect-related changes

- SDK auto-reconnect is enabled. While the setup AP is active, the main loop no longer repeatedly disconnects/restarts station Wi-Fi every timeout interval.
- The AP remains available while offline, including configured devices, and after connection/save failures. This supersedes the earlier ten-minute offline expiration. The legacy `ap_lifetime_seconds` field remains stored/reported for schema/API compatibility but no longer controls this relay-style lifecycle. Automatic fallback enable/disable and connection timeout settings remain supported.
- Responses use the framework's five-second send timeout instead of 100 ms. Request intake waits non-blockingly up to five seconds instead of 1.5 seconds, and response shutdown allows up to one second for flushing. Existing bounded request parsing remains in place.
- A short AP interruption can still occur when the shared ESP8266 radio changes station channel. AP closure after a successful connection is intentional, rather than a firmware reboot.

The changes address observed code differences; the cause of the user's physical disconnects has not been established by a radio trace or device test. Host tests exercise queued delay, persistence/failure handling, offline AP retention, successful closure, and direct cookie-free setup with CSRF. Compile/host validation does not establish physical stability on the plug. No upload, reset or device access was performed.
