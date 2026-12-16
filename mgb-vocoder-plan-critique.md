# Critique and Suggested Changes — mGB Wave-Channel Expansion Plan

## Executive assessment

The plan is strong on reverse-engineering and on the core addressing strategy, but it is not yet safe to treat as an implementation-ready specification.

The best part is the proposed **index-based 64-wave design**: keep the waveform selector as an 8-bit index `0..63`, then compute `index * 16` inside the loader before adding it to `_wavData`. That preserves the existing one-byte argument passing and one-byte change detection while lifting the effective table-address limit beyond 255 bytes.

The main problems are higher-level:

1. The proposed **CC2 math contradicts the stated control scheme**.
2. Reserving classic timbres inside the 64-slot bank conflicts with a truly continuous vowel morph path.
3. The wavetable generator is underspecified acoustically because it gives absolute formant frequencies without defining the reference fundamental used to map those formants onto harmonic bins.
4. Smooth morphing may be limited by the current **NR30 off/on + retrigger** strategy, and that should be tested before committing to a full 64-frame bank.
5. The build instructions assume a modern Homebrew SDCC will be compatible with this older mGB/gbdk-n codebase, which is not something the plan has demonstrated.
6. Calling the change set “six touch points” is premature until all consumers of the changing variables have been audited.

The plan is therefore a good **technical investigation**, but it needs a design pass before implementation.

---

## 1. Critical issue: CC2 behavior does not match the stated goal

### What the plan says

The control scheme is described as:

- CC1: discrete selection of one of 64 slots
- CC2: continuous sweep across the ordered bank

Later, however, the recommended C-side behavior is:

```c
case 14:
    wavDataOffset = dataSet[14] & 0x3F;

case 15:
    wavDataOffset = (dataSet[14] + dataSet[15]) & 0x3F;
```

That makes CC2 a **relative offset from the current CC1 selection**, not an absolute bank sweep.

### Why that matters

If CC1 currently selects slot 20, then CC2 sweeps approximately:

```text
20, 21, 22, ... 63, 0, 1, ... 19
```

That is a wrapped relative offset.

It does **not** implement the simpler stated behavior:

```text
CC2 = 0   -> slot 0
CC2 = 127 -> slot 63
```

### Suggested change

If the intended control scheme is truly “either controller can directly address the 64-slot bank,” make both controllers absolute selectors:

```c
case 14:
    wavDataOffset = dataSet[14] & 0x3F;
    break;

case 15:
    wavDataOffset = dataSet[15] & 0x3F;
    break;
```

For the MIDI path:

```text
CC value 0..127
    >> 1
= waveform index 0..63
```

Then:

- CC1 is convenient for discrete jumps
- CC2 is convenient for automation ramps
- both select the same canonical waveform index

The distinction is ergonomic rather than arithmetic.

### Alternative

If relative morphing around the CC1-selected slot is actually desired, keep the addition, but explicitly redefine the control scheme to say so. The current plan should not claim both behaviors at once.

---

## 2. Critical issue: classic-wave preservation conflicts with the morph-bank design

### What the plan says

The 64 slots should form an ordered vowel path such as:

```text
ah -> eh -> ee -> oh -> oo -> ah
```

But it also suggests reserving the first several slots for existing triangle/saw/pulse-style timbres.

### Why that matters

If CC2 sweeps across all 64 slots, inserting unrelated classic waves into the sequence creates a discontinuity:

```text
triangle -> saw -> pulse -> ... -> ah -> eh -> ee -> ...
```

That works as a miscellaneous preset bank, but not as one continuous talkbox-style morph trajectory.

### Suggested change

For this ROM variant, use **all 64 slots for the vocal morph bank**.

The existing unmodified mGB ROM already preserves the classic waveforms. This custom ROM exists specifically to provide the vocal instrument.

If retaining classic timbres is important, use one of these alternatives:

1. Reserve a separate range and constrain CC2 to the vowel-only range.
2. Maintain two ROM builds:
   - stock/classic mGB
   - vocal/formant mGB
3. Add a future bank-mode selector if there is a compelling reason.

Option 2 is the simplest and least invasive.

---

## 3. Critical issue: the formant generator is missing a reference fundamental

### What the plan says

The proposed generator uses absolute target formants such as:

```text
ah: 730, 1090, 2440 Hz
ee: 270, 2290, 3010 Hz
```

