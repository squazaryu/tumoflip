# Local page layout, optional clock and phone editor — 1 December 2026

Not published, flashed or accepted on physical hardware. This supersedes only
the navigation/configuration part of `DesktopPanelNavigation.md`; all prior
metric sampling, lock/PIN and safe-boot constraints remain.

## Implemented

- Settings → Desktop → Panel pages: Off/1/2/3/4 for Status, Energy, SD card, Time;
  reorder, choose startup, prevent hiding the final page. Defaults remain the
  original three pages; Time is optional. Existing held shortcut profiles and
  public DesktopSettings v21/API88.23 are unchanged.
- Layout8bytes in a separate generation/CRC32-protected Record16, magicDB/v1,
  `/int/.desktop_pages.0` and `.1`. Strict magic/version/size/checksum/CRC/value
  checks; inactive-bank writes and confirmed readback; stale writers rejected.
  A complete write with failed readback can be adopted idempotently on retry.
  Existing private v2 profiles and the independent cycle file remain unchanged.
- Selected page survives reload if still visible; startup is used at boot or
  when the selected page is hidden. Rendering/navigation use visible positions,
  not identifier order. No new desktop task/timer or per-frame allocation.
- Time: device RTC, 12/24h with correct midnight/noon, device date order,
  bounded fixed buffers. Invalid calendar values show --:-- / ?, not zero.
  Sampling occurs on the Time page only while the existing desktop gate permits.
- 122 native frames, including40 exact position/count preview assets. Original
  71 golden frames remain pixel-identical. Unknown/extreme/calendar values,
  256-byte mutations, CRC fallback and actual setting/controller code are tested.

## Phone editor

The existing SD-resident Desktop Settings FAP hosts the editor, not a new core
writer or a new visible app. Runtime capability `p=1` indicates support. The
complete capability response is exactly160bytes, statically checked against the
single-frame FAB2 limit. Previous keys and the private SDK ABI remain unchanged.

Registered app name `Desktop`, argument `panel_remote:<8hex nonzero nonce>`.
The device shows a read-only iPhone editor popup with a physical Back exit.
FAB2 appID `desktop_panels`; commands get/layout/cycle/close, one chunk/request,
nonzero request ID, payload max32. Wrong sessions cannot save or close the app.
Writes are denied while locked and when native unsaved changes are present.

- get/close: eight hex session characters
- layout: session:generation:four page chars0..3/x:startupID
- cycle: session:expectedSeconds:newSeconds
- snapshot: schema=1;gen=...;pages=012x;start=0;cycle=0;mode=1;dirty=0

The callback owns one pending event through reply submission; commands execute
on the FAP/UI thread, never in the BT pubsub callback. Unsubscribe before freeing
the context. No reader enumerates user files, and no command accepts a path.
Read-only open/close does not save the base profile. Verified changes apply to
the desktop on Done/Back. No app is stopped automatically by the phone.

iOS uses explicit separate layout/interval Save actions, confirmed snapshots,
an automatic cosmetic preference backup and no write replay after uncertainty.
The backup is not an SD backup. Previews are generated from actual C/fonts/icons
with sample values; the system status bar is omitted. Old firmware disables this
editor without affecting the independent Live Activity fixes.

## Verification and current gate

Latest complete native discovery:1548 tests, OK. App tests/receipts are recorded
separately under `PANEL_LAYOUT_LIVE.BHhp5xsD` and the companion repository.
FAP build/SDK check passes API88.23. No radio, boot/recovery, RTOS or global
resident-library LTO profile was changed. Size-first GCC code generation is scoped
to Canvas, Elements and VariableItemList; their algorithms/API/FP semantics remain
unchanged. A trial on the Panel controller itself was larger and was removed.

The first indexed-layout image failed the mandatory4KiB reserve by1088bytes and
must not be installed. The later complete updater passes: physical reserve4096,
C1 end0x080D5FD8, section gap4136, API88.23. The source/hashes and repeat-build result
are retained in the local task receipt. The old `panelnav1` kit is untouched.

Memory work preserves functions: exact immutable encoded icon frames are pooled
by the generator. All265 public Icons and their391 ordered frames have identical
dimensions, frame count/rate and byte inputs before/after; public headers/identity
remain distinct. The generator now has explicit incremental-build dependencies.
32 approved diagnostic/help literals save378 bytes, with identical non-literal
C tokens and printf conversion sequences. Format/delete confirmations, failure
outcomes and compatibility/CRC/rollback checks are unchanged.

Exact future release-identity Linux CI, independent review, physical/long-idle and
GUI timing acceptance remain open. The local margin above the reserve is40bytes,
not a waiver for later builds. No historical005/idle-OOM fix is claimed.

## Next physical acceptance, after a valid size-gated candidate exists

Preserve the working installer/SD backup. Check unchanged Classic/Panel modes,
defaults, reorder/hide/start and one-page behavior, optional Time/locale/unknown
values, lock/PIN, short/held keys, app return, screen-off and normal restart.
Then explicitly open/close the phone editor, save each section, test conflict,
readback failure, manual Back/lock, lost connection and cosmetic draft restore.
Stop on a crash, boot loop, lock/input issue or unconfirmed result; record the
message/stage and roll back. Do not repeatedly install a failed image.
