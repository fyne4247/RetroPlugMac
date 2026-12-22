"""Offline regression checks for RetroPlugMac. Requires a local mGB ROM."""

import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]


def project(rom, soften):
    return {
        "projectVersion": "1.0.0",
        "retroPlugVersion": "0.3.4",
        "settings": {"saveType": "state", "audioRouting": "stereoMixDown", "zoom": 2,
                     "midiRouting": "sendToAll", "layout": "auto", "includeRom": True},
        "systems": [{
            "systemType": "sameBoy", "romPath": str(rom), "sramPath": "",
            "sameBoy": {"model": "auto", "gameLink": False, "skipBootRom": True},
            "input": {"key": "default.lua", "pad": "default.lua"},
            "uiComponents": {} if soften is None else {"softenMgbNotes": soften},
            "audioComponents": {},
        }],
    }


def mixed_project(work, rom):
    # Same playable bytes, different title. Misrouting a note to the first
    # (non-mGB) system will produce sound and fail the test.
    data = bytearray(rom.read_bytes())
    data[0x134:0x137] = b"TST"
    data[0x14D] = -sum(b + 1 for b in data[0x134:0x14D]) & 255
    data[0x14E:0x150] = ((sum(data[:0x14E]) + sum(data[0x150:])) & 65535).to_bytes(2, "big")
    other = work / "other.gb"
    other.write_bytes(data)
    mixed = project(other, False)
    mixed["systems"].extend(project(rom, False)["systems"])
    mixed["settings"]["midiRouting"] = "fourChannelsPerInstance"
    path = work / "mixed.json"
    path.write_text(json.dumps(mixed))
    return path


def check_legacy_resume(work, bundle):
    # Old mGB projects often requested SRAM but used the machine state
    # because their 1.sav entries were empty. Saving again must not turn a
    # running patch into a cold boot now that there is real RAM in the zip.
    legacy = work / "old-empty-ram.zip"
    with zipfile.ZipFile(work / "legacy.zip") as original, zipfile.ZipFile(legacy, "w") as dest:
        for name in original.namelist():
            data = original.read(name)
            if name == "project.lua":
                assert b'saveType = "state"' in data
                data = data.replace(b'saveType = "state"', b'saveType = "sram"')
            dest.writestr(name, b"" if name == "1.sav" else data)
    saved = work / "resumed.zip"
    run(work / "AuStateSmokeTest", legacy, saved, bundle)
    with zipfile.ZipFile(saved) as archive:
        if b"resumeMgbSnapshot = true" not in archive.read("project.lua"):
            raise SystemExit("old snapshot fallback will be forgotten on the next load")
        if len(archive.read("1.sav")) != 32768:
            raise SystemExit("legacy project was not upgraded with full cartridge RAM")
    print("PASS: legacy mGB project resumes immediately after saving again")


def check_cartridge_ram(work, bundle, rom):
    # mGB uses an MBC1 with 32 KiB of RAM and no battery. A zero-length
    # battery save loses every in-cartridge preset.
    marker = b"mGB-preset-check"
    sidecar = work / "preset.sav"
    sidecar.write_bytes(b"\xff" * (32768 - len(marker)) + marker)
    seed = project(rom, False)
    seed["systems"][0]["sramPath"] = str(sidecar)
    source = work / "preset.json"
    source.write_text(json.dumps(seed))
    for label in ("first", "reopened"):
        saved = work / f"{label}.zip"
        run(work / "AuStateSmokeTest", source, saved, bundle)
        with zipfile.ZipFile(saved) as archive:
            ram = archive.read("1.sav")
            if len(ram) != 32768 or not ram.endswith(marker):
                raise SystemExit(f"{label} mGB cartridge save lost data ({len(ram)} bytes)")
            if label == "first":
                # Remove both alternate data sources. Only embedded SRAM
                # can supply the marker when the second process reopens it.
                sidecar.rename(work / "unavailable.sav")
                source = work / "only-ram.zip"
                with zipfile.ZipFile(source, "w") as copy:
                    for name in ("project.lua", "1.gb", "1.sav"):
                        copy.writestr(name, archive.read(name))
    print("PASS: mGB restores all 32 KiB of cartridge RAM without a sidecar or snapshot")


