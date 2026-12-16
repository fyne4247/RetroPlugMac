# RetroPlugMac
An Apple Silicon/macOS continuation of Tom Yaxley's RetroPlug 0.3.x: a frontend for the SameBoy GameBoy emulator focused on music creation. This fork provides a Logic-compatible Audio Unit while preserving the original project's emulator, MIDI, LSDj, and Lua architecture.

## Features
- Wraps [SameBoy](https://github.com/LIJI32/SameBoy) v0.15.7
- Full MIDI support for [mGB](https://github.com/trash80/mGB)
- Syncs [LSDj](https://www.littlesounddj.com) to your DAW
- Emulates various [Arduinoboy](https://github.com/trash80/Arduinoboy) modes
- LSDj tooling - Realtime sample patching, .sav manipulation
- Lua scripting

## Download
Visit the [RetroPlugMac releases](https://github.com/fyne4247/RetroPlugMac/releases) page to download the latest macOS build. The original RetroPlug project and its newer rewrite remain available at [tommitytom/RetroPlug](https://github.com/tommitytom/RetroPlug).

## Installation
- Standalone:
  - Currently the standalone build is provided as a single executable file that can be placed anywhere you'd like.
- Audio Unit (macOS):
  - Copy `RetroPlugMac.component` to `/Library/Audio/Plug-Ins/Components` for all users, or `~/Library/Audio/Plug-Ins/Components` for the current user.
- VST (Windows):
  - Place the plugin .dll in your VST search path.  These paths can generally be configured in your DAW, though the following tend to be the recommended defaults:
    - VST2 (Windows): `C:\Program Files\Common Files\VST2`

NOTE: Depending on your system configuration, you may need to install the [latest Visual C++ redistributable](https://aka.ms/vs/16/release/vc_redist.x64.exe) from Microsoft.  If the plugin crashes when you try to load it, this is most likely the cause.

## Usage

Double-click the screen to choose a cartridge or drag a ROM onto it. A matching
`.sav` file is loaded if present. Right-click the screen for controls. For
[mGB](https://github.com/trash80/mGB), MIDI channels 1 and 2 play pulses, 3
plays the wave channel, 4 plays noise and 5 plays polyphonically. For LSDj,
choose a sync mode in its additional menu.

### Wave64 cartridges

With the separate Wave64 build of mGB, play on MIDI channel 3. Start with
MIDI note 57 for a pitch near 220 Hz. The shape number on the cartridge is
hexadecimal. For example, shape `20` is the first vowel.

| Sound | Cartridge display | CC1 values |
| --- | --- | --- |
| Original mGB | 00–0F | 0–31 |
| New classics | 10–1F | 32–63 |
| Vowels | 20–3F | 64–127 |

Each pair of CC1 values selects one shape. A CC2 sweep from 0 to 127 plays
only the vowels, from ah through eh, ee, oh and oo and back toward ah. Use
one control at a time. The most recent one determines the sound. The vowel
colors rise and fall with the pitch. Existing mGB automation uses a different
mapping, so try this cartridge on a fresh instrument track.

In Logic, set the instrument track’s MIDI Out Channel to 3 when playing
Wave64 alone. If you combine regions from several imported tracks, check
the Event List afterward. Logic can change their channels and pitches.
Use the ready-to-play project or preset to skip the cartridge splash.
For a fresh mGB cartridge with skipBootRom enabled, the plug-in prepares
the cartridge during loading so the first MIDI note can play. Regular
manual boot still shows the original startup sequence.

### Editing mGB and Wave64

Click a value on the Game Boy screen and drag up to increase it or down to
decrease it. For fine control, click the screen, use the arrows to select a
value, then hold the edit key and tap **Left** or **Right**. Right-click the
screen to see the current edit key or change it under **Settings → Keyboard**.

| Keyboard profile | Edit | Presets | Select | Stop all notes |
| --- | --- | --- | --- | --- |
| Default | D | W | Command on Mac | Return |
| Logic Pro (Z/X/A/S) | X | Z | A | S |

For pan, drag in one of four directions or hold the edit key and tap an arrow. **Left** and
**Right** pick a side, **Up** plays both sides and **Down** mutes both.
For multi-column edits, use the keyboard. To load a preset, select its
number and press the preset key. Holding Select while pressing the preset
key **saves over that slot**.

Select plus the edit key switches off the cartridge display. Click the
screen to wake it. If you see **Audio paused**, start playback so the host
runs the cartridge again. The right-click settings still work while paused.
If a manual wave selection keeps changing, check the region for CC1 and CC2
messages. The Wave64 demo uses both to change shapes during playback.

### Softer mGB notes

**Soften mGB note edges** is on by default for mGB and Wave64, including
older projects with no saved preference. It removes the level jump from
the simulated sound circuit and fades each voice in over 4 milliseconds
and out over 1 millisecond. Quiet sounds stay audible and other voices keep
playing. To use the original attack, right-click the screen, turn off
**Settings → Soften mGB note edges** and save the project. Each screen
remembers its own setting.

### Saving sounds

Saving the host project includes the plug-in session. To export a separate
cartridge save, use **System → Save .sav As...**. The plug-in leaves the original
`.sav` alone until you explicitly save it. mGB uses 32 KiB of cartridge memory.

Under **Project → Save Options**, **Prefer State** resumes the running machine.
**Prefer SRAM** boots the cartridge with its saved presets. Older mGB projects
that carried an empty cartridge save keep resuming their snapshot until you
choose a save preference. **Include ROM** lets a project reopen without locating
the original cartridge file.

## Configuration
RetroPlug is configurable with Lua configuration files.  The configuration files are written on first load if they do not exist, and will be written to the following locations:
- Windows: `C:\Users\USERNAME\AppData\Roaming\RetroPlug`
- macOS: `~/Library/Application Support/RetroPlug/0.3`

You can get to this folder quickly by using the `Settings -> Open Settings Folder...` option in the context menu.

- `config.lua` - contains default options for projects and systems
- `input/*.lua` - contains various input configurations

## Button Mapping
These mappings belong to the **Default** profile. New Mac configurations
use the [Logic Pro keyboard profile](#logic-pro-keyboard-profile).
|Button|Default key|Default pad button|
|------|-----------|------------------|
|A|D|B|
|B|W|A|
|Up|UpArrow|Up, Left Analog Up|
|Down|DownArrow|Down, Left Analog Down|
|Left|LeftArrow|Left, Left Analog Left|
|Right|RightArrow|Right, Left Analog Right|
|Select|Ctrl|Select (+ R2 for LSDj)|
|Start|Enter|Start|

There are also LSDj specific key bindings to actions:

| Action | Default key | Default pad button |
|--------|-------------|--------------------|
|DownTenRows|PageDown|R1|
|UpTenRows|PageUp|L1|
|CancelSelection|Esc|N/A|
|Delete|Delete|N/A|
|StartSelection|Shift (Hold)|X|
|CopySelection|Ctrl + C|N/A|
|CutSelection|Ctrl + X|N/A|
|PasteSelection|Ctrl + V|N/A|
|ScreenUp|N/A|Right Analog Up|
|ScreenDown|N/A|Right Analog Down|
|ScreenLeft|N/A|Right Analog Left|
|ScreenRight|N/A|Right Analog Right|

Additionally, `Tab` / `Pad Y` can be used to move between instances when multiple systems are loaded, and `Ctrl + S` can be used to save your project.

### Logic Pro keyboard profile

The macOS build ships with the `Logic Pro (Z/X/A/S)` keyboard profile as the **default** key map (`Z = B`, `X = A`, `A = Select`, `S = Start`, arrow keys as the D-pad). To switch to another profile, right-click the plugin display and choose `Settings -> Keyboard`. The default can be changed in `config.lua` (the `system.input.key` field).

Click the plugin display to give it keyboard focus. While focused, unmodified keys are captured by RetroPlug instead of triggering Logic's key commands. Standard macOS Command shortcuts continue to reach Logic, except for RetroPlug's documented save and LSDj cut/copy/paste shortcuts.

### Modifying Button Maps

Input maps have their own specific configuration format.  Both keyboard and pad inputs can be assigned directly to Gameboy buttons, or they can be assigned to actions which are defined in Lua scripts.  Both keyboard and pad inputs can be defined in a single file, but can be chosen independently of each other in a project.

To modify the button mapping, you can either edit one of the currently existing button maps, or create your own.  It is recommended that you make a copy of `input/default.lua` and modify it to suit your needs.  Your button map can then be selected in the context menu via the `Settings -> Keyboard` and `Settings -> Pad` menu options.

### Supported Keys:
Keys `0 - 9` and `A - Z` can be used for alpha numeric keys, as well as the following keys:

```
Backspace, Tab, Clear, Enter, Shift, Ctrl, Alt, Pause, Caps, Esc, Space, PageUp, PageDown, End, Home, LeftArrow, UpArrow, RightArrow, DownArrow, Select, Print, Execute, PrintScreen, Insert, Delete, Help, LeftWin, RightWin, Sleep, NumPad0, NumPad1, NumPad2, NumPad3, NumPad4, NumPad5, NumPad6, NumPad7, NumPad8, NumPad9, Multiply, Add, Separator, Subtract, Decimal, Divide, F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12, F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24, NumLock, Scroll
```

### Supported Pad Buttons:
The following buttons can be referenced in the input config:
```
Start, Select, Left, Right, Up, Down, A, B, X, Y, L1, R1, L2, R2, L3, R3, Home, Button17, Button18, Button19, Button20, Button21, Button22, Button23, Button24, Button25, Button26, Button27, Button28, Button29, Button30, Button31
```

It is also possible to bind the analog sticks to events:
```
LeftStickLeft, LeftStickRight, LeftStickDown, LeftStickUp, RightStickLeft, RightStickRight, RightStickDown, RightStickUp
```

All key/button names are CASE SENSITIVE!

## Multiple systems

Use **Project → Add System** to load a cartridge or duplicate the selected
system, up to four screens. Use `Tab` to switch screens with the default
keyboard map. To link LSDj systems, turn on **Game Link** on each one.

### Audio routing

This Mac Audio Unit mixes all screens to a single stereo output. Use separate
plug-in tracks if you want independent faders or effects.

### MIDI routing

Choose **Project → MIDI Routing** to control which screens respond to your notes.

- **All Channels to All Systems** sends the same notes to every screen by
  default. Two copies of mGB can play the same part together. This mode also
  lets you reach mGB poly mode on channel 5.
- **Four Channels Per System** maps channels 1–4 to the first screen, 5–8 to
  the second, and so on. Each screen receives its group as channels 1–4.
  For example, use channel 7 to play the second mGB wave channel.
- **One Channel Per System** maps channels 1–4 to screens 1–4 respectively.
  Each screen receives its own notes on channel 1.

### Multi LSDj Setup
For LSDj versions lower than v6.1.0, one instance of LSDj needs to be set to `MASTER` and the others need to be set to `SLAVE`.  Versions v6.1.0 and above no longer have these modes, but have a singular `LSDJ` mode, where the instance that initiates playing automatically becomes the master.  It appears there may be additional overhead to this new mode that may make things go slightly out of sync - so it is recommended that if you want perfect sync between more than one instance of LSDj that you use one of the MIDI sync modes.  This will sync both instances to your DAW, rather than to each other.

## LSDj Integration
When LSDj is detected, additional options are added to the context menus.
### Sync Modes
- **Off**: No sync with your DAW at all.  If you hit play in LSDj it will play regardless of what else is happening.

- **MIDI Sync**:
  * Receives MIDI clock from your DAW when the transport is running.
  * If you hit play in LSDj, it will not play until you hit play in your DAW. LSDj should be set to "MIDI" mode on the project page.
  * In this mode LSDj knows nothing about the song position in your DAW, all it knows is that it is receiving a MIDI clock, and that it should play.

- **MIDI Sync (Arduinoboy Variation)**:
  * Receives MIDI clock from your DAW, but only plays once a C-2 note is received.
  * Additional Arduinoboy options are emulated, full list can be found [here](https://github.com/trash80/Arduinoboy/#mode-1---lsdj-as-midi-slave-sync).

- **MIDI Map**:
  * Receives MIDI clock from your DAW, and plays the row number relative to MIDI notes that you send it.  C-0 is row 0, C#-0 is row 1, etc.
  * Notes sent on channel 2 map to rows 128 and above.  Other channels are ignored.
  * Rows are stopped when note offs are received, or when you hit stop in your DAW.
  * Requires the Arduinboy build of LSDj.

- **Auto Play**:
  * When this option is enabled, RetroPlug will simulate a press of the start button whenever the transport in your DAW is started or stopped.
  * Works in combination with the other sync modes.
  * This option is pretty dumb (it doesnt know if LSDj is playing or not), so it's possible to make it think it is in the wrong state if you manually press `Start`.  If this happens just press `Start` again.

### .sav Manipulation
Thanks to the liblsdj library you are able to list, export, import, load, and delete tracks contained in your LSDj save.  The `LSDj -> Songs` context menu contains these features.  Additionally, dragging a `.lsdsng` file on to the window will add the song to your `.sav` file and load it immediately (if the `.sav` has space to contain the song).

### Kit Patching
Kits can be patched, deleted, and exported using the `LSDj -> Kits` menu.
* Kits can be imported from `.kit` files, or imported from a previously patched LSDj ROM.
* To import kits to the next available slot, use the `LSDj -> Kits -> Import...` menu item.  If a kit is already in the ROM it will not be imported.  This allows you to import all kits from a ROM that the current ROM does not have without creating duplicates.
* To patch a specific kit slot, or to replace an existing kit, choose the kit/slot you want to replace in the context menu, and choose `Load...` or `Replace...` respectively.
* Importing kits to a fresh slot requires a reset (this will be done automatically, no song data will be lost).  Replacing existing kits does not require a reset, and can be done in realtime **while the kit you are patching is currently playing**!
* The patched rom is saved in to your DAWs project file when you hit save, or alternatively in to a `.rplg` file when you save the project to disk.

The ROM that you loaded from disk isn't actually modified.  To save the patched ROM out to disk for use on harware or other emulators, using the `LSDj -> Export ROM...` menu option.

### Updating LSDj
Updating to a new verison of LSDj can be quite cumbersome when your ROM is patched with custom samples, though RetroPlug tries to help make this easy by offering a way of swapping out a ROM and keeping custom samples patched.  To do this, use the `LSDj -> Upgrade To...` menu item and select the new LSDj ROM.  Please note that this doesn't upgrade the sav data for your songs, so you will still need to be aware that different LSDj versions may make your songs sound completely different!

## Roadmap
- v1.0.0
    - Mac build
    - 32bit builds
    - Outputs from individual audio channels
    - Move the emulator instance to a different thread (currently runs in the audio thread)
    - Web build
- v2.0.0
    - Additional emulators.  Support for C64, GBA and Megadrive/Genesis is being explored.

## Dependencies
- [SameBoy](https://github.com/LIJI32/SameBoy) - The emulator itself
- [iPlug2](https://github.com/iPlug2/iPlug2) - Audio plugin framework
- [libsdj](https://github.com/stijnfrishert/liblsdj) - Adds the functionality to manipulate LSDj save files
- [gainput](https://github.com/jkuhlmann/gainput) - Gamepad input
- [minizip](https://github.com/zlib-ng/minizip-ng) - Zip compression for project files (containing roms, savs, states, etc)
- [lua 5.3](http://www.lua.org/) - Lua scripting language
- [sol](https://github.com/ThePhD/sol2) - C++ Lua API wrapper
- [spdlog](https://github.com/gabime/spdlog) - C++ logging library

## Building
### Windows
Prerequisites
- Visual Studio 2019
- Clang compiler for Visual Studio (clang-cl).  This can be installed with the Visual Studio Installer.
- [Rednex Game Boy Development System](https://github.com/gbdev/rgbds).  Must be available via your systems PATH variable.
- [Premake 5](https://premake.github.io/).  Must be available via your systems PATH variable.
- To build the VST2 target, you need to acquire the VST2 SDK.  `aeffect.h` and `affectx.h` need to be copied in to `thirdparty/iPlug2/Dependencies/IPlug/VST2_SDK/`

All other dependencies are included in the repository.  Run `configure.bat`, this will write a project to `build/vs2019/RetroPlug.sln`.  Open and build.

### Mac
Builds an arm64 (Apple Silicon) Audio Unit. Full Xcode is **not** required — the
Command Line Tools are enough.

Prerequisites
- Xcode Command Line Tools (`xcode-select --install`)
- Python 3 and [RGBDS](https://github.com/gbdev/rgbds) (tested with 1.0.4) for the first build. The script builds SameBoy’s replacement boot ROMs from the included sources.
- The bundled `./premake5-mac` supplies Premake. It runs under Rosetta on Apple Silicon.

To build and test an uninstalled copy on Apple Silicon, run

```sh
bash scripts/build_au_clt.sh Release
python3 tests/run_mgb_tests.py /path/to/mGB.gb --editor --leaks --bundle build/au-clt-release/RetroPlugMac.component
bash tests/run_mac_checks.sh /path/to/mGB.gb release_x64
```

The release bundle stays in `build/au-clt-release`. For a debug build, omit
`Release`, the `--bundle` argument and its path, and `release_x64`. Debug builds
use `build/au-clt`. Both test runners isolate the plug-in’s settings. They
exercise stereo playback, note timing, project recall, routing and editor
actions. The offscreen editor tests check both keyboard profiles and mouse
edits against the cartridge's displayed values. Omit `--editor` on a
machine without a GUI session. The optional
`--leaks` check uses the macOS leaks utility to check repeated opens and
closes, including sessions closed before playback. The last command
also requires Lua 5.3 or newer. Premake calls the configuration `x64` even
though these scripts build native arm64 code.

If you have built the companion Wave64 cartridge, you can make an offline
listening page with the local Audio Unit and its matching generated wave table.

```sh
python3 -B tests/make_wave64_preview.py /path/to/mGB.gb /path/to/nibbles.txt
```

Open `build/Auditions/Wave64.html` in a browser. The page plays recordings of
all 64 shapes and two CC2 sweeps. It works without an internet connection.
Use `--model dmgB` for the original Game Boy. The preview script explicitly
selects the original attack unless you pass `--soften` for the plug-in's
default sound. Use `--out` to keep separate previews.

When testing an older component by hand, run the host with
`CFFIXED_USER_HOME` set to an absolute temporary directory. Older debug
versions can overwrite keyboard maps and settings at launch.

Installation is optional. Back up your current component and close your audio
hosts first. This command replaces the current user copy and refreshes the AU
registry. Use only one installed copy of the instrument.

```sh
bash scripts/package_au.sh Release "$HOME/Library/Audio/Plug-Ins/Components" \
  "$PWD/build/gmake2/bin/x64/Release"
auval -v aumu 2wvF Tmtt
```

## Troubleshooting
Please refrain from asking usage questions in GitHub issues, and use them purely for bugs and feature requests.  If you need help, the official support chat for this plugin is on the PSG Cabal discord channel: https://discord.gg/V3GyA5dtqB

### FAQ

**Q**: HALP! The keyboard does not work ;(

**A**: All hosts are different, and some have restrictions on routing keyboard input in to VST instruments.  First, click the center of the window to try and force the host to give focus to the correct control.  If that doesn't work, make sure your host is allowing the plugin to receive keyboard input (Renoise has an "Enable keyboard" option, etc).  If it still doesn't work, try editing default keyboard mapping in `default.lua` (written to `C:\Users\USERNAME\AppData\Roaming\RetroPlug\input` on first run).  There are some quirks with certain DAWs...
- **Reaper** does not send the ctrl key to VST's, so you'll need to remap that to something different.

If you find you have issues with a particular DAW, please feel free to submit a bug report.

**Q**: OMG!  LSDj does not start when I hit play in my DAW :o

**A**: Make sure you have the correct sync mode selected in both LSDj, and in the context menu!

## Donations
If you'd like to support development of RetroPlug, donations of any amount are appreciated!
[![Donate](https://www.paypalobjects.com/en_AU/i/btn/btn_donate_SM.gif)](https://www.paypal.com/cgi-bin/webscr?cmd=_donations&business=TJTBWD3P7S7PG&currency_code=AUD&source=url)

## License
MIT
