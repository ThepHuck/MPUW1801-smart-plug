# Startup restoration and power-on delay (v0.4.0-dev)

The startup timer follows the [related relay project's methodology](https://github.com/ThepHuck/power-on-delay-smart-relay/blob/master/src/main.cpp): non-blocking elapsed-time checks, rounded-up remaining seconds, offline operation, manual cancellation, and a configurable 60-second default. This plug adds the owner's condition that automatic ON requires a last saved ON command. It does not import relay-board GPIOs, Wi-Fi/admin defaults, schedules, NTP or its unconditional startup timer.

## Operation

Sign in through Configure, find **Startup power-on delay**, and save a whole number from **1 to 4,294,967 seconds**. The setting persists without rebooting. An existing countdown retains its original duration; the new setting applies at the next boot. The delay begins at boot initialization, independently of Wi-Fi association or provisioning. Per-loop accumulated unsigned time differences handle `millis()` wrap, including the longest supported delay and delayed service near its expiration.

Every boot initializes GPIO13 HIGH/inactive. A validated saved ON command arms the timer; when it expires, GPIO13 is commanded LOW/ON. Saved OFF, no record, damaged/unavailable power storage or unusable main configuration leaves the output OFF. Earlier firmware did not record power state: its current state cannot be inferred during an upgrade, so the first v0.4.0-dev boot stays OFF. A subsequent explicit ON command establishes the remembered ON state. A reboot during the countdown starts the full delay again.

Existing `/on`, `/off`, `/toggle` and short button presses remain immediate manual controls and cancel any startup countdown. With the output OFF during a countdown, a short press or toggle turns it ON immediately. OFF cancels restoration and records OFF. Configuration long presses do not also toggle power. No new unauthenticated timer-start endpoint is added.

OTA start/error and application-controlled reboot force the output OFF and cancel the timer without replacing the remembered user command. The output remains OFF throughout OTA. On the next boot, saved ON may restore after the configured delay; saved OFF stays OFF. An OTA error leaves the output OFF and does not resume the canceled countdown. GPIO2 must still be stably released before application-controlled reboot. Mains relay operation remains unverified.

## Storage and failures

**v0.5.0-dev storage update:** schema-2 `/config.dat` now owns the configured startup delay alongside friendly name/hostname, making API config updates atomic. The separate `PD01` record continues to own the last saved power command; its delay is a legacy compatibility field. Reading a schema-1 configuration imports the old PD01 delay without boot-time writes. Once schema 2 is saved, that configuration's delay is authoritative even if the PD01 copy differs. Network/admin/OTA/recovery credentials remain preserved. See [upgrade/downgrade behavior](../API_GUIDE.md#upgrade-and-storage-compatibility). The schema-1 description below documents the original v0.4.x format.

`/power.dat` is a separate 13-byte record: `PD01` magic, little-endian delay seconds, a strict 0/1 last-command byte, and CRC32. It uses the existing temporary-write, flush, readback and rename path. Network/OTA configuration schema 1, `/identity.dat` and `/web-auth.dat` remain unchanged. Normal firmware updates preserve these files; neither credential migration nor formatting is needed.

Only manual power-state changes and explicit delay saves write this record. Repeating an already saved command skips the write. Countdown ticks, timer completion, diagnostics, status polling, startup and safety OFF do not write power state. Persisting each changed user command trades flash writes for retaining that command across abrupt power loss; frequent automated toggling still causes flash wear.

Manual controls continue to work if storage fails. In that case serial reports a fixed failure message and status reports `power_state_persisted: false`; the next boot may use an older successfully saved command. In particular, a failed OFF persistence could leave an older saved ON restoration preference. Verify persistence and repair storage before relying on a reboot to retain an OFF command. No automatic formatting or silent credential replacement is added. Invalid power records disable automatic ON; an explicit manual command or protected delay save can replace an invalid power record once storage is writable.

A configuration reset commands OFF, cancels restoration, removes power settings and resets the delay to 60 seconds when deletion succeeds. Its persistent reset marker suppresses saved ON even after interrupted deletion. Before a later network configuration save clears that marker, power storage is explicitly committed OFF. A new delay entered during provisioning is retained; stale ON cannot reappear after the marker is removed. Admin and recovery passwords keep their existing reset retention.

## Status and main page

Existing status fields and endpoint methods/types remain intact. New fields are:

| Field | Type | Meaning |
|---|---|---|
| `startup_delay_seconds` | integer | Delay configured for the next boot |
| `timer_active` | boolean | Startup restoration countdown is active |
| `timer_remaining_seconds` | integer | Remaining time rounded up, or 0 when inactive |
| `last_power_state` | string | Last successfully saved user command (`on`/`off`), subject to reset suppression |
| `power_storage_health` | string | `ok` or `unavailable_or_corrupt`; absent storage uses safe defaults |
| `power_state_persisted` | boolean | Whether the current remembered command has been saved; false for initial defaults or a failed state save |

The public station main page polls status once per second, displaying **Turning ON in: N seconds** during restoration and **Configured power-on delay: N seconds** otherwise. Poll failures display an unavailable/reconnecting message instead of pretending the timer is current. API and button changes update the next successful status refresh. Wi-Fi/configuration/password changes remain authenticated. AP captive landing retains its existing redirect to setup.

## Pending hardware validation

No upload, reset, flash erase, Git push, merge or release tag was performed. Compile/simulation is distinct from physical operation. Use only programmer power while the harness is attached; keep mains disconnected.

1. After an authorized normal firmware update, verify existing Wi-Fi, admin login, OTA availability and unauthenticated power controls. Confirm the current firmware version and startup OFF with no prior saved power record.
2. Save a short delay, command ON, and verify `last_power_state: on` and `power_state_persisted: true`. Power-cycle with GPIO2 released: verify output stays commanded OFF during the live countdown, then ON. Confirm the main page displays the configured delay after completion.
3. Command OFF and repeat: verify no countdown or automatic ON. Reboot during an ON restoration countdown: verify the full delay restarts.
4. During a countdown, exercise manual ON, OFF, toggle and short button release. Verify immediate override and cancellation. With Wi-Fi/router unavailable, verify countdown and button operation still work.
5. Save a different delay during an active countdown: verify its remaining duration is unchanged and the next boot uses the new value. Invalid/unauthenticated/CSRF submissions must not change it.
6. During a separately authorized OTA, verify output OFF throughout, remembered ON retained, and delayed restoration after successful new boot. Failed OTA must leave OFF. A completed transfer alone does not establish a successful boot or preserved connectivity.
7. With separately authorized reset/fault tests, verify reset cannot resurrect saved ON and delay edits during reprovisioning survive. Real power-loss durability, flash wear, heap/latency during login and browser behavior still require device testing. The host suite injects storage interruptions without touching the device.
