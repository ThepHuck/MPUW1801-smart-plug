# v0.1.1 to v0.2.0 migration and recovery

This procedure is prepared for future, separately authorized hardware work. The v0.1.1 tag must remain unchanged. Do not skip post-boot checks between stages.

For a normal image already serial-flashed onto previously erased storage, use [SERIAL_RECOVERY.md](SERIAL_RECOVERY.md): it provides the exact PowerShell migration and explicit initialization commands. The normal image cannot automatically import compiled credentials and cannot create a protected AP before a recovery key is supplied.

## Before either upload

1. Keep a privately built recovery image from tag `v0.1.1` (`104665e`) with the installed Wi-Fi and OTA credentials. Build it from an isolated copy of that tag; do not reset or switch the development tree over current work. Do not publish that credential-bearing image.
2. Verify low-voltage serial recovery equipment and harness wiring from AGENTS.md. Never connect mains and the programming harness together.
3. Keep the currently installed OTA password in ignored `secrets.ini`. Keep matching legacy station/OTA settings in ignored `include/secrets.h`. The initial migration must not rotate the OTA password or rename `mpuw1801`.
4. Supply a new, private, device-specific recovery AP password in ignored `include/migration_secrets.h`. Accept 12–63 printable ASCII characters; recommend 16 random letters/digits. The local generator creates 16-character alphanumeric passwords without displaying them and refuses to overwrite an existing file. Station and OTA passwords remain independent. Record the recovery password privately before deployment.
5. Compile both migration and normal environments. Keep all migration artifacts private. Have a way to join the protected AP as well as the existing station network.
6. Keep the physical button released during each transfer and restart. The running v0.1.1 firmware still controls the first OTA restart; its behavior cannot be retroactively guarded by the new image.

## Stage 1: migration image

Only after authorization, transfer `mpuw1801_migration_ota` using the currently installed password. A successful transfer is only a transfer result. Verify the subsequent firmware version, reset reason, network interface, and commanded OFF state independently.

The migration build performs a **non-formatting** filesystem mount:

- Valid identity/configuration: use them unchanged. Never replace them with compiled credentials.
- Reset marker present: use unconfigured defaults and retained identity. Never reimport compiled credentials.
- Mounted, pristine configuration storage: initialize the identity once, then save the legacy SSID/password, hostname `mpuw1801`, and MD5 authentication digest of the existing OTA password.
- Filesystem mount failure: do not format and do not try legacy station Wi-Fi. Start the protected AP using the privately compiled recovery key. The previous OTA digest is available in RAM on that AP for recovery. This temporary AP-only state is expected on an uninitialized filesystem.
- Mounted storage with missing/damaged identity or unsupported schema: preserve the files. Do not seed over them. Follow the recovery table below.

For the AP-only first-install state, join the setup AP and visit `http://192.168.4.1/config`. Sign in as `admin` with the recovery key. Check that this really is a deliberate first installation or recovery, type `INITIALIZE`, and submit the explicit initialization form. **This formats only the configured LittleFS partition and destroys its contents. It requires separate authorization during hardware testing.** The migration image then persists identity and legacy settings and schedules a release-guarded reboot.

Updated firmware redirects browser setup to an HTML `/login` form. The older browser HTTP authentication challenge also expected `admin` and the recovery password. See PORTAL_AUTH.md. Once storage is initialized, the protected password-change form can replace the recovery password without erasing Wi-Fi or OTA settings; do not use destructive RECOVER just to change that password.

Verify after that reboot:

- `/status` reports `0.2.0-dev+migration`, hostname `mpuw1801`, station connectivity, healthy storage, and OTA availability.
- All original endpoint responses remain compatible, and startup power is commanded OFF.
- The retained old OTA password still authenticates; do not assume that mDNS discovery proves authentication. Verify this through an authorized subsequent transfer.
- A power cycle retains station configuration and the recovery key. Do not hold GPIO2 during that cycle.
- Runtime five-second provisioning works, using the recorded recovery key.

Do not advance to Stage 2 until these checks succeed.

## Stage 2: normal image