def run(*args):
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120)
    if result.returncode:
        raise SystemExit(result.stdout[-3000:] or f"{args[0]} exited {result.returncode}")
    for line in result.stdout.splitlines():
        if line.startswith(("channel=", "restored attack=", "PASS:", "original_peak=")):
            print(line, flush=True)


def check_controls(work, rom, bundle, profile, model="auto"):
    """Check the actual cartridge LCD and sprites in BESS save snapshots."""
    root = work / (profile + "-" + model)
    root.mkdir()
    seed = project(rom, None)
    seed["systems"][0]["sameBoy"]["model"] = model
    seed["systems"][0]["input"]["key"] = profile + ".lua"
    source = root / "keyboard.json"
    source.write_text(json.dumps(seed))
    run(work / "AuViewTest", bundle, source, root, profile)

    def screen(label, on=True):
        with zipfile.ZipFile(root / (label + ".zip")) as archive:
            data = archive.read("1.state")
        # Standard BESS CORE block. Its last seven fields describe memory
        # buffers by size and offset. No cartridge-specific RAM addresses.
        pos, footer = struct.unpack_from("<I4s", data, len(data) - 8)
        if footer != b"BESS":
            raise SystemExit("missing BESS footer")
        while data[pos:pos+4] != b"CORE":
            pos += 8 + struct.unpack_from("<I", data, pos + 4)[0]
        lcd = data[pos + 32 + 0x40]
        if bool(lcd & 0x80) != on:
            raise SystemExit(f"{profile} {label}: wrong screen power")
        vram = struct.unpack_from("<I", data, pos + 172)[0]
        sprites = struct.unpack_from("<I", data, pos + 188)[0]
        base = vram + (0x1c00 if lcd & 8 else 0x1800)
        return data[base:base+1024], data[sprites:sprites+160]

    for label, tile in (("held-a", 45), ("held-s", 47)):
        tiles, _ = screen(label)
        if tiles[6 * 32 + 3] != tile:
            raise SystemExit(f"{profile} {label}: mod wheel stopped updating the pulse display")
    screen("shift")
    for label, bend, row in (("drag", 5, 4), ("quick", 3, 4), ("moved", 3, 5)):
        tiles, sprites = screen(label)
        if tiles[9 * 32 + 11:9 * 32 + 13] != bytes([1, bend + 1]):
            raise SystemExit(f"{profile} {label}: wrong WAV pitch bend value")
        if sprites[29 * 4:29 * 4 + 2] != bytes([57 + 8 * row, 88]):
            raise SystemExit(f"{profile} {label}: misplaced or stuck cursor")
    if profile == "logic":
        screen("off", on=False)
        screen("awake")
        print("PASS: deliberate mGB screen off and click to wake")
    for label, pair in (("pan-left", (22, 37)), ("pan-both", (22, 28))):
        tiles, _ = screen(label)
        if tiles[11 * 32 + 11:11 * 32 + 13] != bytes(pair):
            raise SystemExit(f"{profile} {label}: wrong pan setting")
    before, _ = screen("wave-midi")
    after, _ = screen("wave-manual")
    start = 6 * 32 + 11
    # CC1=96 then one step down. Stock mGB draws a shape icon, Wave64
    # shows the hexadecimal slot number changing from 30 to 2F.
    changes = {(bytes([48, 5]), bytes([48, 4])), (bytes([4, 1]), bytes([3, 16]))}
    if (before[start:start+2], after[start:start+2]) not in changes:
        raise SystemExit(f"{profile}: manual editing failed after a MIDI wave selection")
    print(f"PASS: {model} {profile} keyboard, A/S during MIDI, Shift, mouse editing, quick taps and focus loss")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--bundle", type=Path, default=ROOT / "build/au-clt/RetroPlugMac.component")
    parser.add_argument("--editor", action="store_true", help="also open the Cocoa editor offscreen (requires a Mac GUI session)")
    parser.add_argument("--leaks", action="store_true", help="check 35 instance lifetimes with macOS leaks")
    args = parser.parse_args()
    rom, bundle = args.rom.resolve(), args.bundle.resolve()
    if not rom.is_file() or rom.read_bytes()[0x134:0x137] != b"MGB":
        parser.error("supply a local mGB cartridge with an MGB title")
    if not (bundle / "Contents/MacOS/RetroPlugMac").is_file():
        parser.error("build the local AU first, or pass --bundle")
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        # Foundation resolves Application Support through the process home.
        # Keep even old Debug builds away from installed maps and session logs.
        home = work / "test-home"
        home.mkdir()
        os.environ["CFFIXED_USER_HOME"] = str(home)
        settings = home / "Library/Application Support/RetroPlug/0.3"
        for name in ("AuMgbTest", "AuStateSmokeTest"):
            run("clang++", "-std=c++17", "-O2", ROOT / "tests" / (name + ".cpp"),
                "-framework", "AudioToolbox", "-framework", "CoreFoundation", "-o", work / name)
        normal, soft, legacy = work / "original.json", work / "soft.json", work / "legacy.json"
        for path, setting in [(normal, False), (soft, True), (legacy, None)]:
            path.write_text(json.dumps(project(rom, setting)))
            saved = path.with_suffix(".zip")
            run(work / "AuStateSmokeTest", path, saved, bundle)
            with zipfile.ZipFile(saved) as archive:
                data = archive.read("project.lua")
                expected = b"false" if setting is False else b"true"
                if b"softenMgbNotes = " + expected not in data:
                    raise SystemExit("wrong soft note setting in saved state")
                if archive.read("1.gb") != rom.read_bytes():
                    raise SystemExit("saved project cartridge differs")
        custom = {}
        for item in ("config.lua", "input/logic.lua"):
            path = settings / item
            custom[path] = path.read_bytes() + b"\n-- simulated user settings\n"
            path.write_bytes(custom[path])
        log = settings / "log.txt"
        log.write_bytes(b"earlier session\n")
        check_legacy_resume(work, bundle)
        check_cartridge_ram(work, bundle, rom)
        mixed = mixed_project(work, rom)
        for rate, block in [(44100, 128), (48000, 512), (96000, 257)]:
            run(work / "AuMgbTest", bundle, normal, legacy, str(rate), str(block), mixed)
        fast = work / "fast.json"
        for model in ("dmgB", "cgbC", "cgbE", "agb"):
            quick = project(rom, True)
            quick["systems"][0]["sameBoy"]["model"] = model
            fast.write_text(json.dumps(quick))
            run(work / "AuMgbTest", bundle, "--fast-boot", fast)
            print(f"PASS: {model} fast startup without chime, first note and release")
        if args.leaks:
            host = work / "AuLifetimeTest"
            run("clang++", "-std=c++17", "-O2", ROOT / "tests/AuLifetimeTest.mm",
                "-framework", "Foundation", "-framework", "AudioToolbox", "-o", host)
            result = subprocess.run(["leaks", "-quiet", "-atExit", "--", host, bundle, normal],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if (result.returncode or "PASS: 35 plug-in lifetimes" not in result.stdout
                    or ": 0 leaks for 0 total leaked bytes" not in result.stdout):
                raise SystemExit(result.stdout[-3500:] or "macOS leaks did not verify shutdown")
            print("PASS: 35 AU lifetimes with no reported leaks or file descriptor growth")
        if args.editor:
            run("clang++", "-std=c++17", "-fobjc-arc", ROOT / "tests/AuViewTest.mm",
                "-framework", "Cocoa", "-framework", "AudioToolbox", "-framework", "CoreFoundation",
                "-o", work / "AuViewTest")
            for profile in ("default", "logic"):
                check_controls(work, rom, bundle, profile)
            check_controls(work, rom, bundle, "logic", "dmgB")
        if any(path.read_bytes() != expected for path, expected in custom.items()):
            raise SystemExit("startup overwrote a user configuration or input map")
        if not log.read_bytes().startswith(b"earlier session\n"):
            raise SystemExit("startup discarded an existing plug-in log")
        print("PASS: existing configuration, keyboard map and log preserved")


if __name__ == "__main__":
    main()
