#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# ScarabOS Native Wayland Frontend Launcher for Retroid Pocket Nova (SM8550)

CFG_DIR="/storage/.config/scarab"
mkdir -p "${CFG_DIR}"

# Apply saved Retroid Pocket Nova hardware preferences on boot
if [ -f "${CFG_DIR}/power_profile" ]; then
  /usr/bin/scarab-hwctl power "$(cat "${CFG_DIR}/power_profile")" 2>/dev/null || true
else
  /usr/bin/scarab-hwctl power performance 2>/dev/null || true
fi

if [ -f "${CFG_DIR}/refresh_hz" ]; then
  /usr/bin/scarab-hwctl refresh "$(cat "${CFG_DIR}/refresh_hz")" 2>/dev/null || true
else
  /usr/bin/scarab-hwctl refresh 120 2>/dev/null || true
fi

# Ensure modern ROM directories exist including Switch, Wii U, PS3, PS2, 3DS, GC, Wii, Xbox, Ports
for dir in switch wiiu ps3 ps2 gc wii xbox 3ds psvita psp dreamcast saturn n64 nds psx snes gba megadrive nes gbc pcengine arcade neogeo ports; do
  mkdir -p "/storage/roms/${dir}" 2>/dev/null || true
done

export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-wayland}"
export SDL_GAMECONTROLLER_ALLOW_BACKGROUND_EVENTS=0
export MESA_LOADER_DRIVER_OVERRIDE=kgsl
export TU_DEBUG=""

exec /usr/bin/scarab-ui --roms-dir /storage/roms --state-file "${CFG_DIR}/state.ini"
