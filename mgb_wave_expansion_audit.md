# Audit: mGB Wave-Channel Expansion Plan

## Executive Summary

The plan is well-researched and correctly identifies the critical touch points for expanding the wave bank from 16 to 64 slots. However, several gaps, simplifications, and under-specified areas could cause implementation friction, silent failures, or incorrect morph behavior. The most significant risks are in **C/UI integration**, **MIDI CC scaling semantics**, **ROM bank overflow**, and **formant synthesis fundamentals**.

---

## 1. Critical: C Code & UI Integration Gaps

### 1.1 `dataSet[14]` bounds in the internal menu/UI path
The plan updates `mGBSynthCommonFunctions.c:94` to treat `dataSet[14]` as a 0–63 index, but it does **not** identify where `dataSet[14]` is incremented/decremented by the internal menu/UI code. Upstream mGB has button/knob handlers that bound `dataSet[14]` to 0–15 (the original shape count). If those bounds checks are not widened to 0–63, the internal menu will still only access the first 16 slots, creating a mismatch with the MIDI path (which writes 0–63). 

**Action needed:** Audit `mGB.c` and any UI/input handlers for hard-coded `0x0F` masks or `> 15` bounds checks on `dataSet[14]`.

### 1.2 `mGB.c:39` call site ambiguity
The plan states "no change" to argument passing width, but `mGB.c:39` currently calls `asmLoadWav(wavDataOffset)`. If `wavDataOffset` was previously a byte offset (0–255) and is now redefined as an index (0–63), the C call site does not need to change *only if* `wavDataOffset` is already the correct index. However, if any C code elsewhere computes `wavDataOffset` as an offset (e.g., `(shape << 4) + offset`), those sites must be updated. The plan covers the `updateValueSynth` cases but may miss other direct assignments.

**Action needed:** grep for all assignments to `wavDataOffset` across the C sources.

---

## 2. MIDI CC Scaling: Semantics Are Under-Specified

### 2.1 CC1 (`_asmWavWav$`): `RRCA; AND #0x3F` is suboptimal
The plan suggests `RRCA` followed by `AND #0x3F` to map 0–127 → 0–63. A single `SRL A` achieves the same result in one instruction (128 values ÷ 2 = 64 bins; 127 → 63, 0 → 0). `RRCA` also works but requires the mask because it rotates bit 0 into bit 7, leaving garbage in the high bits.

**Recommendation:** Use `SRL A` instead. Verify on hardware that CC=127 selects slot 63 and CC=0 selects slot 0.

### 2.2 CC2 (`_asmWavOst$`): morph range is unclear
The plan says "scale CC 0–127 → a fine step and write `dataSet[15]`" but does not specify the target range. The current code scales to 0–31 (`AND #0x1F`). If retained, and combined with the proposed case-15 math:

```c
case 15: wavDataOffset = (dataSet[14] + dataSet[15]) & 0x3F;
```

Then CC2 provides at most a +31 step forward from the base vowel, wrapping at 64. This means:
- You cannot sweep the full bank from an arbitrary starting point without wrap.
- The morph direction is always positive (no backward sweep).
- The perceived glide speed depends on the base index because of the modulo wrap.

**Decision needed:** Should `dataSet[15]` scale to 0–63 (full range, no wrap issues) or remain 0–31? Should it be a signed offset (−32 to +31) for bidirectional morph? The plan says "wrap within a vowel group or roll across the whole 64" but does not commit.

### 2.3 CC1 vs. CC2 interaction is not fully specified
With the proposed case-14/case-15 math, CC1 sets the base index and CC2 adds an offset. If a user sends CC1=0 (slot 0) and CC2=127 (offset 31), the result is slot 31. If they then send CC1=63 (slot 63) with CC2 still at 127, the result wraps to slot 30. This "relative offset" behavior may be surprising if users expect CC2 to be an absolute sweep position.

**Alternative to consider:** Treat CC1 as coarse (0–63, absolute) and CC2 as fine fractional index (0–127 maps to 0.0–0.99 of a slot), enabling smooth sub-slot morphing. This would require interpolating waveforms in real time (impossible on GB) or pre-computing denser interpolation steps. Given hardware constraints, the relative-offset approach is acceptable, but document the behavior explicitly.

---

## 3. Assembly Addressing: Correct but Verify Register Pressure

### 3.1 The `sla C / rl B` ×16 loop is correct
The proposed 4× shift loop correctly computes `BC = index × 16` for indices 0–63 (max 0x03F0 = 1008). This was verified algebraically.

### 3.2 Register clobbering in `asmLoadWav`
The plan does not verify whether the surrounding code in `mGBASMFunctions.s:49-164` depends on the values of `B` or `C` after the address computation. The original code used `ld B, #0x00` and `add HL, BC`, clobbering BC. Since BC is already consumed by `add HL, BC`, this is likely fine, but if any code after the loader expects BC to be preserved, the shift loop (which also uses BC) does not change the clobber contract.