After separate authorization, upload `mpuw1801_ota` using the unchanged running OTA password. This image imports no private headers and reads all credentials from LittleFS. Firmware-only OTA leaves the filesystem partition in place; HTTP filesystem uploads are not provided, and ArduinoOTA filesystem commands are rejected before data writes.

Verify an independent post-upload boot, `0.2.0-dev`, station IP/hostname, filesystem health, button control, and protected recovery AP. Then verify a cold start. Retain the migration image privately until recovery testing is complete. Do not publish it with a release.

Only after normal-image migration is validated should hostname or OTA password rotation be tested. A portal save tests Wi-Fi and commits first; new hostname and authentication take effect after the guarded reboot. Update uploader password/target afterward. A failed test must leave old saved settings intact.

## Recovery by stage

| Failure | Recovery |
|---|---|
| Transfer to migration image fails while old firmware remains reachable | Keep the old uploader password. Inspect status and retry only with authorization; do not assume a reset or erase is needed. |
| Migration boots AP-only with `mount_failed` | Join with the compiled recovery key; explicitly initialize as above. The old OTA password can also be used on the AP IP for an authorized recovery firmware upload. |
| Power fails during identity initialization or legacy seeding | If identity was committed, it latches migration out. Join its protected AP and enter network/OTA configuration manually; old credentials are not silently reimported. If identity was not committed, explicit initialization can be retried. |
| Mounted primary record is corrupt | Valid backup is loaded and reported as `backup_recovered`. Re-save through the protected portal after investigating. No automatic repair writes occur. |
| Both configuration records are invalid/missing but identity is valid | Protected AP remains available indefinitely; enter Wi-Fi/OTA settings. No old migration credentials are imported. |
| Primary schema is newer than supported | Firmware reports `schema_unsupported` and does not silently load an older backup. Use firmware supporting that schema, or deliberately replace settings through protected setup. Files are preserved until an explicit save/recovery. |
| Normal image cannot mount storage or identity is damaged | It cannot reconstruct a protected AP key and must not open an unsecured AP. Use safe low-voltage serial access and explicit maintenance recovery below. A privately retained migration image is an alternative only with an authorized serial upload. |
| Normal firmware does not boot or has no reachable interface | Disconnect mains before opening the enclosure. Use low-voltage serial boot diagnostics and an authorized upload of the known-good private image. Never erase flash as the first troubleshooting step. |
| Reset was intentional | Rejoin with the retained recovery key; configure Wi-Fi and new OTA credentials. Old backups or the migration image must not resurrect the old settings. |

There is no dual-application automatic rollback in this release. If a newly transferred image fails before application startup, serial recovery may be required. Retain private recovery artifacts accordingly.

## Normal-image bootstrap and destructive serial recovery

A normal firmware image installed on a blank device has no key with which to secure an AP. It deliberately starts none. It still boots safely and processes runtime button actions.

With the programming harness attached **only under safe low-voltage power**, open a non-echoing serial terminal at 115200 with DTR/RTS disabled. After successful boot, hold the physical button for five seconds and release to authorize a ten-minute local maintenance window. Do not hold it during startup. Disable terminal logging and local echo before entering a key.

- `INITIALIZE <private-recovery-key>` followed by newline initializes only unmounted or pristine storage. Unmounted storage is explicitly formatted by this command. It refuses a mounted existing identity/configuration.
- `RECOVER <private-recovery-key>` followed by newline explicitly formats the LittleFS partition and establishes a new recovery identity. This is destructive, intentionally clears user settings, and can replace a lost recovery key. It requires separate authorization during hardware testing.

These commands never echo keys, reject invalid lengths, and are unavailable outside the physical maintenance window, during OTA, during a pending reboot, or during a connection test. An unconfigured normal image reboots into its protected AP. The migration image also imports legacy credentials during this explicitly requested fresh initialization; use the normal image when a clean start without import is intended.

Configuration reset by a 15-second runtime hold is different: it retains `/identity.dat`, commits `/reset.flag` before removing old records, clears user settings and OTA credentials, and returns to protected setup. New configuration removes the marker only after both configuration copies have been replaced. Formatting and raw flash erasure remove recovery identity; ordinary configuration reset does not.
