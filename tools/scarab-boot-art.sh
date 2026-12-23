#!/bin/sh
# SM8550 same-base updates only. Keep existing kernel options, DTBs and ABL.
set -eu
: "${BOOT_ROOT:?}" "${SYSTEM_ROOT:?}"
entry=$BOOT_ROOT/loader/entries/rocknix.conf
art=$SYSTEM_ROOT/usr/share/scarab/scarab-splash.png
test -s "$art"
test -s "$entry"
grep -q 'boot=LABEL=ROCKNIX' "$entry"
mount -o remount,rw "$BOOT_ROOT"
trap 'mount -o remount,ro "$BOOT_ROOT"' EXIT
hook=$BOOT_ROOT/post-sysroot.sh
if [ ! -e "$hook" ] || grep -qx '# ScarabOS Nova splash v1' "$hook"; then
    cp "$SYSTEM_ROOT/usr/share/scarab/post-sysroot.sh" "$hook.new"
    mv -f "$hook.new" "$hook"
fi
for name in oemsplash-960.png oemsplash.png; do
    cp "$art" "$BOOT_ROOT/$name.new"
    mv -f "$BOOT_ROOT/$name.new" "$BOOT_ROOT/$name"
done
sed 's/^title[[:space:]].*/title      ScarabOS (RP Nova)/' "$entry" > "$entry.new"
test -s "$entry.new"
mv -f "$entry.new" "$entry"
sync
