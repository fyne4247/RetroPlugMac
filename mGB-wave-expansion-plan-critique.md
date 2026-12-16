# Critique: mGB Wave-Channel Expansion Plan (“Game Boy Vocoder”)

**Subject:** HANDOFF — Tier 2: mGB Wave-Channel Expansion  
**Scope:** Architecture, correctness of citations, missing call sites, control design, wavetable synthesis, toolchain, and verification.  
**Checked against:** upstream [trash80/mGB](https://github.com/trash80/mGB) `master` (files fetched 2026-09-05). Line numbers in the HANDOFF match that tree.

**Verdict:** Strong architecture note, not an executable spec. Do not start the ROM edits until the control scheme, bank layout, and morph-click problem are locked. The 8-bit address diagnosis and index×16 approach are right. Several of the “six touch points” miss real call sites, and the talkbox feature as specified will click on every step.

**Glossary:** “Morph” in the HANDOFF is **not a new CC**. On ch 3, CC2 is already **shape offset**. Claude’s morph = the same CC2, walking a 64-vowel table instead of a 16-wave table. Ch 1/2 CC2 stays envelope mode. Wave has no envelope CC; loudness is velocity (100 / 50 / 25%).

---

## 1. What the plan gets right

The core hardware/software facts check out. This is not a hallucinated map of mGB.

| Claim | Reality |
|---|---|
| `wavData[256]` at `mGB.h:120–200`, 16×16 bytes | Exact |
| `//extern UBYTE wavData[512U];` at `mGB.h:3` | Exact |
| `asmLoadWav` 8-bit offset, `B=#0x00` at `mGBASMFunctions.s:57–60` | Exact — this **is** the 256-byte cap |
| Change detect `_wavShapeLast` vs `_wavDataOffset`, call at `mGBASMSynthFunctions.s:174–221` | Exact |
| C math `(shape<<4)+offset` at `mGBSynthCommonFunctions.c:94,97` | Exact |
| MIDI ch 3 = nibble `0x02`; CC1 `_asmWavWav$` / CC2 `_asmWavOst$` at `mGBASMMidiFunctions.s:735–810` | Exact |
| CC1 → 0–15 (`RLCA; AND #0xF0; SWAP A`); CC2 → 0–31 (`RRCA; RRCA; AND #0x1F`) | Exact |
| High nibble first; NR30 off → 16-byte copy → NR30 on → NR34 retrigger | Exact |
| Index-based `UBYTE` arg + `×16` in asm (not a 16-bit byte offset) | Right call |

Other things worth keeping:

- The vocoder caveat is honest and should stay in any user-facing copy. This is a formant wavetable, not analysis/synthesis vocoding. The Game Boy has no audio input.
- The `×16` sketch (`sla c` / `rl b` four times, then `add hl, bc`) is the right shape. Do **not** `RLCA` four times on `A` — index 16–63 overflows 8 bits (`32×16 = 512`).
- Poly CC1 (`_asmPolyWav$` at `mGBASMMidiFunctions.s:1196`) already `call`s `_asmWavWav$`, so that path comes along for free if CC1 is updated in one place.
- `mGB.c:39` `asmLoadWav(wavDataOffset)` stays a one-byte argument under the index model. No calling-convention change.
- Tracking warning is real: `mGB-master/` is git-ignored by RetroPlugMac. Work will vanish unless it is forked or dropped into a tracked `patches/` dir **before** the first successful build.
- Plugin-side “no AU rebuild” is directionally right if this fork loads a `.gb` from a path. Public RetroPlug still loads ROMs via `System:loadRom`; a rebuilt `mgb.gb` is a drop-in. (Line numbers `System.lua:71` / `SameBoyPlug.cpp:145` are fork-specific and were not re-verified here.)

**Do not switch to the 16-bit-offset alternative in §6.** The index approach is correct: it keeps stack-arg passing and `_wavShapeLast` change detection as a single-byte compare. Only the loader’s address math needs to widen.

---

## 2. Blockers — lock these before writing code

### 2.1 Retrigger clicks kill the headline feature

Every `asmLoadWav` does NR30 DAC off/on **and** sets NR34 bit 7 (trigger). That restarts oscillator phase. A 64-step CC2 sweep is 64 attacks and 64 zipper discontinuities.

The plan files this as “stretch.” For a talkbox glide it is **baseline**. Today’s 16-wave select already clicks; multiplying the bank does not create a morph.

Hardware constraints (Pan Docs / GBATEK):

- Turning the CH3 DAC off (NR30 = 0) pops.
- On DMG, Wave RAM is only writable on the sample-read cycle while CH3 is active; other writes are ignored / return `$FF`.
- Retriggering CH3 without first writing 0 then `$80` to NR30 corrupts the first four bytes of Wave RAM.
- CGB is looser. RetroPlug uses SameBoy; the emulated model (DMG vs CGB) changes what “in-place rewrite” actually does.

Minimum viable morph (still not free on DMG):

1. Mute via NR32 (`0xFF1C`) first.
2. Rewrite Wave RAM. NR30 off is required on DMG.
3. Restore NR32.
4. **Do not** write NR34 unless the note is actually starting.

Keep the current retrigger path for note-on / first load. Gate it on “channel already running.” Without this split, CC2 is a stepped wave-select with a glitch on each change — which already exists today.

### 2.2 Control scheme is still a TODO

§0 says CC1 = discrete 0–63, CC2 = continuous sweep. §2 then proposes:

```c
case 14: wavDataOffset = dataSet[14] & 0x3F;                 // ignores CC2
case 15: wavDataOffset = (dataSet[14] + dataSet[15]) & 0x3F; // relative wrap
```

Those are different instruments. Also: Logic will not re-send CC2 after a CC1 jump, so additive mode desyncs the fader from the sound.

**Lock one of these before touching asm:**

| Mode | CC1 | CC2 | Behaviour |
|---|---|---|---|
| **A. Dual absolute (recommended)** | `index = cc >> 1` | `index = cc >> 1` | Last-writer wins. Either fader walks the whole bank. Simple. Matches “both / configurable” without relative-offset bugs. |
| **B. Base + offset** | jump to vowel N | `index = (N + step) & 63` | Talkbox around a selected vowel. Then **both** C cases must use `(base + off) & 0x3F`, *or* CC1 explicitly zeros the offset. Document the Logic “fader vs sounding index” gotcha. |

Do not ship (A) in the prose and (B) in the C.

MIDI and C **must** compute the same byte. Today they already disagree (C treats offset as 0–F, MIDI as 0–31 — the latent bug the HANDOFF names). Do not preserve that. Every store to `wavDataOffset` must `& 0x3F`. If you add then store without the mask, index `63+63 = 126` → `126×16 = 2016`, past the 1024-byte table.

#### CC1 scaling note

The proposed `RRCA; AND #0x3F` **does** map MIDI 0–127 → 0–63 for 7-bit values (`bit7` is always 0, so rotate+mask ≡ `srl a`). Prefer the instruction you actually mean:

```asm
srl a           ; 0–127 → 0–63
and #0x3F       ; defensive
```

Do not “verify bit direction on hardware” as if it were uncertain. Compute it: CC 0 → slot 0, CC 127 → slot 63. Hardware is only needed to confirm the *handler* ran, not the bit math.

Poly mode (`_asmPolyWav$`) calls `_asmWavWav$` — one edit covers ch 3 and ch 5.

### 2.2.1 CC2 is not envelope — and that matters for EWI / breath

Claude does **not** list CC2 as envelope. The HANDOFF assigns it on **wave / MIDI ch 3 only**:

> CC1 on ch 3 (existing “shape select”) → discrete vowel jump  
> CC2 on ch 3 (existing “offset”) → continuous morph sweep (talkbox glide)

That is a reuse of mGB’s *current* wave mapping, not a new CC and not the pulse/noise envelope control.

Actual mGB MIDI map (README + `_asmEventMidiCC*`):

| Channel | CC1 | **CC2** | Notes |
|---|---|---|---|
| Ch 1 PU1 | pulse width | **envelope mode** (16 steps) | GM “breath” lands on envelope *type*, not amplitude |
| Ch 2 PU2 | pulse width | **envelope mode** (16 steps) | same |
| **Ch 3 WAV** | shape select (0–15) | **shape offset (0–31)** | **no envelope CC exists** |
| Ch 4 NOI | — | **envelope mode** (16 steps) | |
| Ch 5 POLY | “see cc1” (fires PU1+PU2+WAV CC1) | envelope on pulses only (`_asmPolyEnv$` → PU1/PU2, **not WAV**) | |

GM / EWI-USB default: **CC2 = Breath Controller**. On an EWI, that is the literal breath stream.

Two separate facts the HANDOFF never joins:

1. **On the vocoder channel (ch 3), CC2 is already wavetable position, not envelope.** Breath on ch 3 today already sweeps shape offset. Claude is widening that existing control (0–31 offset → 0–63 morph), not stealing envelope from the wave channel. Wave CH3 has no hardware ADSR; NR32 is 100 / 50 / 25 / 0% and is set from **velocity**, not CC2.
2. **On PU1 / PU2 / NOI, CC2 really is envelope mode.** If the EWI is on ch 1 or the user thinks “CC2 = envelope everywhere,” the plan reads as a hijack. It isn’t, but only because wave never had an envelope CC.

Implications for EWI-USB as the vocoder controller:

- Default breath → CC2 → ch 3 **already** morphs the wave, and under this plan would become the talkbox sweep. That can be the right musical mapping (breath = vowel) *or* a fight with the player’s muscle memory (breath = dynamics).
- Breath dynamics on wave have to live somewhere else: **velocity** (NR32’s 3 crude levels), a free CC, aftertouch, or a remap in the EWI editor.
- WAV CC11 (`0x0B`) is **vibrato depth**, CC12 (`0x0C`) is vibrato rate. **CC11 Expression is not free.** Unused candidates on ch 3: CC16, CC20, CC21, CC22… If breath must stay dynamics, put the vowel sweep on CC1 only, or on an unused CC, and either leave CC2 as today’s offset or map CC2 → NR32-style volume (a new feature, not in the HANDOFF).
- Envelope *mode* on PU1/PU2 (16 discrete NR12 values) is a poor match for continuous breath anyway. EWI players who want amplitude on pulses usually want CC2/CC11 → volume, which mGB also does not do — velocity does.

**Suggested lock (EWI):** say explicitly whether ch 3 CC2 is:

| Option | Breath (CC2) on ch 3 does | Morph lives on | Dynamics on wave |
|---|---|---|---|
| **H1 — HANDOFF as written** | vowel morph | CC2 (and CC1 snap) | velocity only (3 levels) |
| **H2 — keep breath = dynamics** | leave CC2 as offset *or* promote it to volume | CC1 only, or CC11 | CC2 or CC11 → NR32 |
| **H3 — EWI default is the feature** | talkbox (keep H1) | CC2 | remap EWI breath-to-velocity; CC2 still morphs |

H1 is defensible *because it is what ch 3 already does*. It still needs to be written down as an EWI decision, not discovered on the first wind-controller session.

Do **not** put morph on PU1/PU2 CC2. That *would* steal envelope mode.

### 2.3 Bank layout fights itself

“Keep ~6 classics so nothing is lost” vs “ordered `ah → eh → ee → oh → oo → ah` so CC2 is a vocal glide.”

Current 16 waves:

- 0–7 classic (triangle / rounded / half-triangle / saw / impulse / pulse widths)
- 8–15 the documented **noise shapes** (changelog 1.3.0: “Added 8 noise shapes to the Wav synth”)

Six classics drops pulses **and** all eight noise waves. Putting leftovers at the front means a CC2 morph walks triangle → saw → vowels and breaks the vocal illusion.

**Lock one:**

1. **Vocal instrument.** 64 morph frames, slot 0 = start of `ah`. Classics are gone, or reachable only via a hidden PC/CC.
2. **Superset (recommended if “nothing is lost” is a hard requirement).** Slots 0–15 = original table untouched. Slots 16–63 = vowel morph. CC2 wraps **inside 16–63**, not 0–63.
3. **Two pages.** One CC selects bank (classic vs vowels); CC2 walks the page.

64 is a lot of near-duplicates if you also keep 16 classics. 16 originals + 48 morph frames is enough. The HANDOFF’s “nail wrap-within-group vs whole-64” is the actual product decision — it cannot be left to the implementer mid-patch.

---

## 3. Missing touch points (not in “the six”)

The on-device UI still exists even if Logic is the target. MIDI can write values the LCD and d-pad do not understand.

### 3.1 `tableData` maxes — `mGB.h:545–579`

Format is `{x_tile, y_tile, max}`. Used by `setDataValue()` in `mGBUserFunctions.c:31` as the clamp.

| Index | Meaning | Current max | Effect |
|---|---|---|---|
| 14 | WAV shape | **16** (0–15) | MIDI can write 0–63; first d-pad Up snaps back to 15 |
| 15 | WAV offset | **32** (0–31) | Same class of bug if CC2 becomes 0–63 |

If MIDI-only is an explicit product choice, still bump these so a live tweak on the Game Boy does not destroy the MIDI state.

### 3.2 Shape display — `mGBDisplayFunctions.c:54–63`

Case 14 is **not** hex. It is a special glyph table:

- values 0–7 → tiles `39+v` (classic waveform icons)
- values 8–15 → tile 48 (`N`?) plus `v-7` (the noise shapes)

Value 63 draws garbage tiles. Offset (case 15) is already 2-digit hex (`v >> 4`, `v & 0x0F`) and can show `00–3F` without a tileset change.

**Suggested change:** make case 14 the same 2-digit hex as case 15 (and pitch-bend range). Help strings still say “Shape 0–F” / “Offset 0–F” (`mGB.h:507–508` comments plus help maps) and should be updated to 0–63.

### 3.3 Preset SRAM — no format change, but semantics change

`saveDataSet` / `loadDataSet` store `dataSet[13..19]` as bytes. `dataSet[14]` as 0–63 still fits. Old presets with shape 0–15 still hit the first 16 slots **if and only if** slots 0–15 remain the original waves. That is another vote for layout (2) above.

`checkMemory()` seeds SRAM from current `dataSet` defaults when `saveData[512] != 0xF7`. No migration needed if the default shape stays `0x00`.

### 3.4 Files the six-point list omitted

Add these to the change set:

| File | Why |
|---|---|
| `mGB.h` `tableData[14]/[15]` | Max clamp |
| `mGB.h` `dataSet[]` comments | “0–F” is now wrong |
| `mGBDisplayFunctions.c` case 14 | Glyph table vs 0–63 |
| `mGBUserFunctions.c` | Uses `tableData[][2]`; no extra logic if maxes change |
| `mGBASMMidiFunctions.s` `_asmPolyWav$` | Covered automatically via `_asmWavWav$`; still regression-test ch 5 |
| README MIDI implementation | Still advertises “cc1: 16 possible / cc2: 32 possible” |

---

## 4. Wavetable generator — the recipe is not implementable as written

### 4.1 Formant Hz without F0 is meaningless

“F1 = 730 Hz” cannot be turned into 32 samples until you pick a **reference fundamental**. A 32-sample cycle has **16 harmonics**. Nyquist = 16 · F0.

| F0 | Nyquist | ee F2 = 2290 Hz |
|---|---|---|
| 65 Hz (C2) | 1040 Hz | gone |
| 220 Hz (A3) | 3520 Hz | ~harmonic 10 |
| 440 Hz (A4) | 7040 Hz | ok; ee F1 = 270 is sub-fundamental |

**Suggested lock:** bake every slot at **F0 ≈ 220 Hz**. Vowels will collapse in the bass and thin out on top. That is the medium, not a tuning bug. Document the usable range (roughly G2–A4) in the generator header comment.

### 4.2 Crossfade of cycles is not a talkbox

The HANDOFF says: interpolated frames via “linear crossfade of the pre-quantized cycles, then quantize.”

Two problems:

1. **Pre-quantized then quantize** is a contradiction. Lerp in float, then quantize **once**. Crossfading 4-bit cycles stair-steps and aliases.
2. Linear crossfade of two vowel cycles is **two formant sets at once** (a blend), not a vocal-tract glide. For talkbox colour, interpolate **F1 / F2 / F3 (and bandwidths)**, then resynthesize each frame from the harmonic series.

### 4.3 Missing synthesis details that actually matter at 4-bit / 32 samples

- Glottal source tilt, ~−6 to −12 dB/oct. Flat harmonics + 4-bit quantization = buzzy noise, not voice.
- Formant bandwidths (typical F1 ~90 Hz, F2 ~110 Hz, F3 ~170 Hz). “Proximity to the formant bands” needs a defined kernel (e.g. one-pole resonator magnitude, or a Gaussian in Hz).
- DC: Game Boy 4-bit is unipolar **0–15**, midpoint **8**. Center on 7.5/8, not 0. The existing triangle `0x01,0x23,…,0xFE,0xDC,…` is already centered.
- Pack high nibble first — the HANDOFF has this right (`0x01,0x23` = samples 0,1,2,3).
- F3 is polish at this resolution. Spend perceptual time on F1/F2 separation, as the HANDOFF says. Agreed.

### 4.4 Generator outputs should not be “optional”

PNG/CSV is optional. **Listening is not.**

`tools/gen_wavetables.py` should emit, in one run:

1. The C initializer (`const UBYTE wavData[1024] = { … }`) ready to paste into `mGB.h`.
2. A looped 16-bit WAV of the 64-frame morph at the reference F0, each frame held long enough to hear (e.g. 0.25 s × 64).
3. A dry dump of 64×32 nibble values so Wave RAM in an emulator can be diffed against the generator.

Do not paste into `mGB.h` until the morph WAV is something you would actually play.

---

## 5. Loader sketch — small corrections

Intended insertion point is **after** `wavShapeLast` is stored (`mGBASMFunctions.s:54–55`), replacing only `:57–60`. A is still the index. C is then reused as the Wave RAM dest (`ld C, #0x30`), so it is fine to clobber C during the ×16.

Suggested sequence (sdasgb, matching the file’s mixed case):

```asm
    ; A = waveform index 0..63
    ld  HL, #_wavData
    ld  B, #0x00
    ld  C, A            ; BC = index
    sla C
    rl  B               ; *2
    sla C
    rl  B               ; *4
    sla C
    rl  B               ; *8
    sla C
    rl  B               ; *16  -> BC = 0..1008
    add HL, BC
```

Do **not** use:

```asm
    ; WRONG for index >= 16
    rlca
    rlca
    rlca
    rlca                ; overflows A; high bits of index*16 are lost
```

`sla` / `rl` are valid SM83 (`CB`-prefixed). sdasgb has no line-join; one instruction per line, as the HANDOFF already notes.

`lda hl,4(sp)` stays. Index-based keeps the 1-byte stack arg. The call site in `_asmUpdateWavData$` (`push af` / `inc sp` / `call _asmLoadWav` / `lda sp,1(sp)`) does not change.

After the copy, current code always:

```asm
    ld  A, #0x80
    ld  (#0xFF1A), A    ; NR30 on
    ld  hl, #_wavCurrentFreq
    ld  A, (hl+)
    ld  (#0xFF1D), A    ; NR33
    ld  A, (hl)
    or  #0x80
    ld  (#0xFF1E), A    ; NR34 trigger
```

This is the click. Split into `asmLoadWav` (always rewrite RAM) and a retrigger that note-on calls. Live CC morph should skip the `or #0x80`.

---

## 6. Toolchain concerns

The HANDOFF’s setup (`brew install sdcc`, `git submodule update --init`, `make`) is a Mac-shaped sketch, not a recipe.

### 6.1 SDCC version is unpinned and will likely fail

`gbdk-n` wraps whatever `sdcc` is on `PATH`. Homebrew / distro SDCC 4.x:

- renamed the port `gbz80` → `sm83`
- changed the default calling convention (SDCC 4.2)

This 2015 tree (`lda hl,4(sp)`, `push bc` prologues, `#_wavData` in sdasgb) was built against **SDCC 3.6-era** gbdk-n. Latest `brew install sdcc` is the most likely way to get a linker/assembler that does not accept these files.

**Suggested change:**

1. Pin a known-good SDCC **3.6.x / pre-4.2** (record the exact version in the patch README).
2. Or budget a port to [GBDK-2020](https://github.com/gbdk-2020/gbdk-2020) — that is a real project, not a prerequisite checkbox.
3. Linux: do not `apt install sdcc` latest either. Same trap.
4. First milestone: build **unmodified** mGB and, if a known-good `mgb.gb` exists, diff it. Do not stack addressing changes on an unproven toolchain.

### 6.2 `const UBYTE wavData[1024]` must land in ROM

The HANDOFF checks “did the 1024-byte table spill a bank.” The more important check: is `_wavData` in **ROM** (`0x0000–0x7FFF`), not WRAM?

- With SDCC, `const` should go in `_CODE` / `_CONST`. Then `ld HL, #_wavData` is a 16-bit ROM address and 1024 bytes is cheap.
- If `const` is ignored (old GBDK / lcc behaviour), you get 1024 bytes of WRAM **plus** a GSINIT copy. The 2014 [Gameboy Genius writeup](https://web.archive.org/web/20210420003230/https:/blog.gg8.se/wordpress/2014/06/30/where-the-donk-does-mgb-store-its-channel-3-waveforms/) is exactly this: the table was not in the ROM image as a compact blob, it was immediate-load init into RAM at `$C14D`.

After `make`, open the link map (`-Wl-m` is already on the `mgb.c` compile line) and record `_wavData`’s address. Fail the build if it is `>= 0xC000`.

mGB is a ~32 KB unbanked (or single-bank) ROM with `-ya 1` SRAM. +768 bytes of const data should fit **if** it is actually ROM. Confirm; don’t assume.

### 6.3 Tracking

Because `mGB-master/` is git-ignored, decide **before** the first successful build:

- fork mGB into its own tracked repo, or
- un-ignore a small `mGB-master/patches/` (diff + generated table + `gen_wavetables.py` + pinned SDCC version).

Otherwise this work is easy to lose, as the HANDOFF already says.

---

## 7. Verification — what’s missing

The HANDOFF’s end-to-end list mixes two repos (mGB ROM vs RetroPlug AU). An engineer with only mGB cannot run steps 2 and 5.

### 7.1 ROM-only gates (add these)

These prove the addressing fix, which is the actual risk:

1. Build unmodified ROM (toolchain proof).
2. Build with index×16 loader and a **diagnostic bank** (slot N = N copies of nibble `N`, or a unique byte at `[0]` of each wave).
3. SameBoy/BGB: MIDI ch 3 note-on, CC1 = 0 / 64 / 127. Dump `FF30–FF3F`. Must match slots 0 / 32 / 63. This is the test of `B=#0x00` being gone.
4. CC1 = 127 must not silence, wrap, or show slot 0.
5. CC2 ramp: if the no-retrigger loader is in, listen for clicks vs the old path.

AU smoke (`tests/AuStateSmokeTest.cpp`, `build/mgb-smoke.json`) is a useful *plugin* regression. It does **not** prove 16-bit index math. Non-silent + finite render passes even if every CC1 value loads slot 0.

### 7.2 Channels 1 / 2 / 4

Agreed — they should be untouched. Grep the diff for `NR1`, `NR2`, `NR4`, `pu1`, `pu2`, `noi` as a sanity check. The only shared risk is a link-map spill moving something else.

### 7.3 RetroPlug / Logic

Fine as a later listen-pass. Public RetroPlug now advertises built-in mGB; this fork may still be path-based. Either way: load the new `.gb` over whatever is default. Stereo-only AU notes are plugin history, not ROM work.

Do not block ROM completion on a Logic session.

---

## 8. Suggested revised change list

Replace the HANDOFF’s six touch points with this ordered list.

### Phase 0 — locks (no code)

- [ ] Morph loader: live Wave RAM rewrite **without** NR34 retrigger. Retrigger stays on note-on / first load.
- [ ] CC mapping: **A** (dual absolute) or **B** (base+offset). MIDI asm and C `case 14/15` identical, including `& 0x3F`.
- [ ] EWI / breath: ch 3 CC2 stays vowel sweep (**H1/H3**) or breath stays dynamics and morph moves off CC2 (**H2**). Do not touch PU1/PU2 CC2 (envelope).
- [ ] Bank layout: vocal-only, or 0–15 original + 16–63 morph with wrap-in-group.
- [ ] Generator F0 = 220 Hz; interpolate formants, not quantized cycles.
- [ ] SDCC pinned; `_wavData` must be ROM.
- [ ] Tracking: fork or `patches/` dir.

### Phase 1 — toolchain

- [ ] Init `gbdk-n`, pin SDCC, `cd Source && make` on **unmodified** sources.
- [ ] Record `.map` addresses for `_wavData`, `_asmLoadWav`.

### Phase 2 — addressing only

- [ ] `wavData[256]` → `wavData[1024]` (diagnostic contents, not vowels yet).
- [ ] `wavDataOffset` meaning → index 0–63. Keep `UBYTE`.
- [ ] `asmLoadWav` ×16 in 16-bit (`sla c`/`rl b`).
- [ ] MIDI CC1: `srl a` / `and #0x3F` → `dataSet[14]` and `wavDataOffset`.
- [ ] MIDI CC2 and C `case 14/15` per the locked mapping.
- [ ] `tableData[14][2] = 64`, `tableData[15][2]` per mapping; case 14 display → hex.
- [ ] Prove with Wave RAM dumps at CC 0 / 64 / 127.

### Phase 3 — content

- [ ] `tools/gen_wavetables.py` with F0, formant lerp, tilt, bandwidths, 4-bit center-8, high-nibble packing.
- [ ] Listen to the morph WAV. Hand-tune amplitudes.
- [ ] Paste initializer into `mGB.h`. Keep originals in 0–15 if layout (2).
- [ ] Update README MIDI section (cc1: 64 possible, cc2: per mapping).

### Phase 4 — morph quality (the old “stretch”, now required)

- [ ] Split loader: rewrite RAM vs retrigger.
- [ ] CC2 ramp listen-test. Clicks remaining = DAC-off pop; decide if NR32 mute-around-write is enough.
- [ ] Optional: skip NR30 off on CGB model only, if SameBoy is running CGB.

### Phase 5 — plugin listen (optional)

- [ ] Point RetroPlug at the new `.gb`. Ch 3 note + CC automation. Confirm 1/2/4 unchanged.

---

## 9. Suggested CC / C snippets (mode A — dual absolute)

Use these if you take the recommended mapping. Mode B is a two-line change (add then mask).

**C (`mGBSynthCommonFunctions.c`):**

```c
case 14:
    wavDataOffset = dataSet[14] & 0x3F;
    break;
case 15:
    wavDataOffset = dataSet[15] & 0x3F;
    break;
```

**MIDI CC1 (`_asmWavWav$`) — replace the `RLCA / AND #0xF0 / SWAP` block:**

```asm
    ld  hl, #_valueByte
    ld  A, (hl)
    srl A
    and #0x3F
    ld  de, #_dataSet + 14
    ld  (de), A
    ld  hl, #_wavDataOffset
    ld  (hl), A
```

**MIDI CC2 (`_asmWavOst$`) — same scale, write `dataSet[15]`:**

```asm
    ld  hl, #_valueByte
    ld  A, (hl)
    srl A
    and #0x3F
    ld  de, #_dataSet + 15
    ld  (de), A
    ld  hl, #_wavDataOffset
    ld  (hl), A
```

Under mode A, CC1 and CC2 both select a slot directly. The DAW fader you automate is the one that sounds. No hidden add. `dataSet[14]` / `[15]` still exist so the LCD has something to show.

---

## 10. Suggested generator sketch (Python)

Not a full script — the contract the HANDOFF is missing:

```text
F0          = 220.0          # Hz, bake pitch
N           = 32             # samples / cycle
HARMONICS   = 16             # = N/2
VOWELS      = [
    ("ah", 730, 1090, 2440),
    ("eh", 530, 1840, 2480),
    ("ee", 270, 2290, 3010),
    ("oh", 570,  840, 2410),
    ("oo", 300,  870, 2240),
]
BW          = (90, 110, 170) # Hz
TILT_DB     = -12            # dB/oct above F0
FRAMES      = 48             # if slots 16–63; or 64 if vocal-only

For each frame:
    lerp F1,F2,F3 along the vowel loop (and last→first)
    for k in 1..HARMONICS:
        f = k * F0
        amp = glottal_tilt(k) * sum_formant_resonators(f, F1,F2,F3, BW)
        add amp * sin(2π k n / N)          # or cos; pick one and stick to it
    remove DC, peak-normalize, offset to 7.5
    quantize to 0..15
    pack high nibble first → 16 bytes
```

Keep originals by slicing `wavData[0:256]` from current `mGB.h` and concatenating.

---

## 11. Risk register (revised)

| Risk | HANDOFF rating | Actual | Mitigation |
|---|---|---|---|
| NR30/NR34 retrigger clicks | Stretch / follow-up | **Blocks the morph feature** | Split loader; no NR34 on live update |
| 4-bit vowel realism | Tuning time | Real, plus F0 was unspecified | Lock F0=220; formant lerp; listen-pass |
| ROM/bank fit | Check link map | Real, but **ROM vs WRAM** is the sharper check | Fail if `_wavData >= 0xC000` |
| 8-bit address cap | Main bug being fixed | Correct | Index×16 in asm |
| CC1 `RRCA` vs `SRL` | “verify on hardware” | Fine for 7-bit MIDI; sloppy | Use `srl a` |
| Ost 0–31 vs C 0–F | Named latent bug | Real; two paths already diverge | Unify in this patch |
| EWI breath = CC2 | Not mentioned | Ch 3 CC2 is already shape offset, not envelope; plan widens it into vowel sweep | Lock H1/H2/H3; do not touch PU1/PU2 CC2 |
| UI max 16 / glyph table | Not mentioned | MIDI 63 + d-pad Up → 15 | `tableData` + display |
| Toolchain | `brew install sdcc` | Latest SDCC will likely not build this tree | Pin 3.6-era or port to GBDK-2020 |
| Gitignore | Named | Real | Track patches before first build |
| Plugin rebuild | None needed | True if ROM is a file path | Load the new `.gb`; don’t wait on AU |
| AU smoke as bank-reach test | Proposed | Too weak | Wave RAM dump at CC 0/64/127 |

---

## 12. Bottom line

The HANDOFF is a good map of a nasty 8-bit corner: citations are accurate, the preferred addressing model is correct, the vocoder disclaimer is correct. It is **not** ready to implement as-is.

The gaps are product decisions (what CC2 *is*, what the 64 slots *are*) and one hardware constraint (you cannot morph Wave RAM by retriggering NR34) that the stretch section names and then schedules after the demo that needs it.

**Before anyone writes the patch:**

1. Lock morph loader (no NR34 on live update), CC mapping (A or B), bank layout (vocal vs 16+48).
2. Pin SDCC; build unmodified mGB first.
3. Change loader addressing only; fill extra slots with a recognizable ramp; prove CC1=127 loads slot 63 via a Wave RAM dump.
4. Then run `gen_wavetables.py` (F0=220, formant lerp, glottal tilt), listen to a morph WAV, then paste.
5. Keep MIDI and C math in lockstep; update `tableData` maxes and shape display; mask `& 0x3F` on every store.
6. Only then RetroPlug / Logic.

After those locks, this is a solid one-ROM job. Without them, the likely result is a 64-slot table that still sounds like 16 stepped waves with extra clicks, a CC2 that wraps through triangle, and a LCD that lies.
