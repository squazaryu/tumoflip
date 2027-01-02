# Tumoflip Stable 014 — v1.0.14

Promotes the working Dev 013-009 line to the stable channel. Public API:
**88.31**; target: **7** (Flipper Zero F7); radio address: `0x080D7000`.

## Changes since Stable 013

- **Sub-GHz**
  - Read Ignore List for arbitrary protocols, ignore guards under BinRAW, and
    memory-safe nearly-full Read/send handling (#1443, #1447, #1449, #1457);
    hold-Right delete with the Ink-style hold bar (#1461).
  - AERF/HCS362 rolling-code support, A-OK AC114/AC123 remotes (#1450),
    BinRAW out-of-bounds fix (#1456), loaded-button save/send (#1454),
    refused-send and RPC overwrite fixes (#1458, #1460), pulse comparison
    reductions (#1451), and the related Sub-GHz protocol/CLI fixes previously
    ported selectively from Unleashed 0.9.9.
- **iButton**
  - Blank-type rework: RW1990.1 mid-write reset handling, Cyfral/Metakom on
    RW057CM/C+/RW23, generic Dallas on TM01x, Dallas keys that do not answer
    Search ROM, bounded memory per key and no DS1996 freeze.
- **NFC / RFID / JS / HID / System**
  - Unleashed 0.9.9 EMV/DESFire/ISO15693/Ultralight AES fixes including
    MIFARE Ultralight AES Random ID emulation, Texkom/NDEF hardening;
  - HID Corporate 1000 48-bit RFID cards; LFRFID AVID pet tags;
    `FileInfo.mtime` and `storage stat`; JS `rtc`, `rfid`, `ibutton`, `nfc`
    modules; HID report/PTT hardening; Storage/CLI/random-name updates.
- **Desktop / apps / local Tumoflip work**
  - Three new dolphin animations (door reader, Miata gate, Zone bolt) and
    built-in TV only as a fallback when no SD animation matches (#1329, #1351).
  - Remote Analyzer external app with saving decoded keys as `.sub` files.
  - Local Tumoflip branded update progress screen (upstream #1463 branded
    Unleashed icon is intentionally not imported).
  - Public Sub-GHz API 88.31 adds
    `subghz_protocol_decoder_base_get_type()` and the optional `SubGhzGetType`
    decoder hook.
- **Deliberately not included**: the external all-the-plugins `31dec2026` app
  pack does not replace Tumoflip's custom package catalog; the remote analyzer
  app from the release is included.

## Installation and compatibility

Public API is **88.31**. FAP/FAL files built for a different API may need to be
rebuilt from the matching FW Packages catalog.

1. Back up `/int` and important SD captures/settings/app data.
2. Install **Firmware → Stable → t-flppr-fw-014**, including its native
   resources.
3. Install **FW Packages → Stable011** (`fw-packages-stable-011`) after its
   catalog activation; the matching package snapshot has 145 files.
4. Reconnect and verify the firmware version and API `88.31`.

No SD cleanup, factory reset, BLE re-pair or external-board flash is required;
existing user files are not deleted by the updater.

## Verification

- Build identity: `2a175e5734d630c769a522f21f9adaf84dd85c51` (tag `v1.0.14`, clean tree).
- Release workflow **53290574333** passed and published the six firmware assets
  (GitHub release id `507543116`).
- Public assets verified: DFU `90fea41d...`, SDK `d2300956...`, update
  `1ac66bcf...`, manifest `0e57fc4ad43144ec89d65150acd2040b3801b0511e6a15b57144ac5c5127c4f0`,
  ZIP `0e35d137eb9455441df291f750b3464485f1fd34ca229ffbb7d1b3e13128ad8d`.
- Host suite: **1567 tests OK** (1 skipped); clean validation: C2 gap 4096,
  section gap 4240, DFU gap 3931, updater 116473, API `88.31`.
- Matching catalog: **FW Packages Stable011** release id `507547805`, manifest
  release id `ab2112a1bddbd4d9dddff2146c66ca8e5e40f32f0ffe60deb2a13529e024f574`,
  control-plane activation commit `7834e4c703545cfe1ca107d2aa6bc2f969454063`;
  147 files (145 native plus two preserved dictionaries), 34 cleanup rules.
- Device installation: verified on Flipper — `t-flppr-fw-014` (`2a175e57`,
  dirty=false, API 88.31), `fw-packages-stable-011`, 147/147 MD5 OK,
  cleanup legacy 0, `loader diag code=none`, `tumocrash none`.
- Hardware-dependent checks remain the responsibility of the device operator.
  Unprotect confirmation and BLE transfer start (TumoCompanion), RW1990.1/blank
  writing, NFC card/emulation cases, hold-Right delete and Remote Analyzer save
  are not marked passed by CI.
