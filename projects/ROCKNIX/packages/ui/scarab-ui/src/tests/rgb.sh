#!/usr/bin/env bash
# Use the production functions but never touch real hardware or configuration.
set -eu
cd "$(dirname "$0")"
CFG_DIR=$(mktemp -d)
RGB_DAEMON_PID="$CFG_DIR/daemon"
trap 'stop_rgb_daemon; rm -rf "$CFG_DIR"' EXIT
source <(sed -n '/^stop_rgb_daemon() {/,/^net_status() {/p' ../../sources/scarab-hwctl | sed '$d')
systemctl() { :; }
set_rocknix_led_mode() { :; }
RGB_CLASS="$CFG_DIR/leds"
RGB_PLATFORM="$CFG_DIR/devices"
for side in l r; do
  for n in 1 2 3 4; do
    dir="$RGB_CLASS/rgb:$side$n"
    mkdir -p "$dir"
    touch "$dir"/{brightness,multi_intensity}
    echo 255 > "$dir/max_brightness"
    echo 'blue green red' > "$dir/multi_index"
  done
done
echo "red green blue" > "$RGB_CLASS/rgb:r2/multi_index"
echo 100 > "$RGB_CLASS/rgb:l3/max_brightness"
set_rgb static 180 0 0 255 255 0 0
grep -qx '0 0 255' "$RGB_CLASS/rgb:l1/multi_intensity"
grep -qx '255 0 0' "$RGB_CLASS/rgb:r1/multi_intensity"
grep -qx '0 0 255' "$RGB_CLASS/rgb:r2/multi_intensity"
grep -qx 71 "$RGB_CLASS/rgb:l3/brightness"
rm "$RGB_CLASS/rgb:r4/brightness"
for effect in static neon breathing rainbow; do
  if set_rgb "$effect" 151; then exit 1; fi
done
grep -qx 180 "$RGB_CLASS/rgb:l1/brightness"
grep -q 'inaccessible' "$CFG_DIR/rgb.log"
mv "$RGB_CLASS" "$CFG_DIR/grouped"
for side in l r; do
  for n in 1 2 3 4; do
    dir="$RGB_PLATFORM/multi-led$side$n/leds/multi:alt"
    mkdir -p "$dir"
    touch "$dir"/{brightness,multi_intensity}
  done
done
apply_raw_rgb 177 10 20 30 100 110 120
grep -qx '120 110 100' "$RGB_PLATFORM/multi-ledl1/leds/multi:alt/multi_intensity"
mv "$RGB_PLATFORM" "$CFG_DIR/old"
for side in l r; do
  for n in 1 2 3 4; do
    for color in r g b; do
      dir="$RGB_CLASS/$side:$color$n"
      mkdir -p "$dir"
      echo 255 > "$dir/max_brightness"
      touch "$dir/brightness"
    done
  done
done
apply_raw_rgb 180 0 0 255 255 0 0
grep -qx 180 "$RGB_CLASS/l:r1/brightness"
grep -qx 0 "$RGB_CLASS/l:b1/brightness"
grep -qx 180 "$RGB_CLASS/r:b4/brightness"
echo 'Nova LED driver fixture passed'
apply_raw_rgb() { echo "$*" >> "$CFG_DIR/writes"; }
neon_frame 151 0.00
neon_frame 151 3.25
neon_frame 151 6.00
neon_frame 151 12.00
diff - "$CFG_DIR/writes" <<'EXPECTED'
151 188 48 255 0 229 255
151 88 144 255 101 132 255
151 0 229 255 188 48 255
151 188 48 255 0 229 255
EXPECTED
set_rgb neon 151 7 8 9 10 11 12
cp "$CFG_DIR/rgb.conf" "$CFG_DIR/first"
restore_rgb
cmp "$CFG_DIR/first" "$CFG_DIR/rgb.conf"
set_rgb off 151 7 8 9 10 11 12
test ! -f "$RGB_DAEMON_PID"
restore_rgb
grep -qx 'RGB_MODE="off"' "$CFG_DIR/rgb.conf"
grep -qx 'RGB_BRIGHTNESS="151"' "$CFG_DIR/rgb.conf"
if set_rgb neon 256; then exit 1; fi
apply_raw_rgb() { return 1; }
if set_rgb neon 150; then exit 1; fi
grep -qx 'RGB_MODE="off"' "$CFG_DIR/rgb.conf"
echo "RGB palette, restore, off and rejected writes passed"
