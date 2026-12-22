#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# ScarabOS Native Wayland Frontend Launcher for Retroid Pocket Nova (SM8550)

# Load full ROCKNIX/ScarabOS environment (preserves MESA_LOADER_DRIVER_OVERRIDE=zink,
# SWAYSOCK, WAYLAND_DISPLAY, QUIRK_DEVICE, PATH, etc.)
if [ -f /etc/profile ]; then
  . /etc/profile
fi

CFG_DIR="/storage/.config/scarab"
mkdir -p "${CFG_DIR}"

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/var/run/0-runtime-dir}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-pulseaudio}"
export SDL_GAMECONTROLLER_ALLOW_BACKGROUND_EVENTS=0
# Ensure SM8550 Adreno 740 uses Zink if not already configured by 095-force_zink
export MESA_LOADER_DRIVER_OVERRIDE="${MESA_LOADER_DRIVER_OVERRIDE:-zink}"

# Wait up to 15 seconds for Sway/Wayland compositor socket to become ready
for _ in $(seq 1 150); do
  for sock in "${XDG_RUNTIME_DIR}"/wayland-*; do
    if [ -S "${sock}" ]; then
      export WAYLAND_DISPLAY="$(basename "${sock}")"
      break 2
    fi
  done
  sleep 0.1
done

export SWAYSOCK="${SWAYSOCK:-${XDG_RUNTIME_DIR}/sway-ipc.0.sock}"

# Apply ScarabOS wallpaper in Sway so no ROCKNIX backdrop ever flashes
if command -v swaymsg >/dev/null 2>&1 && [ -f /usr/share/scarab/scarab-splash.png ]; then
  swaymsg 'output * bg /usr/share/scarab/scarab-splash.png fill #000000' </dev/null >/dev/null 2>&1 || true
fi

# Apply saved Retroid Pocket Nova hardware preferences on boot (non-blocking)
if [ -f "${CFG_DIR}/power_profile" ]; then
  /usr/bin/scarab-hwctl power "$(cat "${CFG_DIR}/power_profile")" </dev/null 2>/dev/null || true
else
  /usr/bin/scarab-hwctl power performance </dev/null 2>/dev/null || true
fi

# Only override panel refresh rate if user explicitly saved one
if [ -f "${CFG_DIR}/refresh_hz" ]; then
  /usr/bin/scarab-hwctl refresh "$(cat "${CFG_DIR}/refresh_hz")" </dev/null 2>/dev/null || true
fi

# Restore ScarabOS RGB Stick Lights (defaults to Scarab Neon Purple #9D4EDD)
# Also re-apply after 3s in case background 098-deviceutils started batteryledstatus
/usr/bin/scarab-hwctl rgb restore </dev/null 2>/dev/null || true
(sleep 3 && /usr/bin/scarab-hwctl rgb restore </dev/null 2>/dev/null || true) &

# Ensure all 24 modern + retro ROM & BIOS directories exist
/usr/bin/scarab-hwctl roms init-dirs </dev/null 2>/dev/null || true

# Non-blocking background OTA update check so ScarabOS HUD can alert when a new Release drops
(sleep 8 && /usr/bin/scarab-hwctl update check </dev/null > /tmp/scarab-update-cache.txt 2>/dev/null) &

LOG_FILE="/var/log/scarab-ui.log"
echo "=== Starting ScarabOS UI ($(date)) WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-unset} MESA=${MESA_LOADER_DRIVER_OVERRIDE:-unset} ===" >> "${LOG_FILE}"

export SDL_VIDEODRIVER="wayland"
/usr/bin/scarab-ui --roms-dir /storage/roms --state-file "${CFG_DIR}/state.ini" >> "${LOG_FILE}" 2>&1
RC=$?

# Safe fallback: if hardware GLES2/Zink ever fails on Wayland, launch via Wayland wl_shm software renderer
if [ "${RC}" -ne 0 ]; then
  echo "Wayland accelerated launch exited with ${RC}, retrying with Wayland software renderer (wl_shm)..." >> "${LOG_FILE}"
  export SDL_RENDER_DRIVER="software"
  exec /usr/bin/scarab-ui --roms-dir /storage/roms --state-file "${CFG_DIR}/state.ini" >> "${LOG_FILE}" 2>&1
fi
exit "${RC}"
