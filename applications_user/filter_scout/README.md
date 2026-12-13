# Filter Scout

Hold a Flipper Zero to an intercom reader while it emulates a key, and Filter Scout shows which
anti-clone filters the reader runs on that key - then which blank tags get past the ones it found.

Two reader families:

- **Vizit**: readers of Vizit keys (MIFARE Ultralight EV1);
- **Iron Logic**: MIFARE Classic readers.

**Scan reader** emulates a key that ships with the app. **Advanced scan** emulates a dump of your
own, and its tag type picks the family: Ultralight for Vizit, Classic for Iron Logic.

| Start | Scanning a reader |
|:---:|:---:|
| ![Start screen: Scan reader, Advanced scan and Filter guide](screenshots/start.png) | ![Scan screen: an Iron Logic reader is done, all four checks seen; Left scans again, OK opens the results](screenshots/scan.png) |
| **What it checks** | **One check in detail (OK)** |
| ![Results: Gen1 and OTP 1 seen twice, OTP 2 once, in 9 polls, 5 of them full; Left scans again, Right opens the tags](screenshots/results.png) | ![OTP 2: seen once in 9 polls, then how the reader times the card's nonce](screenshots/otp2.png) |
| **Tags that fit (Right)** | **A tag in detail (OK)** |
| ![Tags: MF-3 with a star, then MF-3.2, MF-4 and more below; the footer lists the checks EMU, Gen1, OTP1, OTP2 and an unknown command](screenshots/tags.png) | ![MF-3 (CUID): may not pass the reader's MF3 filter, which the app can't detect yet](screenshots/tag.png) |

## What it detects

### Vizit (Ultralight dumps)

| Filter | What the reader does | Fails it |
|---|---|---|
| **Gen1 backdoor** | After a `HALT` sends `40` in 7 bits, the wake-up of the Gen1 backdoor, and waits for an answer. A genuine tag never answers | UL-0116 and UL-0416, the first blanks, written through the backdoor |
| **Version check** | Asks for the tag's version (`GET_VERSION`, `60`) and compares the vendor byte of the answer with the first UID byte. Vizit keys are `34` (Micron) in both | A stock UL21, which answers `04` (NXP) |
| **OTP write test** | Writes `00 00 00 00` to page 3 (OTP) and reads it back. A real EV1 refuses the write; if the page changed, the reader writes the old value back and rejects the tag | ULtra, whose OTP page is rewritable |

### Iron Logic (Classic dumps)

The first three come right after the select, in this order, before the reader's first `AUTH`.
After any answer to the first two the reader never authenticates. OTP 2 shows at the end of the
reader's pass.

| Filter | What the reader does | Fails it |
|---|---|---|
| **Emulator** (EMU) | Sends `50` in 7 bits to the selected card: the first byte of `HALT`, cut short. A genuine card ignores a frame that short | An emulator that NAKs what it does not know, like Flipper's Classic emulation before Unleashed unlshd-096 |
| **Gen1** | Sends `40` in 7 bits, the wake-up of the Gen1 backdoor | A Gen1 magic tag like Zero (Gen1), which ACKs it |
| **OTP 1** (OTP1) | Sends `REQA` to the selected card, then one RF pause with no frame around it, then a `SELECT` with no anticollision before it. The pause puts a genuine card back to idle, so it ignores the `SELECT`. Iron Logic aims this filter at OTP (FUID) blanks, whose UID is written once | OTP (FUID) and MF-8 (CUID): they miss the pause and answer the `SELECT`, so the reader fakes its `AUTH` and never accepts them |
| **OTP 2** (OTP2) | Times the card's nonce (`nT`) after its first `AUTH`: one in the earliest slot ISO 14443-A allows (+0), or sooner, fails. The reader still reads the card, then authenticates to sector 2, writes a new value to block 8 and rejects the card. It never touches sector 2 on a card it accepts | OTP 2.0, which answers at +0. MF-3.2 (CUID static nonce) answers 6 slots later and passes |

The pause itself never reaches the emulation, it only delays the `SELECT`. The app times the
`SELECT` from the end of the Flipper's `ATQA` reply to the `REQA`: it ends 1,124 µs later with
the pause and 1,067 µs later without it, and the app counts OTP 1 from 1,096 µs. Those timings
come from one reader, which sends the `REQA` and the `SELECT` whether OTP 1 is on or not.
Without the pause they check nothing the app knows of, so the `REQA` shows under **Other
commands** as `26(7)`. Anything else right after the `REQA` leaves OTP 1 at `?` until an OTP 1
shows.

The firmware's own emulation can't answer at +0: its `nT` comes 8 slots late at best. So for
Classic dumps the app runs its own emulation (from the firmware's, GPLv3). Right after each
select it takes the reader's next frame straight off the NFC chip's pins (the chip's transparent
mode, up to 4 ms with interrupts off) and answers an `AUTH` with `nT` at +0 itself. The reader
then tells: with OTP 2 it authenticates to sector 2 once its pass ends, and the app counts OTP 2
there. OTP 2 shows `no` only after a pass in which every `AUTH` went through on the dump's keys,
each answered at +0, ended by the reader's presence checks (two selects in a row with nothing
after them). Anything less, a lost frame too, leaves it at `?`.

**Scan reader** can't settle OTP 2: Iron Logic keys are set per card, the built-in dump has none
of them, so no `AUTH` goes through. Use **Advanced scan** with your card's dump.

Anything else the reader sends the emulated tag outside the usual flow (read, password and
version for Vizit; select, `HALT` and `AUTH` for Iron Logic) is listed under **Other commands**,
which is where a filter this app does not know yet would show up. Results lists that row even at
0 (the last row, scroll down), so "nothing else" is visible rather than assumed. When it is not 0,
the Tags footer ends in `+?`: the list covers only the filters the app knows.

Vizit's Gen1 probe goes to a halted tag and Iron Logic's OTP 1 `SELECT` to an idle one. The
emulation answers neither, so only firmware that traces unanswered frames (API 88.33) shows them.
On older firmware the app still runs: those filters show `?` instead of `no`, the `26(7)` does
not show either, and the others work as before.

A filter at `?` may have run unseen, so **Tags** counts it: a blank that fails it is not listed,
and the footer, which lists the checks counted, marks it, as in `EMU+Gen1+OTP1?+OTP2?`. Iron
Logic's Gen1 goes to the selected card and shows on any firmware the app runs on.

## Which tag

The **Tags** page lists every tag that passes the filters the reader ran, the plainest first.

Vizit:

| Tag | Passes |
|---|---|
| UL21 (China) | Gen1 backdoor |
| ULtra (RU) | Gen1 backdoor and version check |
| UL-5 | all three |

None of them answers the Gen1 backdoor: each later filter was added against blanks that already
got past it.

Magic tags used to get past Iron Logic readers. Tags shows the short name; a tag's page and the
"Which tag?" page show the full one:

| Tag | Emulator | Gen1 | OTP 1 | OTP 2 | MF3 |
|---|---|---|---|---|---|
| Zero (Gen1) | passes | fails | passes | passes | ? |
| OTP (FUID) | passes | passes | fails | passes | ? |
| MF-8 (CUID) | passes | passes | fails | passes | ? |
| OTP 2.0 | passes | passes | passes | fails | ? |
| MF-3 (CUID) | passes | passes | passes | passes | ? |
| MF-3.2 (CUID static nonce) | passes | passes | passes | passes | passes |
| MF-4 | passes | passes | passes | passes | passes |
| Gen4 | passes | passes | passes | passes | passes |

Iron Logic readers also have an MF3 filter this app can't detect yet. Tags marks with `*` a tag
that may not work if the reader runs it. OK on a tag opens its page: its full name, what its `*`
means, then the filters it passes and fails. Tags lists a tag that fails a filter only when the
reader skips that filter, so its page says `Fails: OTP1 (not run here)`.

## How to use

1. Open **Filter Scout** and pick **Scan reader**, then **Vizit** or **Iron Logic**. For a key
   of your own, pick **Advanced scan** and its `.nfc` dump instead, saved with the NFC app so it
   holds the right password or keys.
2. Hold the Flipper to the reader. The chips at the bottom fill as the reader runs each filter.
3. Wait for **DONE**: the scan stops by itself once the reader is done (a second full check, the
   end of an Iron Logic reader's pass, a second rejection of the dump, or a second of quiet after
   the first), shows a check mark and
   vibrates twice. **OK** or Back stops it sooner. Back before the reader sent anything goes
   back to the menu instead of the results.
4. **OK** opens the results, then **Right** the tags that fit. OK on a result opens what this
   reader did, then the article on that filter; OK on a tag opens its page.
5. **Left**, on the scan or on the results, scans again with the same dump, counts cleared.

Some readers sleep until something new lands on them: if the scan stays on WAITING, lift the
Flipper and put it back.

The dump file is only read: the emulation works on a copy, so a reader writing to the tag never
changes it.

The **Filter guide** on the start screen has the same articles without scanning, one folder per
reader family.

## When there is no advice

"No filter found" only means "the reader has none" when the reader finished with the key. The
app counts a poll as a **full check** (Results: `Polls: N (M full)`) when:

- Vizit: the reader's password was accepted and the poll then ended: the reader sent `HALT`, or
  the tag refused a command with a NAK, which puts it to sleep for the rest of the poll (the OTP
  write test ends that way);
- Iron Logic: the reader sent its first `AUTH`, as the first three filters come before it.
  Everything after the card's nonce is encrypted: the app reads only frame lengths, to tell
  whether each `AUTH` went through on the dump's keys (OTP 2 needs a pass where all did).

Results shows `?` instead of `no` for anything not seen, and Tags shows a reason instead of a
list, when:

| Shown | Why |
|---|---|
| No reader seen | Nothing polled the Flipper |
| Dump password rejected | The reader sent a password the dump does not have, and stopped there |
| Dump fails version check | The dump answers a different version than its UID implies, so the reader stopped before its next check |
| Reader did not finish | No full check: the Flipper was taken away mid-check, or the reader never got that far |
| Missed N frames | Frames were lost while a filter was still unseen, and one of them could have been its check |

## How it works

For Ultralight dumps the emulation is the firmware's own (`nfc_listener`), unchanged; for Classic
dumps it is the app's own, on the firmware's ISO 14443-3A listener (see Iron Logic above). The
app watches the frames through the NFC trace callback and matches them against the filters'
probes. Matching happens on the app thread; the NFC thread only copies each frame (at most 12
bytes) into a fixed 128-entry queue without waiting, except right after a Classic select, when it
takes the next frame itself. Nothing is allocated per frame, so memory use stays flat however long
a reader talks, and a full queue, or a frame taken off the pins that makes no sense, counts as a
lost frame and says so instead of hiding a check. The app checks
the free heap before it starts emulating and refuses with a message rather than running out.

## Requirements

Unleashed firmware with API 88.32 or newer: the NFC trace callback the app relies on arrived
there. Vizit's Gen1 backdoor check and Iron Logic's OTP 1 need API 88.33, the first to trace
frames to a halted or idle tag.

Every such firmware has the Classic emulation fix Iron Logic readers need (Unleashed PR #1254):
before it, the emulation answered the emulator filter's `50` with a NAK, so the reader stopped
there.

## Building

```
ufbt
```

The filter rules are plain C and have host tests, run on a PC from the repository root:

```
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_rules.c scout_rules.c scout_kb.c -o test_rules
./test_rules
```

The Vizit test frames are byte-for-byte copies of Proxmark3 sniffs of a Vizit reader; the Iron
Logic ones are made up, in the order its reader (on reader firmware 7.28) sends them, with OTP
timings from a Flipper's trace.
