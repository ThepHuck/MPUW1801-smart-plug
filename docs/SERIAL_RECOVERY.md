# Recovering a normal image on previously erased flash

The reported `firmware: 0.2.0-dev` identifies the normal image. Migration images report `0.2.0-dev+migration`. The reported 394,064-byte sketch also matches the initial normal build recorded in VALIDATION.md. The original image did not embed an environment name, so its status cannot distinguish the normal serial and normal OTA build variants. New builds report `build_environment` explicitly.

An erased partition has no LittleFS superblock. The initial full erase followed by v0.1.x (which never initialized LittleFS) explains `mount_failed`. The normal image has no compiled recovery credential, so it refuses to open an unsecured AP. It has no saved station settings to connect with and no saved OTA digest to enable updates. Repeated heartbeats cannot change those prerequisites.

This is a first-install/deployment-order issue, plus an implementation gap in bootstrap diagnostics and a disconnected-RSSI defect. It is not evidence of an incorrect partition layout, a heap failure, or an AP that should have been open without a key. Initialization/recovery was already implemented; the steps below make it explicit and avoid printing credentials. A mount failure can also mean damaged storage, so production firmware must not assume every mount failure is blank flash and format it automatically.

## Recommended path: serial migration, initialize, then normal firmware

These are commands for the owner to execute deliberately; the agent has not run an upload, opened COM3, or initialized device storage. Keep the programmer as the only power source and leave household AC disconnected. Close other serial monitors before every upload or helper invocation. Do not hold GPIO2 during reset; use the established GPIO0/programmer bootloader procedure for uploading, then return GPIO0 to normal boot and reset with the physical button released.

### 1. Set paths and compile (no device writes)

```powershell
Set-Location -LiteralPath 'C:\Users\luke\MPUW1801\vscode\MPUW1801'
$pioExe = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'
$pythonExe = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'

if (!(Test-Path -LiteralPath 'include\secrets.h')) {
    throw 'Supply the existing private legacy credential header before migration.'
}
if (!(Test-Path -LiteralPath 'include\migration_secrets.h')) {
    & $pythonExe tools/create_migration_key.py
    if ($LASTEXITCODE -ne 0) { throw 'Recovery key generation failed.' }
}
& $pioExe run -e mpuw1801_migration
if ($LASTEXITCODE -ne 0) { throw 'Migration build failed; do not upload.' }
```

Privately verify that `include/secrets.h` still has the intended existing station and OTA settings. Record the recovery key from the ignored `include/migration_secrets.h` privately. Neither file should be printed into a transcript or committed. Migration imports this local header; it does not extract credentials from the current normal firmware or from erased storage.

New recovery passwords accept 12–63 printable ASCII characters; 16 random alphanumeric characters are recommended. The generator now uses that recommendation and never replaces an existing private header. Existing longer bootstrap passwords remain usable. After storage is initialized, use the protected portal's password-change form to choose a shorter password without clearing Wi-Fi/OTA settings; see PORTAL_AUTH.md.

### 2. Explicitly upload the migration image over serial

This command writes firmware. Execute it only when choosing to authorize that operation:

```powershell
& $pioExe run -e mpuw1801_migration -t upload --upload-port COM3
```

The expected file is `.pio/build/mpuw1801_migration/firmware.bin`. Do not select the normal `.pio/build/mpuw1801/firmware.bin` for this step. A full-flash erase and filesystem-image upload are unnecessary.

After the transfer, return the programmer's GPIO0 selection to normal boot if it was held LOW, then reset normally with GPIO2 released. Observe the actual boot:

```powershell
& $pythonExe -m serial.tools.miniterm COM3 115200 --dtr 0 --rts 0
```

Expect `0.2.0-dev+migration`, `build_environment: mpuw1801_migration`, and initially `migration_state: awaiting_initialization` / `filesystem_health: mount_failed`. A protected AP should be available from the privately supplied key. Mount failure is expected until explicit initialization. Exit miniterm with Ctrl+] before the next command.

### 3. Explicitly initialize the filesystem and import legacy credentials

This sends a physical maintenance command that may format the LittleFS partition. It is separate from compiling or uploading firmware:

```powershell
& $pythonExe tools/serial_bootstrap.py --port COM3 --key-file include/migration_secrets.h --initialize
```