**Minor note:** An alternative 16-bit multiply could use:
```asm
    ld  B, A
    ld  C, #0x00
    swap B
    swap C
    and C, #0xF0
    and B, #0x0F
```
This is not shorter but avoids loop-like repetition. The shift approach is clearer; stick with it.

---

## 4. ROM Bank Overflow: Real Risk, Weak Mitigation

### 4.1 The 1024-byte table may spill out of home bank
The plan correctly flags this but offers only "check the link map" as mitigation. On Game Boy, `ld HL, #_wavData` is a 16-bit absolute address. If the linker places `wavData` in a switched bank (because bank 0 overflowed), the loader will silently read garbage from the wrong bank.

**Concrete concern:** gbdk-n projects often run tight in bank 0. Adding 768 bytes (256 → 1024) is significant. If the existing code+data is near the 16 KB boundary, this could push `wavData` into bank 1 (0x4000+), which is not accessible via the home-bank addressing used.

**Stronger mitigation needed:**
- Force `wavData` into a specific section/bank using SDCC pragmas or linker directives (e.g., `#pragma bank=0` or a custom `.area` directive).
- If bank 0 is full, the *only* fix is to move `wavData` into a fixed bank and add bank-switching logic to `asmLoadWav`, which is a much larger change.
- The plan should include a linker script or section pragma as part of the change set, not just a post-build check.

---

## 5. Waveform Synthesis: Under-Specified and Fundamentally Constrained

### 5.1 Formant frequencies vs. pitch tracking
The plan specifies absolute formant frequencies (e.g., F1=730 Hz for "ah"). However, the Game Boy wave channel is a wavetable oscillator: the 32-sample waveform is played at the programmed frequency. The harmonic content of the waveform is fixed relative to the playback rate. This means:
- The *perceived* formant frequencies scale with the note pitch.
- The vowel will only sound "correct" near the pitch at which the wave was designed.
- Playing a high note will shift formants up; playing a low note will shift them down.

This is a **fundamental limitation of wavetable synthesis without resynthesis**, not a bug. The plan should state this explicitly so expectations are managed. A true talkbox/vocoder maintains constant formant frequencies regardless of pitch; this implementation cannot.

### 5.2 Implied fundamental frequency for generation
The `gen_wavetables.py` script needs to know the implied fundamental frequency of the 32-sample cycle to correctly place formant harmonics. Is it 44100/32 ≈ 1378 Hz? Or is it based on a reference note (e.g., A4 = 440 Hz)? The plan does not specify. This choice determines which harmonics are emphasized and thus how the vowel sounds at different pitches.

**Recommendation:** Design the waveform for a mid-range note (e.g., A3 or A4) and document the reference pitch. Users will need to know that the vowel character is optimized for that range.

### 5.3 DC offset and 4-bit unsigned quantization
The Game Boy wave channel uses unsigned 4-bit samples (0–15). Vocal waveforms are bipolar. The plan says "normalize, quantize to 4-bit (0–15)" but does not specify DC biasing. If the synthesis produces signed samples (−1 to +1), they must be biased to 7.5 (midpoint of 0–15) before quantization. A waveform centered at 0 will sound very different from one centered at 7.5 when loaded into Wave RAM.

**Action needed:** Explicitly specify DC bias (e.g., `sample = int((normalized + 1.0) * 7.5 + 0.5)`) in the generator script.

