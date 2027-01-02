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

- Firmware build and validation are recorded after release publication.
- Hardware-dependent checks remain the responsibility of the device operator.
