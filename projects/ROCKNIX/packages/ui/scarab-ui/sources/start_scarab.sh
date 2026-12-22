#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# ScarabOS Native Wayland Frontend Launcher for Retroid Pocket Nova (SM8550)

CFG_DIR="/storage/.config/scarab"
mkdir -p "${CFG_DIR}"

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/var/run/0-runtime-dir}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-pulseaudio}"
export SDL_GAMECONTROLLER_ALLOW_BACKGROUND_EVENTS=0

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

# Apply ScarabOS wallpaper in Sway so no ROCKNIX backdrop ever flashes
if command -v swaymsg >/dev/null 2>&1 && [ -f /usr/share/scarab/scarab-splash.png ]; then
  swaymsg 'output * bg /usr/share/scarab/scarab-splash.png fill #000000' >/dev/null 2>&1 || true
fi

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

# Restore ScarabOS RGB Stick Lights (defaults to Scarab Neon Purple #9D4EDD)
/usr/bin/scarab-hwctl rgb restore 2>/dev/null || true

# Ensure all 24 modern + retro ROM & BIOS directories exist
/usr/bin/scarab-hwctl roms init-dirs 2>/dev/null || true

# Non-blocking background OTA update check so ScarabOS HUD can alert when a new Release drops
(sleep 8 && /usr/bin/scarab-hwctl update check > /tmp/scarab-update-cache.txt 2>/dev/null) &

# Do NOT override MESA_LOADER_DRIVER_OVERRIDE (SM8550 mainline uses freedreno/msm)
unset MESA_LOADER_DRIVER_OVERRIDE

LOG_FILE="/var/log/scarab-ui.log"
echo "=== Starting ScarabOS UI ($(date)) WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-unset} ===" >> "${LOG_FILE}"

if [ -n "${WAYLAND_DISPLAY:-}" ]; then
  export SDL_VIDEODRIVER="wayland"
  /usr/bin/scarab-ui --roms-dir /storage/roms --state-file "${CFG_DIR}/state.ini" >> "${LOG_FILE}" 2>&1
  RC=$?
  # Only fallback to kmsdrm if Wayland initialization failed immediately
  if [ "${RC}" -ne 0 ]; then
    echo "Wayland launch exited with ${RC}, retrying with kmsdrm..." >> "${LOG_FILE}"
    export SDL_VIDEODRIVER="kmsdrm"
    exec /usr/bin/scarab-ui --roms-dir /storage/roms --state-file "${CFG_DIR}/state.ini" >> "${LOG_FILE}" 2>&1
  fi
  exit "${RC}"
else
  export SDL_VIDEODRIVER="kmsdrm"
  exec /usr/bin/scarab-ui --roms-dir /storage/roms --state-file "${CFG_DIR}/state.ini" >> "${LOG_FILE}" 2>&1
fi