Then it builds a single-cycle waveform whose harmonic amplitudes are weighted according to proximity to those formants.

### The missing parameter

A single-cycle wavetable consists of harmonics at:

```text
f0, 2*f0, 3*f0, ...
```

So the generator cannot determine which harmonic lies near 730 Hz, 1090 Hz, etc. unless a **reference fundamental `f_ref`** is defined.

Example:

```text
f_ref = 200 Hz
harmonics = 200, 400, 600, 800, 1000, 1200, ...
```

Only with that reference can the generator decide which bins should be emphasized for F1, F2, and F3.

### Suggested change

Add an explicit reference fundamental to the generator specification.

For example:

```python
REFERENCE_F0 = 200.0
```

Then define the harmonic spectrum using:

```text
frequency(h) = h * REFERENCE_F0
```

and weight each harmonic using one or more formant-band response functions.

### Important acoustic limitation

The resulting formants are not fixed in absolute Hz when the note changes.

Because the Game Boy is replaying the same single-cycle waveform at different pitches, the entire spectrum transposes with the note.

So if a wavetable resembles `/a/` around a 200 Hz reference pitch, playing it one octave higher moves all spectral peaks one octave higher as well.

This is not a failure. It is simply a property of single-cycle wavetable synthesis and should be stated explicitly.

The instrument will produce a **vowel-colored melodic wavetable timbre**, not pitch-independent human vocal formants.

### Recommended synthesis flow

A stronger generator specification would be:

```text
1. Choose a reference fundamental f_ref.
2. Define vowel anchors as F1/F2/F3 + bandwidth/gain values.
3. For harmonic h = 1..15:
      frequency = h * f_ref
      amplitude[h] =
          spectral_tilt(h)
          * sum(formant_response(frequency, each formant))
4. Use consistent harmonic phases across all frames.
5. Interpolate spectral/formant parameters between vowel anchors.
6. Synthesize 32 samples.
7. Remove DC offset.
8. Normalize consistently.
9. Quantize to unsigned 4-bit samples.
10. Pack high nibble first.
```

Using consistent phases matters because it makes adjacent frames differ mainly in spectral envelope rather than arbitrary phase relationships.

---

## 4. Concern: time-domain crossfading is not the cleanest morph-generation strategy

The plan suggests interpolating between vowel cycles, then quantizing.

That can work, but a cleaner approach is to interpolate the **spectral envelope or formant parameters**, then synthesize each intermediate waveform from the interpolated spectrum.

Recommended order:

```text
ah spectral parameters
    ->
intermediate spectral parameters
    ->
eh spectral parameters
    ->
...
```

rather than:

```text
waveform A samples
    ->
sample crossfade
    ->
waveform B samples
```

This keeps the morph tied to the intended vowel-spectrum trajectory.

---

## 5. Critical concern: retrigger/click behavior should be tested before building the final bank

### Current loader behavior

Each waveform change currently:

1. disables NR30
2. writes Wave RAM
3. re-enables NR30
4. retriggers the wave channel

That means a CC morph does not merely swap a lookup table. It repeatedly reinitializes/retriggers the channel.

### Why this deserves an early test

A 64-step automation sweep may create:

- audible clicks
- repeated attacks
- pitch/phase discontinuities
- zipper-like stepping

The plan currently treats this mostly as a later polish concern.

It should instead be an **early architectural test**.

### Suggested change

Before generating 64 polished vowel frames:

1. Expand the loader to 64 indices.
2. Populate only 8 or 16 deliberately different diagnostic waves.
3. Sweep CC2 rapidly.
4. Listen in RetroPlug/SameBoy.
5. Decide whether the existing reload/retrigger behavior is musically usable.

If it sounds acceptable, continue.

If it sounds bad, the loader/morph architecture needs to be reconsidered before more work is invested in the bank generator.

### Hardware compatibility note

The plan mentions possibly updating Wave RAM while the channel is running as a later optimization.

That should not be assumed to be a generally safe hardware-compatible solution. Original Game Boy hardware has restrictions and timing-sensitive behavior around CPU access to active Wave RAM.

If this project only needs to work in SameBoy/RetroPlug, emulator-specific behavior could potentially be exploited deliberately, but that should be treated as a separate design decision rather than silently assuming real-DMG compatibility.

---

## 6. Critical concern: the build-toolchain instructions are too optimistic

### Current recommendation

The plan proposes:

```bash
brew install sdcc
```

