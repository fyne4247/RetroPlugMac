#!/bin/bash
# Build arm64 AUv2 using Apple's Command Line Tools; full Xcode is optional.
# Usage: bash scripts/build_au_clt.sh [Debug|Release]. Installation is separate.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
# Without an explicit target the final bundle link requires the build
# machine's current macOS version, regardless of the object file flags.
export MACOSX_DEPLOYMENT_TARGET=11.0
case "${1:-Debug}" in
  Debug)   variant=Debug;   make_config=debug_x64;   staging=build/au-clt ;;
  Release) variant=Release; make_config=release_x64; staging=build/au-clt-release ;;
  *) echo "usage: $0 [Debug|Release]" >&2; exit 2 ;;
esac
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
if [[ "$variant" == Release ]]; then
  build_project lua "config=$make_config"
fi
for project in SameBoy liblsdj minizip simplefilewatcher gainput; do
  build_project "$project" "config=$make_config"
done
# The scripts are ready. Avoid regenerating them in parallel with compilation.
build_project RetroPlug "config=$make_config" PREBUILDCMDS=

# Premake's Make backend otherwise links SharedLib as a dylib. AUv2 needs an
# mh_bundle, and its Xcode-specific automatic install hook must be suppressed.
frameworks=(AudioToolbox AudioUnit CoreAudio CoreMIDI CoreAudioKit AppKit Cocoa
  Carbon CoreFoundation CoreData Foundation CoreServices Metal MetalKit
  QuartzCore OpenGL IOKit Security)
link_flags="-bundle -arch arm64 -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET"
for framework in "${frameworks[@]}"; do
  link_flags+=" -framework $framework"
done
make -C build/gmake2 -f RetroPlugMac-auv2.make -j3 \
  CC='clang -arch arm64' CXX='clang++ -arch arm64' \
  "config=$make_config" "ALL_LDFLAGS=$link_flags" POSTBUILDCMDS=

bash scripts/package_au.sh "$variant" "$ROOT/$staging" "$ROOT/build/gmake2/bin/x64/$variant"
