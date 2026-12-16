#!/bin/bash
# Build arm64 AUv2 using Apple's Command Line Tools; full Xcode is optional.
# Packages locally under build/au-clt. Installation is a separate step.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
python3 scripts/build_bootroms.py
./premake5-mac gmake2

build_project() {
  make -C build/gmake2 -f "$1.make" -j3 CC='clang -arch arm64' CXX='clang++ -arch arm64' "${@:2}"
}

# Premake expands file globs at configuration time. On a clean checkout the
# generated C++ files do not exist until ScriptCompiler has run once.
build_project lua
build_project ScriptCompiler
( cd build/gmake2 && ./bin/x64/Debug/ScriptCompiler ../../src/compiler.config.lua )
./premake5-mac gmake2
for project in SameBoy liblsdj minizip simplefilewatcher gainput; do
  build_project "$project"
done
# The scripts are ready. Avoid regenerating them in parallel with compilation.
build_project RetroPlug PREBUILDCMDS=

# Premake's Make backend otherwise links SharedLib as a dylib. AUv2 needs an
# mh_bundle, and its Xcode-specific automatic install hook must be suppressed.
frameworks=(AudioToolbox AudioUnit CoreAudio CoreMIDI CoreAudioKit AppKit Cocoa
  Carbon CoreFoundation CoreData Foundation CoreServices Metal MetalKit
  QuartzCore OpenGL IOKit Security)
link_flags='-bundle -arch arm64'
for framework in "${frameworks[@]}"; do
  link_flags+=" -framework $framework"
done
make -C build/gmake2 -f RetroPlugMac-auv2.make -j3 \
  CC='clang -arch arm64' CXX='clang++ -arch arm64' \
  "ALL_LDFLAGS=$link_flags" POSTBUILDCMDS=

bash scripts/package_au.sh Debug "$ROOT/build/au-clt" "$ROOT/build/gmake2/bin/x64/Debug"
