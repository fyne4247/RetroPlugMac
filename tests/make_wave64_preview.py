"""Build a self-contained local listening page from an actual Wave64 AU render."""

import argparse
from array import array
from base64 import b64encode
import cmath
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

from run_mgb_tests import ROOT, project, run


def read_bank(path, rom):
    bank = [[int(value) for value in line.split()] for line in path.read_text().splitlines()]
    if len(bank) != 64 or any(len(row) != 32 or min(row) < 0 or max(row) > 15 for row in bank):
        raise ValueError("Expected 64 rows of 32 decimal nibbles")
    data = bytes(a * 16 + b for row in bank for a, b in zip(row[::2], row[1::2]))
    if data not in rom or bytes(32 + i // 4 for i in range(128)) not in rom:
        raise ValueError("The table or linear CC2 map does not match this cartridge")
    return bank


def pack_sound(source, length):
    stereo = array("f")
    stereo.frombytes(source.read_bytes())
    if len(stereo) != round(length * 44100) * 2 or stereo[::2] != stereo[1::2]:
        raise ValueError(f"Unexpected duration or stereo image for {source.stem}")
    pcm = array("h", (round(value * 32768) for value in stereo[::2]))
    if sys.byteorder != "little":
        pcm.byteswap()
    return pcm.tobytes()


def samples(pcm):
    data = array("h")
    data.frombytes(pcm)
    if sys.byteorder != "little":
        data.byteswap()
    return data


def signature(signal, kernels):
    amplitudes = [abs(sum(x * k for x, k in zip(signal, row))) for row in kernels]
    norm = math.sqrt(sum(v * v for v in amplitudes))
    if not norm:
        raise ValueError("Missing sound in recording")
    return [x / norm for x in amplitudes]


def kernels(size, pitch):
    # Compare harmonic magnitudes independently of the starting phase.
    return [[cmath.exp(2j * math.pi * h * i * pitch) *
             (1 if size == 32 else 0.5 - 0.5 * math.cos(2 * math.pi * i / (size - 1)))
             for i in range(size)] for h in range(1, 16)]


def check_recordings(rows, clips):
    # Count upward crossings of a sine with hysteresis across its steady section.
    sine = samples(clips[16])[4410:30870]
    crossings, below = [], False
    for i, sample in enumerate(sine):
        if sample < -500:
            below = True
        if below and sample > 500:
            crossings.append(i)
            below = False
    if len(crossings) < 2:
        raise ValueError("The sine did not play")
    hz = (len(crossings) - 1) * 44100 / (crossings[-1] - crossings[0])
    if abs(hz - 220) > 1:
        raise ValueError(f"Wrong preview pitch {hz:.2f} Hz")
    ideal = kernels(32, 1 / 32)
    actual = kernels(790, hz / 44100)
    expected = [signature(row, ideal) for row in rows]

    def check(segment, slot):
        observed = signature(segment, actual)
        match = sum(a * b for a, b in zip(observed, expected[slot]))
        if match < 0.95:
            raise ValueError(f"Unexpected sound at slot {slot}, similarity {match:.3f}")

    for slot in range(64):
        check(samples(clips[slot])[9600:10390], slot)
    for seconds, clip in zip((1, 4), clips[64:]):
        data = samples(clip)
        for frame in range(32):
            center = round((0.25 + (4 * frame + 2) * seconds / 127 + 0.004) * 44100)
            check(data[center-395:center+395], 32 + frame)
    print(f"PASS: {hz:.1f} Hz sine, all 64 timbres and all 32 frames of both sweeps")


def write_wav(path, pcm):
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, 44100, 0, "NONE", "PCM"))
        output.writeframes(pcm)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("nibbles", type=Path)
    parser.add_argument("--bundle", type=Path, default=ROOT / "build/au-clt-release/RetroPlugMac.component")
    parser.add_argument("--model", choices=["cgbC", "dmgB"], default="cgbC")
    parser.add_argument("--soften", action="store_true")
    parser.add_argument("--out", type=Path, default=ROOT / "build/Auditions")
    args = parser.parse_args()
    rom = args.rom.resolve()
    rows = read_bank(args.nibbles, rom.read_bytes())
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        home = work / "home"
        home.mkdir()
        os.environ["CFFIXED_USER_HOME"] = str(home)
        seed = project(rom, args.soften)
        seed["systems"][0]["sameBoy"]["model"] = args.model
        config = work / "bank.json"
        config.write_text(json.dumps(seed))
        player = work / "render"
        subprocess.run(["clang++", "-std=c++17", "-O2", ROOT / "tests/AuWavePreview.cpp",
                        "-framework", "AudioToolbox", "-framework", "CoreFoundation", "-o", player],
                       check=True)
        run(player, args.bundle.resolve(), config, work)
        sounds = [pack_sound(work / f"slot-{index}.f32", 1) for index in range(64)]
        for seconds in (1, 4):
            samples = pack_sound(work / f"sweep-{seconds}.f32", seconds + 0.7)
            sounds.append(samples)
        check_recordings(rows, sounds)
        for seconds, clip in zip((1, 4), sounds[64:]):
            write_wav(args.out / f"Vowels - {seconds}s.wav", clip)
        template = (ROOT / "tests/wave64.html").read_text()
        page = (template.replace("__ROWS__", json.dumps(rows, separators=(",", ":")))
                .replace("__CLIPS__", json.dumps([b64encode(x).decode() for x in sounds]))
                .replace("__MODEL__", "CGB-C" if args.model == "cgbC" else "DMG-B")
                .replace("__EDGES__", "Soft edges" if args.soften else "Original edges"))
        (args.out / "Wave64.html").write_text(page)
        print("Wrote", args.out / "Wave64.html")


if __name__ == "__main__":
    main()
