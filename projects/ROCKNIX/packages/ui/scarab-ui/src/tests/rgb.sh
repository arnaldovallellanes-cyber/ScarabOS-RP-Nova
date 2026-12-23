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
