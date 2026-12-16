#!/bin/bash
# Run after building the AU. Never use a live ROM's original save path.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
test -f "${1:-}" || { echo "usage: $0 /path/to/mGB.gb [debug_x64|release_x64]" >&2; exit 1; }
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
export CFFIXED_USER_HOME="$work"
cp "$1" "$work/first.gb"
cp "$1" "$work/other.gb"
cd "$root"
make -s -C build/gmake2 -f RetroPlugMac-auv2.make -f ../../tests/HostChecks.make "config=${2:-debug_x64}" native-checks
build/EditorTests "$root/src/config/0.3" "$work/first.gb" "$work/other.gb" "$work/test.sav"
test "$(stat -f %z "$work/test.sav")" = 32768
lua tests/CartridgeTests.lua
lua tests/MidiRoutingTests.lua
lua tests/ClockTests.lua