then rebuilding the older `gbdk-n` toolchain and mGB.

### Why this is risky

This codebase contains hand-written assembly that reads function parameters directly from the stack.

That means compiler calling-convention assumptions matter.

A modern SDCC release is not automatically guaranteed to behave identically to the compiler version used when this old project/toolchain was written.

### Suggested change

Make **building pristine upstream mGB** a mandatory prerequisite.

Recommended sequence:

```text
1. Record:
      sdcc --version

2. Restore/fetch the expected gbdk-n source.

3. Build gbdk-n.

4. Build completely unmodified mGB.

5. Boot the resulting ROM.

6. Verify the wave channel responds correctly to MIDI.

7. Only then begin modifying the ROM.
```

If the untouched build fails or produces broken behavior, do not debug the custom 64-wave implementation yet.

First establish a known-good compiler/toolchain combination.

---

## 7. Concern: “six touch points” should not be treated as authoritative yet

Changing `wavDataOffset` from:

```text
byte offset into wavData
```

to:

```text
waveform index 0..63
```

is a semantic type change even though its C type remains `UBYTE`.

The currently identified edit locations are probably the important ones, but the plan should not claim completeness until every consumer has been checked.

### Required reference audit

Search the entire mGB tree for:

```text
wavDataOffset
wavShapeLast
dataSet[14]
dataSet[15]
asmLoadWav
wavData
```

Inspect every reference for assumptions involving:

- `0..15` shape values
- `0..15` offset values
- `0..255` byte offsets
- `shape << 4`
- nibble packing
- menu display ranges
- preset serialization
- initialization/default values
- comparisons against `_wavShapeLast`
- helper routines that may recompute offsets

### Suggested wording change

Replace:

> The change set — six touch points

with:

> Known primary change points — verify with a global reference audit before implementation

That is more accurate and safer.

---

## 8. What should stay exactly as proposed

Several parts of the plan are strong and should be preserved.

### Keep the index-based loader argument

Use:

```text
waveform index: 0..63
```

not:

```text
byte offset: 0..1008
```

Then compute:

```text
index * 16
```

inside `asmLoadWav`.

Benefits:

- argument remains one byte
- `_wavShapeLast` remains one byte
- existing change detection stays simple
- stack argument width does not need to change
- only the source address computation becomes 16-bit

This is the cleanest architecture.

### Keep the 16-bit address computation in assembly

Conceptually:

```text
HL = &_wavData + (index * 16)
```

is the correct fix for the current hard 255-byte addressing ceiling.

The exact assembly syntax and register usage should still be validated in the real build.

### Keep the ROM-fit check

A 1024-byte table in the fixed/home ROM bank may be fine, but the final linker map should be inspected.

Do not assume the enlarged table fits safely merely because the source compiles.

### Keep plugin-side changes out of scope

If RetroPlug loads the `.gb` ROM from disk at runtime as documented in the current project, rebuilding the AU/plugin should not be necessary merely because `mgb.gb` changed.

That separation is sensible and reduces scope.

---

## 9. Suggested revised implementation order

### Phase 1 — establish a known-good baseline

1. Fetch/build the expected toolchain.
2. Record SDCC version.
3. Build untouched mGB.
4. Boot it in RetroPlug/SameBoy.
5. Verify wave-channel MIDI behavior.

Do not proceed until this works.

### Phase 2 — audit semantics before editing

Search all references to:

```text
wavDataOffset
wavShapeLast
dataSet[14]
dataSet[15]
asmLoadWav
wavData
```

Document every location whose assumptions change.

### Phase 3 — implement only 64-slot addressing

Change:

```text
wavData[256]
```

to:

```text
wavData[1024]
```

Keep:

```c
UBYTE wavDataOffset;
```

but redefine it as waveform index `0..63`.

Update `asmLoadWav` so it computes:

```text
&_wavData + index*16
```

using 16-bit arithmetic.

### Phase 4 — use diagnostic waveforms

Do not build the final vowel bank yet.

Fill the table with deliberately obvious test waves, for example:

- triangle variants
- progressively narrow pulses
- alternating patterns
- clearly different amplitude profiles

The goal is simply to prove that all 64 addresses are reachable.

### Phase 5 — fix CC semantics

Recommended behavior:

```text
CC1 0..127 -> index 0..63
CC2 0..127 -> index 0..63
```

Both should map with:

```text
value >> 1
```

and both should set `wavDataOffset` directly.

