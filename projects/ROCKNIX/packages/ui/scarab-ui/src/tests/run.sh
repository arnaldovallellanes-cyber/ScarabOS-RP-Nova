#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software
read -ra cflags <<< "$(pkg-config --cflags sdl2)"
read -ra libs <<< "$(pkg-config --libs sdl2)"
cxx=("${CXX:-g++}" -std=c++17 -pthread -Wall -Wextra -Wno-unused-parameter -Isrc -Ithird_party "${cflags[@]}")
objects=()
for name in scanner systems_catalog launcher hw_control renderer; do
    "${cxx[@]}" -c "src/$name.cpp" -o "$build/$name.o"
    objects+=("$build/$name.o")
done
"${cxx[@]}" tests/regression.cpp "${objects[@]}" "${libs[@]}" -o "$build/regression"
"$build/regression"
"${cxx[@]}" -Dmain=scarab_main -c src/main.cpp -o "$build/main.o"
"${cxx[@]}" tests/ui_events.cpp "$build/main.o" "${objects[@]}" "${libs[@]}" -o "$build/events"
timeout 20 "$build/events"
"${cxx[@]}" src/main.cpp "${objects[@]}" "${libs[@]}" -o "$build/ui"
for screen in home gamelist quickmenu network controls updater emulators roms rgb library remap folders; do
    "$build/ui" --demo --roms-dir "$build/roms" --state-file "$build/state" --screen "$screen" --screenshot "$build/$screen.bmp"
    test -s "$build/$screen.bmp"
done
if [[ -f tests/release_check.py ]]; then
    bash -n ../sources/scarab-hwctl
    python3 tests/release_check.py
    bash tests/rgb.sh
fi
