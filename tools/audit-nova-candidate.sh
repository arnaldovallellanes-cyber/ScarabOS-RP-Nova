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
# Inspect the shipped device support, independent of mocks in the SDL tests.
curl -fsSL "https://api.github.com/repos/$GITHUB_REPOSITORY/releases/latest" | jq -r '.tag_name, .assets[].name' || true
find root/usr -iname '*ledcontrol*' -o -iname '*batteryled*' -o -name '*rpnova*.dtb'
find root/usr -type f \( -name 'analog_sticks_ledcontrol' -o -name '500-enable-led' -o -name '*batteryled*' \) -print0 | while IFS= read -r -d '' script; do
  case "$script" in
    *Nova*|*SM8550*|root/usr/bin/*|root/usr/lib/systemd/*)
      echo "Device script $script"
      if grep -Iq . "$script"; then head -n 120 "$script"; fi ;;
  esac
done
dtb=$(find root/usr -name '*rpnova*.dtb' -print -quit)
if [[ -n "$dtb" ]]; then
  strings "$dtb" | grep -Ei 'led|rgb|stick|pwm|nova|retroid' | head -100 || true
fi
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
cmp fake/post-sysroot.sh "$tools/scarab-post-sysroot.sh"
qemu-aarch64 root/usr/bin/scarab-splash --test root/usr/share/scarab/scarab-splash.png > frame.raw
test "$(stat -c %s frame.raw)" = 4915200
echo "Boot artwork hook passed in isolated fixture"
# Execute the packaged release parser with an offline fixture. No networking,
# installation, writing to the device or pretending this is a published tag.
python3 - "$archive" <<'PY'
import json, os, subprocess, sys
from pathlib import Path
from datetime import datetime, timedelta

archive = Path(sys.argv[1])
tag = Path("root/etc/scarab-release").read_text().split('"')[1]
stamp = tag[1:9]
older = (datetime.strptime(stamp, "%Y%m%d") - timedelta(days=1)).strftime("%Y%m%d")
image = archive.stem + ".img.gz"
assets = [{"name": f, "size": 1} for f in (image, image+".sha256", archive.name, archive.name+".sha256")]
parser = Path("root/usr/bin/scarab-hwctl").read_text().split("<<'PYEOF'\n")[-1].split("\nPYEOF")[0]
for current, files, expected in [(older, assets, "AVAILABLE=1"), (tag, assets, "AVAILABLE=0"),
                                 (older, assets[2:], "STATUS=NO_COMPATIBLE_IMAGE")]:
    reply = json.dumps({"tag_name": tag, "assets": files})
    lines = subprocess.check_output([sys.executable, "-", current], input=parser,
                                    env=dict(os.environ, SCARAB_JSON=reply), text=True).splitlines()
    if expected not in lines:
        raise SystemExit(lines)
    print("Offline release check", current, expected)
PY
# Read embedded initramfs strings without executing kernel code or extracting paths.
python3 - <<'PY'
import lzma, re, subprocess, zlib
from pathlib import Path

kernel = Path("target/KERNEL").read_bytes()
limit = 64 * 1024**2
def streams():
    yield kernel
    for sig in (b"\x1f\x8b\x08", b"\xfd7zXZ\x00", b"\x28\xb5\x2f\xfd", b"\x02\x21\x4c\x18"):
        for m in re.finditer(re.escape(sig), kernel):
            data = memoryview(kernel)[m.start():]
            try:
                if sig[0] == 31:
                    yield zlib.decompressobj(31).decompress(data, limit)
                elif sig[0] == 253:
                    yield lzma.LZMADecompressor(memlimit=limit).decompress(data, limit)
                else:
                    exe = "zstd" if sig[0] == 40 else "lz4"
                    with Path("target/KERNEL").open("rb") as src:
                        src.seek(m.start())
                        with subprocess.Popen([exe, "-dc"], stdin=src, stdout=subprocess.PIPE,
                                              stderr=subprocess.DEVNULL) as proc:
                            result = proc.stdout.read(limit)
                            proc.kill()
                            yield result
            except (OSError, zlib.error, lzma.LZMAError):
                continue

for blob in streams():
    if b"070701" not in blob or b"UPDATE_TAR=" not in blob:
        continue
    if b". /flash/post-sysroot.sh" not in blob or b"load_splash()" not in blob:
        raise SystemExit("Missing project boot hook")
    print("Found embedded updater and post-sysroot splash hook")
    for line in re.findall(rb"[\x20-\x7e]{5,240}", blob):
        if any(token in line for token in [b"oemsplash", b"rocknix-splash", b"grep ROCKNIX",
                                           b"UPDATE_KERNEL=", b"UPDATE_SYSTEM=", b"*/target",
                                           b"splash.png", b"/flash/splash", b"updateabl"]):
            print("boot:", line.decode())
    break
else:
    raise SystemExit("No readable embedded updater found")
PY
# Use the actual ARM64 dynamic linker in SYSTEM. Never mount a block device.
loader=$(find "$tmp/root" -type f -name 'ld-linux-aarch64.so.1' | head -1)
test -n "$loader"
qemu-aarch64 -L "$tmp/root" "$loader" --library-path "$tmp/root/usr/lib:$tmp/root/lib" --list "$tmp/root/usr/bin/scarab-ui" | tee deps.txt
grep -q 'libSDL2' deps.txt
if grep -q 'not found' deps.txt; then exit 1; fi
echo "Verified $name with its bundled runtime."
