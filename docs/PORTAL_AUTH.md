# Portal login, captive detection and recovery password changes

## The existing installed firmware

The original v0.2.0-dev portal calls ESP8266WebServer `requestAuthentication(DIGEST_AUTH, "MPUW1801", ...)`. That produces HTTP 401 with a WWW-Authenticate Digest challenge. Expected credentials are username `admin` and the current recovery AP password. Joining WPA2 does not satisfy this second authentication step. The station Wi-Fi password and ArduinoOTA password are separate credentials.

The earlier code redirected all unknown AP GETs to `/config`, which immediately required Digest. It had no explicit captive-probe handlers. An automatically opened captive browser could therefore show an authorization message without a useful HTTP authentication prompt. This is consistent with the user's successful protected AP join followed by "Authorization Required"; no device traffic capture was performed.

For the currently installed firmware, stay joined to the protected AP and open `http://192.168.4.1/config` in a full browser, then use `admin` and the current recovery password if a browser authentication prompt appears. The new form flow below requires a separately authorized firmware deployment; no device upload was performed during this change.

## New browser authentication flow

1. An AP client visiting `/`, a common captive probe, or an unknown GET receives a 303 redirect to the fixed numeric `/login` address (or `/config` with a valid session).
2. `/login` serves an ordinary 200 HTML username/password form, without a WWW-Authenticate challenge. It requires an active protected AP and the AP interface. Noncanonical hosts redirect to `http://192.168.4.1/login`.
3. POST `/login` validates the pre-authentication CSRF token, username `admin`, and current recovery password. It never reflects submitted passwords. Invalid credentials return a form with a generic error; attempts are limited to one per second.
4. Successful login creates a random 128-bit host-only cookie with HttpOnly and SameSite=Strict attributes, plus an independent random CSRF token. The session lasts ten minutes and is bound to the current AP generation. Two browser sessions are supported.
5. AP configuration changes require that session and its CSRF token. Cookies received on the station interface or after AP closure/restart are insufficient. Logout is POST plus CSRF. A reboot or recovery password change invalidates all sessions. No browser configuration route falls back to a Digest challenge.

Existing management clients can still use Digest on `/config/start`, `/config/stop`, `/reboot`, `/config/token`, and `/diagnostics`. Digest uses `admin` and the current recovery password. Get a fresh CSRF token after a password change. The existing trusted-LAN power endpoints keep their methods and JSON behavior. Station GET `/` retains its control page; AP GET `/` is the captive landing redirect.

The login page and configuration forms are local HTTP content inside the protected WPA2 setup network. No third-party login, assets, cloud service, or external JavaScript is used. Passwords and authentication hashes are not returned through status/diagnostics or printed in logs. Keep framework HTTP debug logging disabled.

## Captive probe handling and mobile limitations

Known HTTP GET paths include `/hotspot-detect.html`, `/library/test/success.html`, `/generate_204`, `/gen_204`, `/connecttest.txt`, `/ncsi.txt`, `/redirect`, `/canonical.html`, and `/success.txt`. They redirect to the public login landing page on the AP and return 404 through the station interface. Unknown AP GETs have the same landing behavior. Probes never receive a Digest challenge or a false 204/Apple Success response suggesting Internet access. The setup AP remains local-only after login.

Android uses HTTP/HTTPS network probes and may suppress automatic login UI for partial connectivity; its newer CAPPORT flow has separate DHCP/HTTPS requirements. This firmware implements the local HTTP redirect flow, not CAPPORT, DHCP option 114 or public HTTPS. Auto-launch still needs device testing. [Android captive portal documentation](https://source.android.com/docs/core/connect/android-custom-tabs-captive-portal).

Apple presents a separate network login screen; canceling can disconnect Wi-Fi. Its “Without Internet” option, when offered, preserves network association. If the captive window cannot log in, keep the AP connection and open `http://192.168.4.1/login` in Safari or Chrome. [Apple captive Wi-Fi guidance](https://support.apple.com/en-us/102554).

## Change the recovery password

In the authenticated configuration page, use the separate **Change recovery AP password** form. It requires the current password, the new password, matching confirmation, and session CSRF. New passwords contain **12–63 printable ASCII characters**. Recommend **16 cryptographically random alphanumeric characters**. Existing longer passwords remain supported, and existing private credential files are not edited.

Only `/identity.dat` is updated, using the existing temporary-file write, flush, readback, and atomic rename. The schema/record size remain unchanged. RAM credentials change only after that write succeeds. `/config.dat`, `/config.bak`, and any reset marker are untouched; station Wi-Fi and OTA credentials are preserved. The current commanded outlet state is also preserved.

The form warns before submission that the current AP session will disconnect. After successful persistence, the response tells the user to reconnect, sessions and CSRF tokens are invalidated, and the AP restarts after roughly one second using the persisted password. No application reboot occurs. If radio startup fails, use the runtime long press to retry with the newly saved password. Wrong current credentials, bad confirmation, invalid lengths, storage failure, or a concurrent operation must not restart the AP. An unchanged password causes no write or disconnection.

Configuration reset retains the identity record and therefore the new password. The local migration seed header and OTA uploader settings remain unchanged. A retained migration image with an old embedded bootstrap key may still use that old seed only for its unmountable-filesystem recovery state; it never replaces an existing valid identity. Record the new device password privately and install normal firmware after validated migration. Older development builds enforced a 16-character minimum and cannot load a newly chosen 12–15-character identity password.

## Pending device validation

After a separately authorized deployment, verify the HTML form in iOS and Android captive windows and full browsers; login failure/retry, cookie expiry/logout, and manual numeric-address fallback; wrong-current/mismatched-password rejection; successful save followed by AP disconnection and reconnection with the new password; unchanged station/OTA access and outlet command; and retention across reboot and configuration reset. Simulated storage power-loss tests establish software ordering, not real flash durability. Actual mains relay switching remains unverified.
