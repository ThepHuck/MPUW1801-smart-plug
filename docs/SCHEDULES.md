# Weekly outlet schedules and NTP (v0.4.1)

The schedule UI, weekday/overlap policy, countdown semantics and time-zone data are adapted from [ThepHuck/power-on-delay-smart-relay](https://github.com/ThepHuck/power-on-delay-smart-relay). The reviewed source tree was `489579d7a8d15da49803f3daaca8b0b057234aea`; its `src/schedules.cpp` blob was `9f9ed6722a9351e94c796e3f8508a977cbb40a96`. The portable schedule policy and compile-time reference tests are retained. MPUW1801 uses its own admin sessions/CSRF, LittleFS storage, GPIO13 power service, OTA locks and public API; the reference's EEPROM addresses, GPIO assignments, default passwords and API-key system are not imported.

## Configure schedules

Open **Schedules** on the public main page or **Schedules and time settings** in configuration. The page and its actions require the existing admin session; sign in through Configure first if needed. Username remains fixed as `admin`. All POST actions require session CSRF and reject changes during OTA, reboot or an active Wi-Fi configuration operation. Saved credentials are never displayed.

The first schedule form appears when the list is empty. Select an hour from 00–23, a minute in five-minute steps (00–55), and a power-on delay of 5, 10, 15, 30 or 60 seconds. Select the days, ordered Sunday through Saturday, and Save. **ALL or NONE selects every day.** Selecting only Monday means once each Monday at that local time. Use Edit/Delete for existing entries or New schedule to add another, up to 32.

The same time is permitted on disjoint weekday sets; overlapping day/time entries are rejected. Entry editing retains its execution guard for the current day, so changing an already executed entry does not cause another cycle that day. Deleting an entry shifts the surviving execution guards with their entries. Guards are RAM-only and intentionally cause no routine flash writes.

## What a scheduled action does

A due schedule commands the outlet OFF, starts its chosen countdown and commands ON when the countdown finishes. The ESP8266 itself does not reboot. A schedule can turn ON an outlet that was previously OFF, matching the reference project. Its intended final ON state is persisted through the existing power-state service; the temporary OFF phase is not saved as an OFF preference. If power is lost during the cycle, a subsequent boot uses the normal saved-ON startup delay, not the interrupted schedule's shorter delay. Failed power-state persistence retains manual/countdown operation and reports the existing persistence diagnostic/status limitation.

The public main page displays the same live countdown used for startup restoration, or the configured startup delay when no countdown is active. Per-schedule delays do not change the startup-delay preference. Manual ON/OFF/toggle or a short button press cancels any countdown and applies immediately. OTA start and application reboot force OFF and cancel timers while preserving the intended saved state. Scheduled actions due during a startup/scheduled countdown, OTA or queued reboot are skipped and consumed, not queued for later. Protected Wi-Fi edits remain available; the timer continues operating independently of network association.

## Time settings and no RTC

Set the NTP hostname or IPv4 address, a whole-number resync interval from 1–6 hours, and a named time zone, then Save. Defaults are `pool.ntp.org`, 1 hour and `Etc/UTC`. A local NTP server can provide time without Internet access. The saved-zone local clock above Save refreshes each second and includes date, time, zone and UTC offset. Time-zone changes apply when saved; simply selecting a different option does not change the displayed clock until Save succeeds. DST follows the bundled zone rule.

**The ESP8266 has no battery-backed real-time clock (RTC).** After every power loss or firmware restart, schedules remain paused until a successful NTP callback confirms a valid time. A plausible retained system timestamp alone is insufficient. Working station Wi-Fi, DNS where needed, and a reachable UDP/123 NTP server are required for synchronization. The configured interval is the successful-sync interval; initial/failure retries are managed by the core's SNTP implementation. Changing saved time settings or reconnecting station Wi-Fi restarts clock configuration without blocking the main loop.

After the first successful sync, schedules continue using the device clock if Wi-Fi/NTP later becomes unavailable. That clock can drift significantly between synchronizations; the firmware does not claim precise long-term offline scheduling. A new boot always requires a new sync. Startup restoration, physical button control and the public power API work without NTP.

Evaluation uses the saved local calendar time. It never replays elapsed minutes after an outage or forward clock/DST jump. A schedule can run if synchronization first succeeds during its matching minute; entirely missed minutes are skipped. Each entry runs at most once per matching local calendar day while the controller stays running, including during a repeated DST hour or backward NTP correction. The guard uses the highest local day seen for that entry, so a backward date/time-zone correction may skip earlier days until the date advances beyond its last execution day.

The day guard does **not** survive a controller reboot. If a reboot and fresh NTP sync occur within the same matching minute, an entry can run again. This follows the reference's RAM guard and avoids flash writes on every scheduled occurrence. Do not interpret it as an exactly-once guarantee across power failures.

## Persistence, reset and compatibility

`/schedules.dat` stores `SC01`, a 254-byte NTP host field, a 49-byte zone field, sync-hours/count bytes, 32 four-byte schedule entries, and CRC32 (441 bytes total). Encoding is explicit rather than dependent on C++ struct layout. The existing atomic temporary-write/flush/readback/rename mechanism is used. Validation rejects corrupt CRC, unsupported magic/size, unterminated host/zone fields, unknown zones, invalid times/delays/days and overlaps. Missing storage means defaults with no entries. A damaged record disables scheduling without formatting; an explicit successful protected edit can replace it with validated settings. Failed saves preserve active settings and guards.

New files are optional on upgrade. Existing Wi-Fi/hostname/OTA schema 1, `/identity.dat`, `/web-auth.dat` and `/power.dat` remain compatible. Use the normal firmware environment (`mpuw1801` or `mpuw1801_ota`); no credential migration, flash erase, configuration reset or filesystem upload is required. This firmware update installs no schedules automatically.

A physical configuration reset clears time/schedule settings while retaining existing admin/recovery-password retention. Its reset marker suppresses stale schedule files even after an interrupted deletion. Before clearing that marker during later network setup, storage commits an empty schedule record, preventing old entries from reappearing. Finish saving Wi-Fi configuration after a reset before editing time settings or schedules; protected writes fail while that reset transaction is pending. A power-on-delay preference entered during reprovisioning retains its existing behavior.

The 461 named zones and POSIX rules are bundled in flash from the reference project's `tools/zones.csv`, originally sourced from [posix_tz_db](https://github.com/nayarsystems/posix_tz_db). `tools/generate_timezones.py` regenerates `include/time_zones_data.h`. The firmware iterates the flash table and streams the dropdown in bounded chunks rather than retaining it in RAM. Time-zone legislation/rule changes require refreshing the bundled data and rebuilding; no automatic remote time-zone download occurs.

New protected routes are GET `/schedules`, POST `/schedules/time`, POST `/schedules/save`, POST `/schedules/delete` and GET `/clock` (plain-text local-clock status). Existing public endpoint methods/fields/types remain unchanged. Public `/status` adds `clock_synced`, `schedule_count`, `schedule_storage_health` and `time_zone`; no credentials or hashes are included.

## Recommended hardware checks

No device upload, reset, erase, private credential change, push, merge or release tag was performed. Host simulations test policy/storage and the production NTP adapter through stubs; they do not prove ESP8266 radio, live SNTP behavior, real flash durability, browser streaming or mains relay switching. Keep mains disconnected while the programming harness is attached.

1. After an authorized normal firmware update, verify `0.4.1`, existing Wi-Fi/admin/OTA access, public power controls, the startup delay and zero schedules on first installation.
2. Select the intended time zone (for example `America/Chicago` if appropriate), a reachable NTP host and an interval. Verify pending-sync text after reboot, successful sync diagnostics, the zone/offset, and live displayed time against a trusted clock. A wrong/unreachable NTP host after a fresh reboot must leave scheduling paused while manual controls and startup restoration work.
3. Add an entry for the next five-minute slot on the current weekday with a five-second delay. Verify commanded OFF, visible countdown, commanded ON, unchanged startup-delay preference and no ESP reboot. Test a schedule while previously OFF to confirm the documented ON result.
4. Exercise manual cancellation during the countdown and confirm no replay in that minute. Add/delete/edit entries, NONE/ALL day selection, disjoint same-time weekdays, rejected overlaps, invalid values and session/CSRF failures.
5. After a successful NTP sync, disconnect Wi-Fi and observe one due event using the device clock. Restore Wi-Fi and verify resynchronization. Reboot offline and verify schedules stay paused until a new sync.
6. Verify scheduled events are skipped during an existing startup countdown and a separately authorized OTA/reboot. Confirm output OFF throughout OTA and stable GPIO2 release before any actual controller reboot. Verify the newly booted firmware and connectivity; transfer success alone is insufficient.
7. Verify save/reload retention of time settings and entries. Reset/fault and real power-loss tests require separate authorization. Monitor heap, fragmentation, maximum free block, heartbeat and button responsiveness while streaming the time-zone list and polling the clock. DST/clock corrections are covered in host tests; controlled device clock tests still require a dedicated test NTP source and explicit device-test scope.
