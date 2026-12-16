# Mac instrument review and mGB audition

## Status

The local work is in the sibling checkout `RetroPlugMac-audio-review` on
`review/mgb-audio`. Its baseline was `8cd1a807`. The compatibility merge at
`8c7fd11b` brings together the existing stereo AU work and Mac fixes. The
tested code is `2ab3a67f`. The original checkout remains on local main
`349c9b64`. No main merge, push, installation or release was performed.

One implementer investigated the Mac port, reviewed the changes and ran
the checks below. The separate cartridge team independently tested both
AU versions. A full independent source review of the Mac changes is still
pending. For the Wave64 phase plan see `HANDOFF.md`. The separate local
mGB fork has its own `AGENT_HANDOFF.md` on `wave64` at `3c72cda`, with the
reviewed integration at `d14dc5c`. Both are awaiting owner approval for merge.

## What the tick was

A single dry mGB pulse reproduced a sharp level change when the emulated
sound circuit switched on and off. The guide performance through one saved
instrument peaked at −16.2 dBFS, well below the digital ceiling. That render
used guide MIDI, so its results describe the instrument in isolation. They
do not establish the peak of any particular live mix.

A separate controlled test played MIDI note 65 at velocity 8 on channel 2.
The first 5 ms peaked at −18.1 dBFS and the held tone peaked at −35.6 dBFS.
With **Settings → Soften mGB note edges**, both measured −35.6 dBFS.
The option subtracts the offset before filtering and smooths each active
voice independently over 4 ms at the start and 1 ms at the end. It defaults
to off, saves per machine and leaves the native waveform edges audible.
Old songs keep their original setting. The currently installed AU lacks
this control. Wave64 itself works in the existing AU.

## Verified on Apple Silicon

Rebuild and test commands are in the README. The clean Release build from
the tracked tree matched the staged copy in `build/Ready`. Its local signature
passed strict verification. All offline tests must use an isolated home.
The test runners set one up. An early debug build overwrote the local settings
and log during testing. The six settings and mapping files match the backup
after recovery. The exact previous log could not be recovered. New startup
code preserves custom settings and existing log content.

- Ran both the stock and Wave64 cartridges through the AU and native tests.
  Checked 44.1, 48 and 96 kHz, 128, 512 and 257 frame buffers respectively,
  quiet notes, asymmetric stereo overlap, host timing, mixed-cartridge MIDI,
  legacy snapshots, full 32 KiB mGB saves and restore without a sidecar.
- Verified cold first-event playback in fast mode for DMG-B, CGB-C, CGB-E
  and AGB. The plug-in prepares fresh mGB cartridges during loading. This
  adds some work at load time. Saved machines bypass the preparation.
- Repeated native editor and menu interactions, including failed file
  operations, replacement, relinking, duplication and saving. Checked clock
  events through count-in and wrap. Tested message lifetimes and directory
  watchers. The Cocoa editor opened and closed four times. macOS leaks
  reported zero leaks across 35 AU lifetimes, including 12 without playback.
- Verified all 64 recorded sounds and both 32-step sweeps in the staged AU
  on CGB-C and DMG-B and with smoothing on CGB-C. In a dedicated Logic
  project, the installed AU played the new cartridge on one stereo strip
  with no effects. Confirmed the CC1 changes, both sweeps and the other
  three voices by listening and measuring the bounce. Replayed the saved
  plug-in state in isolated hosts after removing the temporary preset.
- The new AU was tested in a local host. Live Logic playback used the
  existing AU. Windows, physical hardware and a live LSDj performance were
  outside the checks. Archived example audio, private comparisons and test
  data stay out of Git. Local listening pages are in `build/Auditions` and
  the separate cartridge kit is `build/mGB Wave64.zip`.

## NEXT ACTION

Keep the staged component separate until the owner authorizes installation.
If authorized, preserve the existing user component outside the plug-in
scan directories, leave the system copy alone and verify which component
Logic actually loads. Check a saved project and the new menu in Logic.
Before merging, obtain review and owner approval and reconcile the original
branch divergence without overwriting local changes. Publishing requires a
separate owner request.
