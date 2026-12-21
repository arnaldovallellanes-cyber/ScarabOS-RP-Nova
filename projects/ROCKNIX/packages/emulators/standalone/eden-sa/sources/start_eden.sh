#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# ScarabOS Eden (Nintendo Switch) Launcher tuned for Retroid Pocket Nova (SM8550 / Adreno 740)

. /etc/profile

ROM="$1"
EDEN_DATA="/storage/.local/share/eden"
EDEN_CFG="/storage/.config/eden"
KEYS_SRC="/storage/roms/bios/switch"

mkdir -p "${EDEN_DATA}/keys" "${EDEN_DATA}/nand" "${EDEN_DATA}/load" "${EDEN_CFG}"

# Auto-link user prod.keys / title.keys from /storage/roms/bios/switch if present
if [ -d "${KEYS_SRC}" ]; then
  for kf in prod.keys title.keys; do
    if [ -f "${KEYS_SRC}/${kf}" ] && [ ! -e "${EDEN_DATA}/keys/${kf}" ]; then
      ln -sf "${KEYS_SRC}/${kf}" "${EDEN_DATA}/keys/${kf}"
    fi
  done
fi

# Optimal Adreno 740 Turnip Vulkan environment for SM8550
export XDG_DATA_HOME="/storage/.local/share"
export XDG_CONFIG_HOME="/storage/.config"
export QT_QPA_PLATFORM="wayland;xcb"
export SDL_VIDEODRIVER="wayland"
export VK_ICD_FILENAMES="/usr/share/vulkan/icd.d/freedreno_icd.aarch64.json"
export TU_DEBUG="noconform"

# Prefer native compiled binary, fallback to user-supplied AppImage in /storage/roms/bios/switch
if [ -x /usr/bin/eden ]; then
  exec /usr/bin/eden -f -g "${ROM}"
elif [ -x /usr/bin/eden-cli ]; then
  exec /usr/bin/eden-cli -f -g "${ROM}"
elif [ -x /storage/applications/eden.AppImage ]; then
  exec /storage/applications/eden.AppImage --appimage-extract-and-run -f -g "${ROM}"
elif [ -x "${KEYS_SRC}/eden.AppImage" ]; then
  exec "${KEYS_SRC}/eden.AppImage" --appimage-extract-and-run -f -g "${ROM}"
else
  echo "Eden binary not found. Place eden.AppImage in /storage/applications/ or rebuild ScarabOS from source." >&2
  exit 1
fi
