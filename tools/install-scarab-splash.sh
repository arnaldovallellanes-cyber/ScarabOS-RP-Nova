#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Modify only an offline FAT image, never the running machine's /flash.
set -euo pipefail
image=${1:?expected a regular image file}
offset=${2:?expected FAT partition offset in bytes}
splash=${3:?expected Scarab splash PNG}
[[ -f "$image" && "$offset" =~ ^[0-9]+$ && -s "$splash" ]] || exit 2
fat="$image@@$offset"
verify=$(mktemp)
trap 'rm -f "$verify"' EXIT
# The initramfs checks the framebuffer height first, then 1080, then generic.
# Keep a single 4:3 image for the RP Nova. Override stale OEM fallbacks.
names=(oemsplash-960.png oemsplash.png)
for name in oemsplash-1080.png oemsplash-1280.png; do
    if mdir -i "$fat" "::$name" >/dev/null 2>&1; then names+=("$name"); fi
done
for name in "${names[@]}"; do
    mcopy -o -i "$fat" "$splash" "::$name"
    mcopy -o -i "$fat" "::$name" "$verify"
    cmp "$splash" "$verify"
    echo "Verified early boot artwork: $name"
done
