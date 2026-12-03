# Tumoflip Stable 012 — v1.0.12

Based on working Stable011, not the rejected Dev011-005 mixed runtime.

## Changes

- The optional Panel desktop now keeps three useful pages: **Status**, **Energy**
  and **SD**. The old idle/sleep and retained-fault details move to quick settings
  alongside sound, vibration and brightness; they remain available.
- **Settings → Desktop → Panel pages** controls visibility, order and startup.
  At least one page stays visible. Optional **Time** uses the local clock/date
  and the device's existing formats; it is hidden by default. Unknown or invalid
  metrics are shown as unknown, never as a fabricated zero.
- Optional auto-switching is Off by default (5/10/15/30/60 seconds). It reuses the
  existing desktop tick, pauses behind apps, when locked or unlit, and gives
  manual navigation its own interval. Short page actions and held app shortcuts
  keep their separate meanings. Stock lock/PIN behavior is unchanged.
- TumoCompanion1.13.0 can open the existing Desktop Settings FAP as a bounded,
  session-owned editor with native previews. Layout and interval are separate
  confirmed saves. A generation conflict or uncertain result requires a fresh
  read; there is no automatic write replay or arbitrary phone-side file writer.
- Power/SD metrics use cached, page-gated reads with storage backoff. Independent
  CRC banks protect the new cosmetic preferences; existing settings, shortcuts,
  profiles, app paths and user files are not migrated or cleaned.
- Selective upstream fixes retain HID GATT service/event ownership and recognize
  existing multiprotocol Security+ receive preambles. No new transmit or attack
  workflow is introduced by these adaptations.
- Identical compressed icon data is pooled while retaining public icon objects,
  frame bytes and animation metadata. Generator dependency checks prevent stale
  incremental assets. Scoped size code generation and compact neutral diagnostic
  wording preserve functionality and the strict4096-byte physical C2 reserve.

## Installation and compatibility

Public API remains **88.23/F7**, private Sub-GHz feature ABI **1005**.

1. Back up `/int` and important SD captures/settings/app data.
2. Install **Firmware → Stable → t-flppr-fw-012**, including its native resources.
   Those resources contain the matching Desktop Settings FAP.
3. Reconnect and use **FW Packages → Stable009** after its separate publication
   and catalog activation. The full snapshot retains the inherited data overlays;
   TumoCompanion compares per-file hashes and skips files already matching.
4. For the optional phone editor, update TumoCompanion to **1.13.0 (292)** through
   the existing Feather source. Native settings do not require that phone editor.

No SD cleanup, factory reset, BLE re-pair, application relocation or external-board
flash is required. No signals/cards/app data are moved or deleted. Classic remains
available; Panel remains opt-in for a fresh installation. Existing cosmetic
preferences are retained where valid. This is not a historical005/idle-OOM fix.

## Verification and remaining acceptance

The implementation passed1548 local host tests and native128×64 renderer fixtures,
including unchanged original71 frames, extreme/unknown values and the page-position
matrix used by the phone preview. Companion passed735 unit tests and two editor UI
scenarios using a synthetic device, plus actual Live Activity render checks.

Publication requires the final Stable identity to pass full Linux host discovery,
normal/diagnostic F7 checks, CodeQL, ELF/DfuSe/updater/resource/FAP validation, the
physical4096-byte reserve and anonymous public-asset verification. Local-panelcfg1
results do not stand in for those exact-release checks.

Physical iPhone/Flipper acceptance, long-idle behavior and independent review are
separate from automated tests. Check startup, lock/PIN, sleep/wake, held shortcuts,
app return, manual/automatic page changes and retained settings on owned hardware.
Stop on a crash/reboot/incorrect lock behavior and preserve the observed message
and step. Stable011/v1.0.11 and its matching Stable008 catalog remain immutable
rollback references; preserve backups and do not mix mismatched private FALs.
