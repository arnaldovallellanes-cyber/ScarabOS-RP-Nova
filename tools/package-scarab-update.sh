#!/usr/bin/env bash
# Build the single-root target/ archive that the RP Nova initramfs extracts.
set -euo pipefail
image=$1 offset=$2 system=$3 out=$4
fat="$image@@$offset"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
name=$(basename "$image" .img)
# The stock SM8550 init checks for ROCKNIX in the incoming filename.
name="${name/#ScarabOS-/ScarabOS-ROCKNIX-}"
target="$stage/$name/target"
mkdir -p "$target"
mdir -i "$fat" ::
mcopy -i "$fat" ::loader/entries/rocknix.conf "$stage/boot.conf"
cat "$stage/boot.conf"
kernel=$(awk 'tolower($1)=="linux" {print $2;exit}' "$stage/boot.conf" | tr -d '\r' | tr '\\' '/')
kernel="${kernel#/}"
if [[ -z "$kernel" ]]; then kernel=KERNEL; fi
[[ "$kernel" =~ ^[a-zA-Z0-9_./-]+$ && "$kernel" != *..* ]]
mcopy -i "$fat" "::$kernel" "$target/KERNEL"
test -s "$target/KERNEL"
mcopy -i "$fat" ::SYSTEM "$target/SYSTEM"
cmp "$target/SYSTEM" "$system"
for asset in scarab-ui scarab-hwctl start_scarab.sh; do
  unsquashfs -cat "$target/SYSTEM" "usr/bin/$asset" > "$stage/$asset"
  test -s "$stage/$asset"
done
file "$stage/scarab-ui" | grep aarch64
bash -n "$stage/scarab-hwctl"
bash -n "$stage/start_scarab.sh"
unsquashfs -cat "$target/SYSTEM" etc/os-release | grep -E '^(DISTRO_ARCH|HW_DEVICE|PRETTY_NAME)='
unsquashfs -cat "$target/SYSTEM" etc/scarab-release
for asset in scarab-logo.png scarab-splash.png; do
  unsquashfs -cat "$target/SYSTEM" "usr/share/scarab/$asset" | cmp - "$(dirname "$system")/../squashfs-root/usr/share/scarab/$asset"
done
(
  cd "$stage/$name"
  for file in KERNEL SYSTEM; do
    md5sum "target/$file" > "target/$file.md5"
  done
  md5sum -c target/*.md5
)
tar --format=ustar --owner=0 --group=0 -C "$stage" -cf "$out/$name.tar" "$name/target"
tar -tvf "$out/$name.tar"
for part in KERNEL SYSTEM KERNEL.md5 SYSTEM.md5; do
  tar -xOf "$out/$name.tar" "$name/target/$part" | cmp - "$target/$part"
done
(cd "$out" && sha256sum "$name.tar" > "$name.tar.sha256")
