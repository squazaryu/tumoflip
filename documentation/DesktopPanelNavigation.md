# Panel navigation and quick diagnostics — local work, 30 November 2026

This supersedes the five-page navigation in `DesktopPanelMetrics.md`, not the
cached Power/Storage contracts described there. This is local development, not
a published firmware, successful device installation or hardware acceptance.

## Where the information lives

The main Panel carousel is now **Status → Energy → SD card → Status**:

- Status retains the existing three SD / Bluetooth-enabled / free-RAM tiles.
- Energy retains charge, signed gauge current and battery-health tiles.
- SD retains available / total capacity and state, with unknown values shown
  as `?`, not zero. Capacity labels M/G/T mean MiB/GiB/TiB.

The former Idle/sleep and Last fault main pages move to the existing quick
settings menu alongside Brightness, Volume and Vibro. Scroll down to **Sleep &
lock** or **Last fault**, press OK to open the read-only information, then Back
to return to the same selected row. The three existing controls retain their
positions, edit behavior and batched saves.

The diagnostic text is captured when opened. Sleep holds is a low-level sleep
inhibitor count, not an estimated remaining runtime or an indication of failure.
Last fault is the already-retained journal entry; `No saved record` is not proof
that no crash occurred. Opening it neither clears nor creates journal records.

All pages retain native stock fonts/icons, the reserved top status-bar area and
the enlarged cards without bottom action hints. Short Left/Right, short OK and
held shortcut assignments are unchanged. Classic mode and stock lock/PIN remain.

## Optional automatic page changes

**Settings → Desktop → Auto panels:** Off / 5s / 10s / 15s / 30s / 60s.

- Off is the default, including when the setting is absent or malformed.
- The existing 500 ms Desktop tick checks the deadline. There is no new task,
  recurring timer, synthetic key press, backlight notification or per-frame
  allocation. The existing optional 160 ms motion is reused.
- Any physical input resets the interval. After a delayed tick, at most one
  page changes: there is no catch-up burst.
- Rotation pauses while locked, behind apps/menus/fullscreen views, with the
  display off or in Classic mode. Returning starts a fresh full interval.
  The chosen Panel stays under the normal lock/PIN overlay.
- Automatic page changes do not restart the auto-lock timer or wake the display.
- Unsigned tick subtraction handles wraparound. The deadline sample and manual
  input timestamp update use the same short critical-section protection.

## Persistence and compatibility

The interval is a separate one-byte saved structure at `/int/.desktop_cycle`,
magic 0xDA/version 1. Reads verify metadata, payload size, checksum and the exact
allowed values. Saves require read-back confirmation. A failed save stays dirty
and uses the existing visible retry/close dialog.

The public DesktopSettings v21 layout, API 88.23 and existing dual-bank v2 Panel
profile are unchanged. The new Desktop Settings FAP checks a private capability
record before showing the option. Old firmware ignores the auxiliary setting;
old profiles and held shortcuts do not need a destructive migration.

Use the complete local updater with matching Desktop Settings resources, not a
bare DFU. Firmware and this FAP must both support automatic cycling for the
option to appear. No Community/FW Package app or iOS change is required by this
feature. No files, signals, cards or app paths are moved or deleted.

## Verification and physical acceptance

Runtime source: `4dc4c1c150f50a14bc2b1ae2ccff061df61430b8`, local identity
`panelnav1`, F7/API 88.23, toolchain 39 and the existing core LTO profile.

- Full host discovery: **1529 tests, OK**.
- Named extracted navigation/scene/settings functions: **237/248 regions,
  95.56%**, ASan/UBSan, 19 production functions; transport/RTOS doubles excluded.
- Four named production render functions: **100/102 regions, 98.04%**.
- **71 native frames**, all pixel-identical across the layout compaction.
- Complete firmware/updater/resources/Desktop Settings FAP build and strict
  validator pass: C1 end **0x080D5FF8**, section gap **4104 bytes**, erase-aligned
  physical reserve **4096 bytes**, updater **119461 bytes**. Vectors and ELF/DFU
  consistency pass. The 8-byte section margin is local, not a Linux/release waiver.
- 42 neutral diagnostic/help literals compacted. The pinned source proof
  `36e7f107a8` → runtime source retains all non-literal C tokens, levels, tags,
  argument expressions and printf conversions. It removes 320 decoded literal
  bytes before linker pooling; no error outcome, protection or function is removed.

Host fixtures execute production navigation, storage-setting, scene and input
functions with deterministic synthetic time/services. The native renderer uses
repository U8g2 fonts/icons and checks 71 frames, including all six intervals,
unknown/extreme values, all saved fault kinds, both motion directions and stock
lock/PIN overlays. Golden frame hashes keep tile-layout compaction pixel exact.
These checks do not measure physical boot, key timing, battery drain or SD/BLE
behavior. No device was connected or flashed by this task.

Before a separately authorized local install, retain the known-working image
and SD backup. Then check:

1. Existing Classic/Panel selection and held shortcuts survive the update.
2. Main pages wrap in both directions. Diagnostics are absent from the carousel
   and open/return correctly from quick settings without changing controls.
3. Enable a 5s interval: observe one change per interval, reset by manual input;
   verify motion both On and Off. Off stops automatic changes.
4. Lock/unlock, let the backlight switch off/on and open/close an ordinary app.
   Nothing should wake or prolong the display automatically; rotation resumes
   only after a fresh full interval when the desktop is visible/unlocked.
5. Restart normally and confirm the saved interval and profiles. Leave idle to
   check continued stability; native tests are not a substitute for this step.

Stop on a crash/reboot loop, unexpected wake, broken lock/input or failed save.
Record the visible message and stage, then roll back to the known-working image;
do not repeatedly install the same failing candidate. Publication and exact
release-identity Linux CI are separate gates, not implied by local checks.
