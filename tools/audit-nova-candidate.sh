#!/usr/bin/env bash
# Non-installing candidate audit. Use only in the disposable CI workspace.
set -euo pipefail
archive=$(realpath "$1")
tools=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$(dirname "$archive")"
sha256sum -c "$archive.sha256"
python3 "$tools/verify-nova-update.py" "$archive" "$(awk 'NR==1{print $1}' "$archive.sha256")" --archive-only
name=$(basename "$archive" .tar)
cd "$tmp"
tar -xf "$archive" --no-same-owner --strip-components=1
md5sum -c target/KERNEL.md5
md5sum -c target/SYSTEM.md5
file target/KERNEL target/SYSTEM
unsquashfs -no-progress -d root target/SYSTEM
grep -Fx 'DISTRO_ARCH="SM8550.aarch64"' root/etc/os-release
grep -Fx 'ID="scarabos"' root/etc/os-release
grep -F 'SCARAB_TAG=' root/etc/scarab-release
for f in scarab-ui scarab-hwctl start_scarab.sh start_es.sh; do test -x "root/usr/bin/$f"; done
grep -F 'exec /usr/bin/start_scarab.sh' root/usr/bin/start_es.sh
grep -F 'scarab-splash.png' root/usr/bin/start_scarab.sh
readelf -h root/usr/bin/scarab-ui | grep AArch64
for png in scarab-logo.png scarab-splash.png; do
  cmp "root/usr/share/scarab/$png" "$tools/../projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/$png"
done
if [[ -f root/usr/share/bootloader/update.sh ]]; then
  echo 'Boot hook in update package:'
  grep -E 'KERNEL|SYSTEM|/flash|BOOT_ROOT|dtb|oemsplash|openabl' root/usr/share/bootloader/update.sh || true
fi
# Use the actual ARM64 dynamic linker in SYSTEM. Never mount a block device.
loader=$(find "$tmp/root" -type f -name 'ld-linux-aarch64.so.1' | head -1)
test -n "$loader"
qemu-aarch64 -L "$tmp/root" "$loader" --library-path "$tmp/root/usr/lib:$tmp/root/lib" --list "$tmp/root/usr/bin/scarab-ui" | tee deps.txt
grep -q 'libSDL2' deps.txt
if grep -q 'not found' deps.txt; then exit 1; fi
echo "Verified $name with its bundled runtime."
