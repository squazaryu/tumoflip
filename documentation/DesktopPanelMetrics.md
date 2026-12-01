# Desktop Energy and SD panels — local candidate, 30 November 2026

This is the historical five-page `panel1130` checkpoint. The later local
[`DesktopPanelNavigation.md`](DesktopPanelNavigation.md) supersedes its routing:
three main pages, quick-menu diagnostics and optional automatic cycling. The
metric sampling contracts below remain applicable.

Implemented on `feat/panel-energy-storage`, based on the already reviewed
Stable011/upstream branch `3702a82eae813ce027ea993293715a4d33a6eb80`.
Final runtime build: `d4057bc7cc`, local identity `panel1130`, F7/API 88.23.
This is not a GitHub release, Linux-CI result or hardware acceptance report.
No device or SD card was accessed during development.

## User-visible behavior

Select **Settings → Desktop → Desktop view → Panel** as before. The existing
Status, Idle & sleep and Last fault pages keep their positions; Energy and
SD card are appended as pages 4/5 and 5/5. Short Left/Right cycles all five
pages, short OK still opens Apps, and held shortcuts retain their separate
Panel assignments. Classic mode, the stock lock/PIN overlay and safe-boot
fallback are unchanged. No footer hints were reintroduced.

- **Energy:** charge percentage, signed battery-gauge current in mA and health
  percentage. `Chrg` indicates the service's charging state; otherwise the
  first label is `Charge`. No remaining-hours estimate is invented.
- **SD card:** available and total capacity, with `OK`, `Low`, `Off` or `?`.
  `M`, `G`, `T` denote MiB, GiB, TiB; fractional units are truncated to one
  decimal. A warning appears below 16 MiB or below the integer 5% threshold.
- Unavailable/invalid gauge data, out-of-range percentages, NaN/infinite or
  unrepresentable current and failed capacity checks show `?`, not fabricated
  zero readings. A real zero remains visible. A past mount event alone does
  not make an unverified capacity query `Ready`.

The native preview intentionally leaves the top 13 pixels to the normal GUI
status bar. Time, battery/BLE indicators and notifications are still drawn
by the system, not by this component.

## Sampling and lifecycle

No new task, timer, file walk, capture function or per-frame allocation was
added. The existing visible/lit Desktop tick is reused. Sampling pauses
behind apps, menus/fullscreen views and with the backlight off; stock lock
input protection still applies while the selected page remains visible.

Energy reads a coherent cached `PowerInfo` only on its page. Power publishes
its normal readings under a short critical section; copying them performs
no HAL I/O and sends no synchronous request from Desktop. The Power record
is opened once, lazily after it exists, avoiding a startup dependency.
Displayed changes follow the existing Power update rate, not a new sensor
polling loop.

The SD page requests capacity at most once per 15 seconds while mounted,
with a fresh request after card events. A private flag coalesces requests;
only Storage's existing idle tick executes the metadata query. A busy
Storage queue can delay the first result; the UI does not wait for it.
Mount/unmount/format attempts and status transitions invalidate the cache.
No user-file contents, names, paths, card IDs or keys are read or saved by
the sampler. It calls no file write/remove/rename/format operation.

Cached representations contain no implicit compared bytes: explicit
reserved bytes and a word-sized validity flag keep the same structure
sizes/offsets while making snapshot comparison deterministic.

## Size work and related correction

The first working UI image failed the unchanged 4096-byte physical C2 gate
by 1248 bytes. Do not install that earlier image or lower the gate.

- Outline the repeated synchronous Storage marshalling/wait path. Preserve
  arguments, full-width replies, exactly one lock lifecycle and the original
  panic on queue failure. Void replies are explicitly unused, never read.
- Share Power queue dispatch, retaining asynchronous vs acknowledged calls.
  The low-battery warning message now owns its `bool` value instead of keeping
  a pointer to a sender-local argument; a delayed consumer is tested.
- Remove the duplicate temporary Panel snapshot used for comparisons while
  still ignoring transient GUI sleep holds for redraw purposes.
- Compact 25 neutral diagnostic literals only. A pinned before/after token
  proof confirms identical levels, tags, argument expressions, printf
  conversions and other C tokens for the seven affected files. No diagnostic
  result or function was disabled. The experimental `noinline` sampler was
  measured larger and not retained.

The Power message correction is not claimed to explain or fix the owner's
historical idle OOM/005 boot failures. No rejected 005 runtime delta was used.

## Verification

- Full final host discovery: **1501 tests, OK**.
- **51 native 128×64 frames**, real repository U8g2 fonts and stock icons:
  normal/unknown/error/zero/extreme values, both directions of motion,
  Settings, stock lock and PIN hints. Rendering: 104/106 LLVM regions (98.11%)
  across the five named renderer functions.
- ASan/UBSan source/dispatcher tests: 196/201 regions (97.51%) across 26
  explicitly named production functions. Transport/HAL/RTOS doubles remain
  synthetic; this is not whole-firmware or hardware coverage.
- Normal F7 firmware, updater, resources, SDK and Desktop Settings FAP build
  with toolchain 39, `-j2 COMPACT=1 DEBUG=0` and the existing LTO profile.
- Strict updater validation passes: C1 DfuSe end **0x080D5FE0**, section gap
  **4128**, physical erase-aligned C2 reserve **4096 bytes**, updater
  **119629 bytes**, API **88.23**. Boot vectors and ELF/DFU consistency pass.
- Public DesktopSettings/profile schema, SDK exports, private Sub-GHz ABI,
  user data and app paths are unchanged. No new FAP or iOS patch was added.

The local margin above the reserve boundary is only 32 bytes. A future Dev
release must pass exact-identity Linux CI independently; this local result
does not waive it. Independent review and physical acceptance remain open.

## Reproduce locally

From the retained source checkout, using the installed toolchain:

```sh
PYTHONPATH=.:tools/tumoflip toolchain/current/bin/python3 -m unittest discover -s tools/tumoflip -p 'test_*.py'
FBT_NO_SYNC=1 FBT_TOOLCHAIN_VERSION=39 DIST_SUFFIX=panel1130 WORKFLOW_BRANCH_OR_TAG=feat-panel-energy-storage ./fbt -j2 COMPACT=1 DEBUG=0 updater_package fap_desktop_settings
toolchain/current/bin/python3 tools/tumoflip/validate_release.py --min-c2-gap 4096
toolchain/current/bin/python3 -m tools.tumoflip.measure_panel_metric_tests
```

Local evidence, previews and the sole retained test candidate are under
`/Users/tumowuh/Projects/Flipper/PANEL_ENERGY_SD.LSk2Vuzf/`.
The updater TGZ contains the normal updater and native resources. DFU is
retained separately for diagnostics/recovery, not an instruction to flash.

Before any separately authorized hardware test, establish the actually
installed image and recovery path, preserve the owner's SD data, then check
Classic/Panel, repeated lock/unlock, app return, held shortcuts, charging,
SD absent/error/full states and sustained idle. Do not rewrite published
tags, publish or flash as an automatic consequence of these local tests.
