# Isolated Energy / SD visual review

Only autonomous UI fixtures live here. They do not import Desktop, Power,
Storage, radio/security applications, firmware manifests or hardware APIs.
The host C fixture links only 11 specified U8g2 graphics units and selected
font declarations from the existing repository. It initializes memory
canvases, not a physical display. All host compiler products are temporary.

Production drawing source, services, firmware, FW Packages, installed apps,
device data and the existing panel1130 candidate are **not changed**.
No firmware build, packaging, installation or publication is part of this task.
These corrections have not been integrated into a firmware image.

## Verification

Run only the isolated tests:

    PYTHONDONTWRITEBYTECODE=1 toolchain/current/bin/python3 -m unittest tools.tumoflip.test_panel_ui_fixtures -v

To produce comparative previews and the bounded review report:

    PYTHONDONTWRITEBYTECODE=1 toolchain/current/bin/python3 -m tools.tumoflip.review_panel_ui /path/to/owned-ui-output

The runner loads exactly that test module, never full unittest discovery or
FBT. It returns failure if tests fail, the visual template's measured line
coverage is below 80%, a corrected frame overflows, or a raster is not 1-bit.
The report distinguishes expected baseline/control violations from corrected
frames. It does not certify a firmware build or physical LCD readability.

Current review: 14 autonomous tests; 32 synthetic cases rendered before/after
(64 frames) plus two explicit translation-negative controls, 66 frames total.
Coverage: 188/200 executable Python template lines, 94%, via CPython tracing.
The host renderer runs under ASan/UBSan. This is not coverage of firmware,
services or the complete graphics/font library.

Five original English frame SHA256 goldens were checked against the earlier
native preview at runtime source d4057bc7cc. The normal/extreme valid EN
outputs remain pixel-identical. No prior preview files are needed to run tests.

## Findings and template-only changes

| Area | Baseline/control | Isolated visual proposal |
| --- | --- | --- |
| Valid EN values and layout | Fit the original three 42x34 cards | No pixel change in five pinned original frames |
| RU glyphs | Stock fonts omit Cyrillic; HaxrCorp Cyrillic also omits Yo | Existing 5x8 and 6x12 Cyrillic fonts cover the Russian alphabet including Yo in this fixture only |
| RU headline spacing | Initial 6x13 bold draft had zero clear columns between tested heading glyphs | Regular 6x12 Cyrillic has at least one clear pixel between those glyphs |
| Long headings and labels | Can overlap the counter, borders or neighbouring cards in stress inputs | Width-aware, Unicode-safe ellipsis; remove a decorative SD icon when the label needs room |
| Oversized values | Screen clipping can leave a partial number in stress inputs | Try the compact font, then display a complete question mark, never a partial measurement |
| Missing/invalid display text | An empty field can disappear | Visible question mark; composed/decomposed Unicode remains equivalent |

Normal production EN labels are already short. Long-caption/20-digit examples
are synthetic stress cases, not evidence that the current services emit those
values. The fixture accepts formatted strings only; no data-source validation
or device I/O is performed.

The abbreviated RU health label Ресурс refers to battery health. Values are
not inverted into wear percentages. Numeric values, signs, percentages and
M/G/T capacity suffixes are preserved; only captions/status words are proposed
in Russian. A complete runtime locale feature is **not** claimed.

RU fonts were selected from repository U8g2 solely for the host mockup.
Fonts/icons retain their original provenance and licensing. Adding a runtime
font/locale resource and measuring its firmware size would require a separate
authorized integration; neither happened here.

## Preview interpretation

- localization-comparison.png: original EN, literal RU with stock fonts
  (an explicit negative control, not a released RU screen), and corrected RU
  proposal for Energy and SD.
- overflow-comparison.png: synthetic long captions/values before/after and
  visible unknown vs real zero.
- report.json: all 32 cases, glyph/bounds traces, input/font provenance,
  before/after raster hashes, tests and coverage.

Frames are exact 128x64 monochrome rasters; previews use integer nearest-neighbour
scaling. The top 13 rows are reserved for the normal GUI status bar, not a newly
blank area proposed for the actual device. Borders, values, labels and counter
have separate checked pixel regions. Bottom hints/controls were not added.

Snapshot tests do not establish brightness, viewing-angle performance,
physical-device acceptance, frame timing, memory margins or runtime behavior.
