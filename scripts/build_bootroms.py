"""Build missing replacement boot ROM headers from the bundled SameBoy sources."""

from pathlib import Path
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "thirdparty/SameBoy/BootROMs"
OUTPUT = ROOT / "src/generated/bootroms"
SIZES = {"dmg_boot": 256, "dmg_boot_fast": 256, "sgb_boot": 256, "sgb2_boot": 256,
         "agb_boot": 2304, "agb_boot_fast": 2304,
         "cgb_boot": 2304, "cgb_boot_fast": 2304}


def assemble(directory, name, size):
    subprocess.run(["rgbasm", "-o", name + ".o", name + ".asm"], cwd=directory, check=True)
    subprocess.run(["rgblink", "-x", "-o", name + ".bin", name + ".o"], cwd=directory, check=True)
    image = (directory / (name + ".bin")).read_bytes()
    if not 256 <= len(image) <= size:
        raise ValueError(f"Unexpected {name} size {len(image)}")
    # The color boot ROMs include padding up to the end of the mapped area.
    data = image.ljust(size, b"\0")
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i+16]) for i in range(0, size, 16)]
    return (f"// Generated from SameBoy/BootROMs/{name}.asm\n"
            f"static const size_t {name}_len = {size};\n"
            f"static const unsigned char {name}[] = {{\n" + ",\n".join(rows) + "\n};\n")


def main():
    missing = [name for name in SIZES if not (OUTPUT / (name + ".h")).is_file()]
    if not missing:
        return
    if not all(shutil.which(tool) for tool in ("rgbasm", "rgbgfx", "rgblink")):
        raise SystemExit("Missing RGBDS. Install RGBDS (tested with 1.0.4) to build SameBoy boot ROMs.")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        for path in [*SOURCE.glob("*.asm"), SOURCE / "hardware.inc"]:
            # RGBDS 1.0 requires explicit DEF and ldh. Keep vendored sources intact.
            text = re.sub(r"^(\w+\s+(?:EQU|=)\s+)", r"DEF \1", path.read_text(), flags=re.M)
            (work / path.name).write_text(text.replace("ld [c], a", "ldh [c], a"))
        subprocess.run(["clang", "-O2", str(SOURCE / "pb12.c"), "-o", "pb12"], cwd=work, check=True)
        subprocess.run(["rgbgfx", "-Z", "-u", "-c", "embedded", "-o", "logo.2bpp",
                        str(SOURCE / "SameBoyLogo.png")], cwd=work, check=True)
        with (work / "logo.2bpp").open("rb") as src, (work / "SameBoyLogo.pb12").open("wb") as dst:
            subprocess.run(["./pb12"], stdin=src, stdout=dst, cwd=work, check=True)
        headers = {name: assemble(work, name, SIZES[name]) for name in missing}
        OUTPUT.mkdir(parents=True, exist_ok=True)
        for name, text in headers.items():
            (OUTPUT / (name + ".h")).write_text(text)


if __name__ == "__main__":
    main()