The helper opens serial with DTR/RTS disabled before opening the port. At its prompt, wait for successful application boot, hold the physical button for approximately five seconds, release it **before 15 seconds**, then press Enter in PowerShell. The firmware's physical maintenance window lasts ten minutes. The helper reads the key locally and sends `INITIALIZE` without putting it in shell history or displaying serial echoes. It never uploads firmware and never sends `RECOVER`.

On the migration image, successful initialization formats/remounts LittleFS, persists recovery identity, saves the legacy station credentials and existing OTA digest with hostname `mpuw1801`, and queues a release-guarded reboot. The acknowledgement is `Storage initialized; reboot pending.` Repeated initialization is refused once a mounted identity/configuration exists. Booting a migration image again must not overwrite saved settings or a reset marker.

An alternative is to join the protected migration AP, open `http://192.168.4.1/config`, authenticate as `admin` with the recovery key, and explicitly submit the initialization form with confirmation `INITIALIZE`. Use one initialization path, then verify its result.

### 4. Verify the independent reboot and station connection

```powershell
& $pythonExe -m serial.tools.miniterm COM3 115200 --dtr 0 --rts 0
```

Allow the configured connection interval, normally 30 seconds. Expect `filesystem_health: ok`, `wifi_state: connected`, an assigned station IP, hostname `mpuw1801`, and `ota_available: true`. `migration_state` becomes `existing_configuration` after reboot because the saved settings were retained; the earlier seed operation prints an explicit success message. Connected RSSI is a numeric dBm value; disconnected RSSI is JSON `null` in the updated firmware. Verify a cold start and the protected AP before proceeding. Do not treat an upload's completion message as proof of any of these checks.

If initialization is refused, do not erase or send `RECOVER` automatically. Check the physical maintenance window, port ownership, firmware build identity, and secret-free diagnostics. Existing mounted settings may already be present and protected. The helper can also run against the original installed normal image; however, normal-image initialization does not import legacy credentials (see the alternative below).

### 5. Install normal firmware only after migration checks pass

Exit the monitor first. This is another explicit firmware upload:

```powershell
& $pioExe run -e mpuw1801 -t upload --upload-port COM3
```

Return to normal boot with GPIO2 released and reopen the monitor. Expect `0.2.0-dev`, `build_environment: mpuw1801`, saved station access, retained hostname/OTA authentication, and healthy storage. Firmware-only serial upload preserves LittleFS at the verified layout. Check another cold start. Do not perform another initialization after successful migration.

## Alternative: bootstrap the currently installed normal image without a firmware upload

The same serial helper works with the currently installed firmware because the `INITIALIZE` command and acknowledgement were already implemented. It establishes the recovery key on blank storage and reboots into protected setup. Then join the AP and manually enter Wi-Fi and OTA settings. No compiled credential import occurs in the normal image.

Choose this path instead of the migration sequence if manually provisioning is desired. **Do not initialize the normal image first if the next intended step is automatic legacy seeding:** its new identity intentionally prevents a migration image from overwriting that configuration. Use the protected portal to finish manual configuration instead.

For damaged mounted identity/configuration, the separately documented `RECOVER <private-key>` serial maintenance command is an explicit destructive recovery option. A complete loss of application boot still requires an authorized serial firmware upload. These physical mechanisms avoid an unsecured AP and avoid permanent network lockout being mistaken for unrecoverable hardware.

## Layout and formatting policy

All four environments inherit `esp12e`, DOUT, 80 MHz, LittleFS, and `eagle.flash.4m1m.ld`. The artifact audit checks every ELF and the DOUT/4 MB BIN header:

- Mapped `_FS_start`: `0x40500000`; flash offset `0x300000`.
- Mapped `_FS_end`: `0x405FA000`; exclusive flash end `0x3FA000`.
- LittleFS size: `0xFA000` = 1,024,000 bytes.
- Linker page/block sizes: 256 / 8,192 bytes.

Every boot uses `LittleFSConfig(false)`. Normal and migration firmware both keep automatic formatting disabled. Only an explicitly requested initialization/recovery path calls `LittleFS.format()`. `INITIALIZE` refuses mounted existing configuration; `RECOVER` is separately destructive. On first installation the migration key in its private binary permits a protected bootstrap AP before filesystem initialization; the normal image instead needs a privately supplied key over physical serial.