### Phase 6 — test rapid morph updates

Automate CC2 through the full range.

Listen specifically for:

- clicks
- repeated retriggers
- gaps
- unexpected pitch changes
- wrap bugs
- high-index corruption

This is the architectural checkpoint.

### Phase 7 — implement the vowel generator

Only after the loader/morph mechanism is proven usable:

1. choose `REFERENCE_F0`
2. define F1/F2/F3 anchors
3. define bandwidths/gains
4. apply spectral tilt
5. keep harmonic phases consistent
6. interpolate spectral parameters between vowel anchors
7. synthesize 32 samples per frame
8. DC-remove
9. normalize
10. quantize to 4-bit
11. pack high nibble first

Use all 64 slots for the vowel path unless a separate requirement emerges.

### Phase 8 — perceptual tuning

Audition the bank and tune:

- F1/F2 emphasis
- bandwidths
- spectral tilt
- vowel-anchor spacing
- normalization strategy
- morph frame density

The first two formants should receive priority.

### Phase 9 — final verification

Run the regression and Logic tests only after the bank sounds useful.

---

## 10. Verification checklist

### Build/toolchain

- [ ] SDCC version recorded
- [ ] gbdk-n builds successfully
- [ ] untouched mGB builds successfully
- [ ] untouched ROM boots
- [ ] untouched wave channel responds correctly

### Source audit

- [ ] every `wavDataOffset` reference inspected
- [ ] every `_wavShapeLast` reference inspected
- [ ] every `dataSet[14]` reference inspected
- [ ] every `dataSet[15]` reference inspected
- [ ] every `asmLoadWav` call inspected
- [ ] no remaining `shape << 4` assumptions unless intentional
- [ ] no remaining 0..15 UI/preset assumptions unless intentional

### 64-wave loader

- [ ] index 0 selects slot 0
- [ ] index 63 selects slot 63
- [ ] all intermediate slots reachable
- [ ] no wrap at high indices
- [ ] no silent/corrupt region above slot 15
- [ ] `_wavShapeLast` comparison still behaves correctly

### MIDI semantics

- [ ] CC1 value 0 selects slot 0
- [ ] CC1 value 127 selects slot 63
- [ ] CC2 value 0 selects slot 0
- [ ] CC2 value 127 selects slot 63
- [ ] CC2 sweep is monotonic
- [ ] no hidden dependency on previous CC1 value

### Morph behavior

- [ ] rapid sweep tested before final bank generation
- [ ] retrigger artifacts characterized
- [ ] clicks judged musically acceptable or architecture revised
- [ ] no emulator instability

### Vowel generator

- [ ] reference fundamental explicitly defined
- [ ] F1/F2/F3 values documented
- [ ] formant bandwidths documented
- [ ] spectral tilt documented
- [ ] harmonic phases consistent between frames
- [ ] DC removal applied
- [ ] normalization strategy documented
- [ ] quantization verified as 0..15
- [ ] nibble order verified
- [ ] exactly 64 * 16 = 1024 bytes produced

### ROM/linking

- [ ] linker map inspected
- [ ] `wavData` remains in a safely addressable fixed region
- [ ] no unexpected bank spill
- [ ] channels 1/2/4 regression-tested

### Host integration

- [ ] rebuilt ROM loads in RetroPlug/SameBoy
- [ ] no AU rebuild required for ROM-only changes
- [ ] Logic CC automation reaches the complete bank
- [ ] final vowel sweep auditioned in musical context

---

## Bottom line

The plan's core low-level decision is good:

```text
0..63 waveform index
    ->
multiply by 16 inside asmLoadWav
    ->
16-bit address into a 1024-byte table
```

That should remain the foundation.

Before implementation, however, the specification should be revised in four important ways:

1. Make CC2 semantics unambiguous and preferably absolute.
2. Use the full bank for the vowel trajectory rather than mixing unrelated classic waves into the morph path.
3. Define a reference fundamental and spectral-generation method for the formant bank.
4. Treat rapid reload/retrigger behavior as an early architectural test, not a late polish item.

Finally, the build environment and global source-reference audit should be promoted to prerequisites. The current plan has likely identified the primary edit sites, but it has not yet demonstrated that modern SDCC/gbdk-n behavior and every semantic consumer of `wavDataOffset` are safe.

With those changes, the handoff becomes much closer to an implementation-ready engineering spec rather than a strong investigation with a few unresolved assumptions.