### 5.4 Harmonic synthesis method is vague
"Sum of harmonics weighted by proximity to the formant bands" is descriptive but not prescriptive. Questions left open:
- How many harmonics? (Suggest up to Nyquist, but for 32 samples that's 16 harmonics.)
- What bandwidth/Q for each formant? (Typical: 50–100 Hz for F1, wider for higher formants.)
- Linear amplitude or dB-scale weighting?
- Should the fundamental be attenuated for certain vowels?

**Recommendation:** Provide a concrete formula in the script, e.g., Gaussian formant envelopes:
```python
amp = sum(exp(-((h*f0 - F_n)**2) / (2*B_n**2)) * (1/h) for h in harmonics)
```
where `B_n` is the formant bandwidth.

---

## 6. Build Toolchain: Version Compatibility Risk

### 6.1 `brew install sdcc` may install an incompatible version
The plan assumes `brew install sdcc` Just Works™. gbdk-n is old (last updated ~2016–2018) and was built against specific SDCC revisions (e.g., 3.5.x–3.6.x). Modern SDCC (4.x+) has changed calling conventions, register allocation, and assembler syntax in ways that can break gbdk-n compatibility.

**Risk:** The build may fail with cryptic assembler or linker errors, or produce a broken ROM, if SDCC 4.x is used.

**Mitigation:** Specify the known-good SDCC version (check gbdk-n README/travis config). If modern SDCC is incompatible, provide a fallback (e.g., build SDCC from source at the correct tag, or use a Docker image with the legacy toolchain).

### 6.2 Empty gbdk-n submodule
The plan notes the submodule is empty but does not mention that `mGB-master/.gitmodules` may point to a URL that requires authentication or may be unreachable. Verify the submodule URL is still valid.

---

## 7. Verification: Missing Edge Cases

### 7.1 Real hardware vs. emulator
The plan mentions Wave RAM timing as a "follow-up" but does not explicitly require testing on real DMG hardware. SameBoy (and most emulators) are lenient about Wave RAM access timing. A ROM that works in RetroPlug/SameBoy may click or corrupt on real hardware if Wave RAM is written at the wrong phase. Since the baseline still uses the safe NR30-off/on method, this is lower risk, but any future "stretch" optimization to avoid retrigger must be validated on hardware.

### 7.2 Slot 63 boundary test
The bank-reach test should specifically verify slot 63 (index 0x3F, offset 0x3F0 = 1008). This is the only slot that exercises the high byte of the 16-bit address computation (`B` becomes `0x03`). A bug in the shift loop would likely manifest here.

### 7.3 Silence detection is insufficient
"Assert non-silent, finite render" is a weak signal. The wave channel can be silent if:
- NR30 is not enabled correctly.
- NR32 volume is set to 0%.
- The waveform data is all 0s or constant.

A better test: capture the audio output, compute an FFT or zero-crossing rate, and verify that different slots produce measurably different spectral content.

---

## 8. Documentation & Maintainability

### 8.1 The "index vs. byte offset" decision should be locked in code comments
The plan prefers the index-based approach but documents the 16-bit-offset alternative in §6. Whoever implements this should add a comment at `wavDataOffset`'s declaration and at `asmLoadWav`'s prototype explicitly stating: "`wavDataOffset` is a waveform INDEX (0–63), not a byte offset. The loader multiplies by 16 internally."

### 8.2 `dataSet` semantic change needs a header comment
`dataSet[14]` and `dataSet[15]` change meaning (from shape/offset within 16 waves to coarse index/fine step within 64). Update the dataSet map comment at `mGB.h:506-512` to reflect the new semantics, or future maintainers will be confused.

### 8.3 `gen_wavetables.py` should be deterministic
The script should seed RNG if any stochastic tuning is used, and it should print the exact formant parameters used for each slot so the bank can be reproduced or audited later.

---

## 9. Missing Considerations

### 9.1 RetroPlug AU channel count
The plan mentions "mGB/RetroPlugMac now registers stereo-only after the AU channel-IO fix" as context. Ensure that the smoke test `AuStateSmokeTest.cpp` actually instantiates the stereo output path, or the test may not exercise the code path used in Logic.

### 9.2 Backward compatibility
If this fork is ever merged or shared, existing mGB users with saved projects that send CC1 0–127 expecting 0–15 shapes will now get 0–63. Their projects will select different waveforms. This is acceptable for a fork but should be noted as a breaking change.

### 9.3 Waveform slot 0–5 "classic timbres"
The plan reserves the first ~6 slots for classic waves (triangle, saw, pulse). Verify that the existing 16 waves map cleanly into these 6 slots, or decide which 6 to keep. The original 16 includes more than 6 unique shapes (various saws, squares, triangles, noise-like waves, etc.). Dropping from 16 to 6 is a loss of 10 classic timbres—document which ones are sacrificed and why.

---

## Priority Matrix

| Priority | Item | Section |
|----------|------|---------|
| **P0 (Blocker)** | Audit & update UI bounds checks on `dataSet[14]` | 1.1 |
| **P0 (Blocker)** | Force `wavData` into home bank; verify link map | 4.1 |
| **P0 (Blocker)** | Specify DC bias and reference pitch in waveform gen | 5.2, 5.3 |
| **P1 (High)** | Lock down CC2 scaling semantics (range, direction, wrap) | 2.2, 2.3 |
| **P1 (High)** | Verify SDCC version compatibility with gbdk-n | 6.1 |
| **P1 (High)** | Add explicit formant synthesis formula to script | 5.4 |
| **P2 (Medium)** | Replace `RRCA;AND` with `SRL A` in CC1 scaling | 2.1 |
| **P2 (Medium)** | Update `dataSet` map comments in `mGB.h` | 8.2 |
| **P2 (Medium)** | Decide which 10 of 16 classic waves to drop | 9.3 |
| **P3 (Low)** | Add spectral verification to smoke test | 7.3 |

---

*Audit conducted against plan version dated 2026-09-04.*
