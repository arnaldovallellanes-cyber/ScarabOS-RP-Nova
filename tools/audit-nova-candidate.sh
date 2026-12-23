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
hook=root/usr/share/bootloader/update.sh
cmp "$hook" "$tools/scarab-boot-art.sh"
mkdir -p fake/loader/entries fake/openabl mocks
printf 'title ROCKNIX\nlinux /KERNEL\noptions boot=LABEL=ROCKNIX quiet\n' > fake/loader/entries/rocknix.conf
echo unchanged > fake/openabl/marker
printf '#!/bin/sh\necho "$@" >> mounts\n' > mocks/mount
chmod +x mocks/mount
PATH="$tmp/mocks:$PATH" BOOT_ROOT="$tmp/fake" SYSTEM_ROOT="$tmp/root" sh "$hook"
cmp mounts <(printf '%s\n' "-o remount,rw $tmp/fake" "-o remount,ro $tmp/fake")
for n in oemsplash-960.png oemsplash.png; do cmp "fake/$n" root/usr/share/scarab/scarab-splash.png; done
grep -Fx 'unchanged' fake/openabl/marker
cmp fake/loader/entries/rocknix.conf <(printf 'title      ScarabOS (RP Nova)\nlinux /KERNEL\noptions boot=LABEL=ROCKNIX quiet\n')
echo "Boot artwork hook passed in isolated fixture"
strings target/KERNEL | grep -E 'oemsplash|rocknix-splash|grep ROCKNIX|Unsupported operating system update' || true
# Use the actual ARM64 dynamic linker in SYSTEM. Never mount a block device.
loader=$(find "$tmp/root" -type f -name 'ld-linux-aarch64.so.1' | head -1)
test -n "$loader"
qemu-aarch64 -L "$tmp/root" "$loader" --library-path "$tmp/root/usr/lib:$tmp/root/lib" --list "$tmp/root/usr/bin/scarab-ui" | tee deps.txt
grep -q 'libSDL2' deps.txt
if grep -q 'not found' deps.txt; then exit 1; fi
echo "Verified $name with its bundled runtime."
