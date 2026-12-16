# Mac instrument review and mGB controls

## Local controls update, 16 December 2026

The previous Mac work was reviewed, pushed and merged in PR #2 at
`2acec917` on `main`. The Wave64 cartridge was published separately in
`fyne4247/mGB` at `5e8915a`. The controls follow-up is local to the
`RetroPlugMac-keys` checkout on `fix/mgb-controls`, based on `2acec917`.
The implementer checked and tested `74cd894b`. No separate review, push or
merge has taken place for this follow-up. The cartridge is unchanged.

- mGB and Wave64 use soft note edges unless an explicit preference is saved.
  The prior build omitted false, so older sessions without the flag inherit
  the new default. The current build saves either choice per system.
- The editor honors cartridge filters, releases held keys on focus and map
  changes, and spaces taps so mGB can poll them. The original DMG needs
  longer than the color models. Mouse edits use normal Game Boy buttons
  and wait for the visible cursor to reach the selected value.
- A or S alone did not reproduce the reported screen stall. The old LSDj
  Shift binding could trigger Select plus the mGB edit key and switch the
  display off. The editor now offers click-to-wake and keeps Settings
  available when the host pauses audio. The saved demo uses D to edit.
  The Logic profile uses X. See the README for controls and test commands.
- Release build, both native and AU suites, leak checks, project recall,
  and Cocoa editor tests passed on stock mGB and Wave64. The extra editor
  matrix covered both profiles on DMG B, CGB C, CGB E and AGB. The installed
  user AU matched the tested build and passed signature checks and auval.
  The existing preset-name warning remains. A fresh host found the user
  component through macOS, restored the demo, played MIDI and read back
  changed screen values. The system-wide AU and input maps are unchanged.
- The owner approved the installation. The previous user component, a
  verified ZIP and settings are in the local RetroPlug support folder under
  `Backups/2026-12-16_083048`. Both versions display 0.3.4. The installed
  executable SHA-256 begins with `3ffccf05d89a`. A separate saved demo copy
  excludes autosaves and undo data. The open Logic project has unsaved
  changes and was left alone. Live Logic playback of this update is unverified.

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
voice independently over 4 ms at the start and 1 ms at the end. There is
no volume threshold or noise gate in this control.

## Earlier Apple Silicon checks for PR #2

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

Preserve the open Logic session. When the owner is ready to switch projects,
check the separate Wave64 demo in Logic with its saved keyboard profile.
Use a manual edit between CC1 and CC2 messages. If a screen stalls again,
record the keyboard profile, selected system, audio transport and any
screen message. Keep the controls branch local pending a publishing request
and review it before any merge.
