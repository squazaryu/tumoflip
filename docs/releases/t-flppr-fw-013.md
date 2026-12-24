# Tumoflip Stable 013 — v1.0.13

Promotes the working Dev 012-016 line to the stable channel. Public API:
**88.26**; target: **7** (Flipper Zero F7); radio address: `0x080D7000`.

## Changes since Stable 012

- **Main Menu settings** (`#1296`): reorder and hide menu items, pin external
  `.fap` apps with cached icons, choose the external icon rendering mode, and
  reset to default. The layout is saved in `/int/.main_menu.settings`.
  - The settings list follows the local Tumoflip layout: `Apps`, `8/1`
    (Module One), internal apps, visible external apps and `Settings`;
    `Clock` and `JS Runner` stay hidden, and `Sub-GHz Remote` is shown as
    **Cockpit** and opens `apps/Module One/Diagnostics/cockpit.fap`.
  - Local menu styles remain in `.menustyles.settings`; the default menu keeps
    its fit-width labels.
- **iButton RW1990.1** (`#1314`): low-power write path for blanks that reset
  mid-write, with a worker abort callback and one-wire wait/short-write
  helpers. New symbols are private, so the public API is unchanged by this fix.
- **Filter Scout** (source-built for API 88.26):
  - **1.7**: Iron Logic TP is judged by the first `AUTH` going to **sector 14,
    3.6-4.0 ms after the SAK**; TP page shows the held `AUTH` block/timing;
  - **1.6**: Iron Logic TP detection, Gen1 covering the old Emulator probe, and
    OTP 1 measured from the RF pause on the NFC pins (no API 88.33 requirement);
  - **1.5/1.4/1.3**: MF3 filter, Test tag, Iron Logic split checks and fixes.
- **Sub-GHz**:
  - CAME TWEE rewrite (channel banks, Twin FM Add Manually, custom buttons),
    Receiver Info up/down browsing, Signal Editor/Wheel Input manual frequency
    and modulation editing;
  - Holtek HT6P20B, Nero Radio Add Manually, PPA/PPA Static protocol, PPA
    counter fix, BinRAW bounds check, KeeLoq name lifetime fix, Dickert MAHS;
  - restored configured Read frequency/modulation on returning from Receiver
    Info (core and ARF Sub-GHz Full), signal number before received time,
    `Sn/Btn` display for dynamic protocols.
- **NFC**: IronLogic MFC reader fix, power-cycle on activation failure, sector 0
  precheck, rejected-key retry fix, parser crash fixes (Opal/Myki/ITSO,
  SmartRider, NDEF SLIX), MFC emulation timing/logging/live RPC, MFC nonce
  modes and PRNG display, Emu Trace, BLE GATT client export, CL1 SAK handling,
  HALT/UL-AES/FAST_READ/field-drop fixes, and loader-close safety.
- **Core / apps / CLI**: Furi/SubGHz flash reductions (`#1294`), desktop
  level-up animations from SD, menu styles, Mouse Jiggler auto-stop timer,
  FatFs timestamp and RTC second fixes, CLI USB/whitespace fixes, LFRFID
  PyramidExt, Add Manually systems (`Pecinin`, `Rosh`, `Rossi`), and Filter
  Scout 1.7.
- **Deliberately not included**: upstream's one-page Desktop Quick Settings
  (`#1225`) replaces the Tumoflip lock menu and custom Sleep & lock / Last
  fault panel; Tumoflip keeps its existing quick settings and lock menu.
  Long-name scrolling in the default menu is not included; labels stay
  fit-width.

## Installation and compatibility

Public API is **88.26**. FAP/FAL files built for a different API may need to be
rebuilt from the matching FW Packages catalog.

1. Back up `/int` and important SD captures/settings/app data.
2. Install **Firmware → Stable → t-flppr-fw-013**, including its native
   resources.
3. Install **FW Packages → Stable010** (`fw-packages-stable-010`, manifest release
   `af6f6fd42c3910841ec6821f610c04b7cbd64ca907737957b131215cadeae63d`); it was
   published from the verified Stable013 manifest/ZIP and activated in the
   control plane on 20 December 2026 (146 files: 144 native plus the two
   preserved `utergrooll` datasets). Per-file hashes let the companion skip
   files already matching.
4. Reconnect and verify the firmware version, API `88.26`, then open Main Menu
   settings to confirm the local layout (`8/1`, `Cockpit`, no Clock/JS Runner).

No SD cleanup, factory reset, BLE re-pair or external-board flash is required;
existing user files are not deleted by the updater.

## Verification

- Stable identity validation (`v1.0.12/t-flppr-fw-012` -> `v1.0.13/t-flppr-fw-013`)
  and the release workflow build/publish path are used for this release.
- Local pre-release line passed the full host suite (**1562 tests, 0 failures,
  1 skip**), full firmware/updater/SDK/FAP builds, and
  `validate_release.py --min-c2-gap 4096`.
- Matching catalog: `fw-packages-stable-010` (GitHub release id `489940478`,
  control-plane activation commit `ba3a723ff796d36d32aed539070cec89fcb645b3`)
  validated with 352 control-plane tests; its ZIP preserves the two Stable009
  data overlays byte-for-byte.
- Hardware-dependent checks are not marked passed by CI. Manual acceptance of
  RW1990.1 blank writing, Filter Scout TP timing against an Iron Logic reader,
  RF Receive/Receiver Info preset restore, and Main Menu settings UI behaviour
  remains the responsibility of the device operator; the release workflow
  records hardware status as not run.
