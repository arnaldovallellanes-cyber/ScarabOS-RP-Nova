#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# ScarabOS Retroid Pocket Nova (SM8550) Reproducible Image Builder
# Builds a bootable GPT .img.gz combining ROCKNIX SM8550 Linux 7.x kernel + OpenABL + rpnova DTB
# with Scarab Native Amolith AMOLED 120Hz Frontend, scarab-hwctl, Eden Switch launcher,
# and latest Dec 2026 ARM64 emulators (ARMSX2 v3.0.4+, DuckStation preview, Gopher64 v1.2.6).

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="${WORK_DIR:-/home/antigravity/build-work}"
OUT_DIR="${OUT_DIR:-${REPO_ROOT}/dist}"
DATE_TAG="$(date +%Y%m%d)"
if [[ "${SCARAB_CANDIDATE:-0}" == 1 && "$DATE_TAG" == 20261223 ]]; then
  SCARAB_RELEASE_TAG=${SCARAB_RELEASE_TAG:-v20261223.2-rpnova}
fi
VERSION_STAMP="${SCARAB_RELEASE_TAG:-${DATE_TAG}}"
OUT_IMG_NAME="ScarabOS-SM8550-RPNova.aarch64-${VERSION_STAMP}.img"

BASE_IMG_GZ="${WORK_DIR}/base/ROCKNIX-SM8550.aarch64-20261202.img.gz"
RAW_IMG="${WORK_DIR}/extract/rocknix-base.img"
SQFS_ROOT="${WORK_DIR}/squashfs-root"
EMUS_DIR="${WORK_DIR}/emus"

mkdir -p "${WORK_DIR}/base" "${WORK_DIR}/extract" "${EMUS_DIR}" "${OUT_DIR}"

echo "=== [1/6] Checking base ROCKNIX SM8550 image ==="
if [ ! -f "${BASE_IMG_GZ}" ]; then
  curl -fL "https://github.com/ROCKNIX/distribution/releases/download/20261202/ROCKNIX-SM8550.aarch64-20261202.img.gz" \
    -o "${BASE_IMG_GZ}"
fi
if [ ! -f "${RAW_IMG}" ]; then
  gzip -dc "${BASE_IMG_GZ}" > "${RAW_IMG}"
fi

PART1_OFFSET=16777216
if [ ! -d "${SQFS_ROOT}/usr" ]; then
  echo "=== [2/6] Extracting SYSTEM SquashFS ==="
  mcopy -o -i "${RAW_IMG}@@${PART1_OFFSET}" ::SYSTEM "${WORK_DIR}/extract/SYSTEM"
  rm -rf "${SQFS_ROOT}"
  unsquashfs -no-progress -d "${SQFS_ROOT}" "${WORK_DIR}/extract/SYSTEM"
fi

echo "=== [3/6] Cross-compiling Scarab Native Linux Frontend (aarch64) ==="
SDL2_INC="${WORK_DIR}/sdl2-inc"
mkdir -p "${SDL2_INC}/SDL2"
cp -a /usr/include/SDL2/* "${SDL2_INC}/SDL2/"
if [ -f /usr/include/x86_64-linux-gnu/SDL2/_real_SDL_config.h ]; then
  cp -a /usr/include/x86_64-linux-gnu/SDL2/_real_SDL_config.h "${SDL2_INC}/SDL2/"
  sed -i -E 's/^#define HAVE_(IMM|EMM|XMM|MM|PMM|TMM|SMM|NMM)INTRIN_H 1/\/\* #undef HAVE_\1INTRIN_H \*\//' \
    "${SDL2_INC}/SDL2/_real_SDL_config.h"
fi

SCARAB_SRC="${REPO_ROOT}/projects/ROCKNIX/packages/ui/scarab-ui/src"
mkdir -p "${WORK_DIR}/build-aarch64"
aarch64-linux-gnu-g++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
  -I"${SCARAB_SRC}/src" -I"${SCARAB_SRC}/third_party" \
  -I"${SDL2_INC}/SDL2" -I"${SDL2_INC}" \
  "${SCARAB_SRC}"/src/*.cpp \
  "${SQFS_ROOT}/usr/lib/libSDL2-2.0.so.0" \
  -Wl,-rpath,/usr/lib -Wl,--allow-shlib-undefined \
  -static-libstdc++ -static-libgcc -lm -lpthread -ldl \
  -o "${WORK_DIR}/build-aarch64/scarab-ui"
aarch64-linux-gnu-strip "${WORK_DIR}/build-aarch64/scarab-ui"

echo "=== [4/6] Injecting ScarabOS Frontend, RP Nova Tuning & Latest ARM64 Emulators ==="
aarch64-linux-gnu-g++ -std=c++17 -Os -static -s -I"$SCARAB_SRC/third_party" \
  "$REPO_ROOT/tools/scarab-splash.cpp" -o "$WORK_DIR/build-aarch64/scarab-splash"
install -m 0755 "$WORK_DIR/build-aarch64/scarab-splash" "$SQFS_ROOT/usr/bin/scarab-splash"
install -Dm0644 "$REPO_ROOT/tools/scarab-post-sysroot.sh" "$SQFS_ROOT/usr/share/scarab/post-sysroot.sh"
# 1. Scarab UI + Hardware Control + Default Wayland Launcher
install -m 0755 "${WORK_DIR}/build-aarch64/scarab-ui" "${SQFS_ROOT}/usr/bin/scarab-ui"
install -m 0755 "${REPO_ROOT}/projects/ROCKNIX/packages/ui/scarab-ui/sources/scarab-hwctl" "${SQFS_ROOT}/usr/bin/scarab-hwctl"
install -m 0755 "${REPO_ROOT}/projects/ROCKNIX/packages/ui/scarab-ui/sources/scarab-webdrop.py" "${SQFS_ROOT}/usr/bin/scarab-webdrop.py"
install -m 0755 "${REPO_ROOT}/projects/ROCKNIX/packages/ui/scarab-ui/sources/start_scarab.sh" "${SQFS_ROOT}/usr/bin/start_scarab.sh"
install -m 0755 "${REPO_ROOT}/projects/ROCKNIX/packages/ui/emulationstation/sources/start_es.sh" "${SQFS_ROOT}/usr/bin/start_es.sh"
mkdir -p "${SQFS_ROOT}/usr/config/modules"
install -m 0755 "${REPO_ROOT}/projects/ROCKNIX/packages/ui/scarab-ui/sources/Switch to Scarab UI.sh" \
  "${SQFS_ROOT}/usr/config/modules/Switch to Scarab UI.sh"

# 2. RP Nova Defaults, ScarabOS Branded Logo/Splash, Sway Wallpaper, Boot Services & Eden Launcher
mkdir -p "${SQFS_ROOT}/usr/share/scarab"
install -m 0644 "${REPO_ROOT}/projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/rpnova-defaults.conf" \
  "${SQFS_ROOT}/usr/share/scarab/rpnova-defaults.conf"
if [ -f "${REPO_ROOT}/projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/scarab-logo.png" ]; then
  install -m 0644 "${REPO_ROOT}/projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/scarab-logo.png" \
    "${SQFS_ROOT}/usr/share/scarab/scarab-logo.png"
  if [ -d "${SQFS_ROOT}/usr/config/emulationstation/resources" ]; then
    install -m 0644 "${REPO_ROOT}/projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/scarab-logo.png" \
      "${SQFS_ROOT}/usr/config/emulationstation/resources/logo.png"
  fi
fi
if [ -f "${REPO_ROOT}/projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/scarab-splash.png" ]; then
  install -m 0644 "${REPO_ROOT}/projects/ROCKNIX/devices/SM8550/filesystem/usr/share/scarab/scarab-splash.png" \
    "${SQFS_ROOT}/usr/share/scarab/scarab-splash.png"
  # Ensure Sway boots with ScarabOS AMOLED splash background instead of ROCKNIX
  if [ -f "${SQFS_ROOT}/usr/lib/autostart/common/111-sway-init" ]; then
    sed -i 's|swaybg_command -|swaybg_command /usr/bin/swaybg|g' "${SQFS_ROOT}/usr/lib/autostart/common/111-sway-init"
    if ! grep -q "scarab-splash.png" "${SQFS_ROOT}/usr/lib/autostart/common/111-sway-init"; then
      printf '\necho "output * bg /usr/share/scarab/scarab-splash.png fill #000000" >> $SWAY_HOME/config\n' \
        >> "${SQFS_ROOT}/usr/lib/autostart/common/111-sway-init"
    fi
  fi
fi
# Default SM8550 boot LED script to Scarab Neon Purple instead of green battery mode
if [ -f "${SQFS_ROOT}/usr/lib/autostart/quirks/platforms/SM8550/500-enable-led" ]; then
  sed -i 's|LED_STATE="battery"|LED_STATE="rgb"|g; s|set_setting "led.color" "battery"|set_setting "led.color" "rgb"|g' \
    "${SQFS_ROOT}/usr/lib/autostart/quirks/platforms/SM8550/500-enable-led"
fi
# Ensure emustation.service ALSO routes through start_es.sh -> start_scarab.sh
if [ -f "${SQFS_ROOT}/usr/lib/systemd/system/emustation.service" ]; then
  sed -i 's|^ExecStart=.*|ExecStart=/usr/bin/start_es.sh|' "${SQFS_ROOT}/usr/lib/systemd/system/emustation.service"
fi
install -m 0755 "${REPO_ROOT}/projects/ROCKNIX/packages/emulators/standalone/eden-sa/sources/start_eden.sh" \
  "${SQFS_ROOT}/usr/bin/start_eden.sh"

# For candidates use only emulators in the verified base. Do not silently
# substitute mutable preview downloads during the boot and update tests.
if [[ "${SCARAB_CANDIDATE:-0}" != 1 ]]; then
if [ ! -f "${EMUS_DIR}/DuckStation-arm64.AppImage" ]; then
  echo "  -> Fetching DuckStation preview ARM64"
  curl -fL "https://github.com/stenzek/duckstation/releases/download/preview/DuckStation-arm64.AppImage" \
    -o "${EMUS_DIR}/DuckStation-arm64.AppImage" || true
fi
if [ ! -f "${EMUS_DIR}/gopher64" ]; then
  echo "  -> Fetching Gopher64 v1.2.6 ARM64"
  curl -fL "https://github.com/gopher64/gopher64/releases/download/v1.2.6/gopher64-linux-aarch64" \
    -o "${EMUS_DIR}/gopher64" || true
fi
if [ ! -d "${EMUS_DIR}/armsx2-unpacked" ]; then
  echo "  -> Fetching ARMSX2 v3.0.4+ SDL-Handheld ARM64"
  if curl -fL "https://github.com/ARMSX2/ARMSX2/releases/download/nightly-20261220/ARMSX2-nightly-20261220-30f990c113-Linux-arm64-SDL-handheld.tar.zst" \
    -o "${EMUS_DIR}/armsx2-handheld.tar.zst"; then
    mkdir -p "${EMUS_DIR}/armsx2-unpacked"
    tar --use-compress-program=unzstd -xf "${EMUS_DIR}/armsx2-handheld.tar.zst" -C "${EMUS_DIR}/armsx2-unpacked"
  fi
fi

if [ -f "${EMUS_DIR}/DuckStation-arm64.AppImage" ]; then
  echo "  -> Upgrading DuckStation to Dec 2026 preview ARM64"
  install -m 0755 "${EMUS_DIR}/DuckStation-arm64.AppImage" "${SQFS_ROOT}/usr/bin/duckstation-sa"
fi
if [ -f "${EMUS_DIR}/gopher64" ]; then
  echo "  -> Upgrading Gopher64 to v1.2.6 ARM64"
  install -m 0755 "${EMUS_DIR}/gopher64" "${SQFS_ROOT}/usr/bin/gopher64"
fi
ARMSX2_SDL_BIN=$(find "${EMUS_DIR}/armsx2-unpacked" -maxdepth 2 -name armsx2-sdl 2>/dev/null | head -n1 || true)
if [ -n "${ARMSX2_SDL_BIN}" ] && [ -f "${ARMSX2_SDL_BIN}" ]; then
  echo "  -> Installing ARMSX2 v3.0.4+ SDL-Handheld ARM64 alongside armsx2-qt"
  install -m 0755 "${ARMSX2_SDL_BIN}" "${SQFS_ROOT}/usr/share/armsx2-sa/armsx2-sdl"
  ARMSX2_RES="$(dirname "${ARMSX2_SDL_BIN}")/resources"
  if [ -d "${ARMSX2_RES}" ]; then
    cp -a "${ARMSX2_RES}/." "${SQFS_ROOT}/usr/share/armsx2-sa/resources/"
  fi
fi

fi
# Avoid the upstream updateabl hook on a same-base Nova update.
install -m 0755 "$REPO_ROOT/tools/scarab-boot-art.sh" "$SQFS_ROOT/usr/share/bootloader/update.sh"
grep -rIlw updateabl "$SQFS_ROOT/usr/lib/systemd" "$SQFS_ROOT/usr/lib/autostart" || true
# Keep the exact original compatibility identity used by check_is_compatible.
base_arch=$(awk -F= '$1=="DISTRO_ARCH"{print $2}' "${SQFS_ROOT}/etc/os-release" | tr -d '"')
if [[ -z "$base_arch" ]]; then
  # Some ROCKNIX builds only expose HW_DEVICE and HW_ARCH.
  base_arch=$(awk -F= '$1=="HW_DEVICE"{d=$2} $1=="HW_ARCH"{a=$2} END{print d "." a}' "$SQFS_ROOT/etc/os-release" | tr -d '"')
fi
[[ "$base_arch" == SM8550.aarch64 ]] || {
  echo "Unrecognized base DISTRO_ARCH: $base_arch" >&2
  cat "${SQFS_ROOT}/etc/os-release"
  exit 1
}
# Preserve the fields read by the project initramfs and hardware helpers.
cp "${SQFS_ROOT}/etc/os-release" "${WORK_DIR}/extract/base-release"
grep -E '^(OS_ARCH|HW_DEVICE|HW_ARCH)=' "${WORK_DIR}/extract/base-release"
# Replace a potential symlink inside the extracted tree, never a host file.
rm -f "${SQFS_ROOT}/etc/os-release"
cat > "${SQFS_ROOT}/etc/os-release" <<EOF
NAME="ScarabOS"
VERSION="${DATE_TAG}"
ID="scarabos"
ID_LIKE="rocknix"
VERSION_ID="${DATE_TAG}"
PRETTY_NAME="ScarabOS ${DATE_TAG} (Retroid Pocket Nova SM8550)"
OS_NAME="ScarabOS"
OS_VERSION="${DATE_TAG}"
OS_BUILD="scarab"
GIT_ORGANIZATION="arnaldovallellanes-cyber"
GIT_REPO="ScarabOS-RP-Nova"
HOME_URL="https://github.com/arnaldovallellanes-cyber/ScarabOS-RP-Nova"
BUG_REPORT_URL="https://github.com/arnaldovallellanes-cyber/ScarabOS-RP-Nova/issues"
BUILD_ID="scarabos-rpnova-${DATE_TAG}"
BUILD_BRANCH="next"
BUILD_DATE="$(date -u)"
HW_DEVICE="SM8550"
HW_ARCH="aarch64"
HW_CPU="Snapdragon 8 Gen 2"
DISTRO_DEVICE="SM8550"
DISTRO_ARCH="$base_arch"
EOF

awk -F= 'NR==FNR {seen[$1]=1; next} /^[A-Z_][A-Z_0-9]*=/ && !($1 in seen)' \
  "${SQFS_ROOT}/etc/os-release" "${WORK_DIR}/extract/base-release" > "${WORK_DIR}/extract/extra-release"
cat "${WORK_DIR}/extract/extra-release" >> "${SQFS_ROOT}/etc/os-release"
diff <(grep -E '^(OS_ARCH|HW_DEVICE|HW_ARCH)=' "${WORK_DIR}/extract/base-release" | tr -d '"' | sort) \
     <(grep -E '^(OS_ARCH|HW_DEVICE|HW_ARCH)=' "${SQFS_ROOT}/etc/os-release" | tr -d '"' | sort)

cat > "${SQFS_ROOT}/etc/scarab-release" <<EOF
SCARAB_TAG="${SCARAB_RELEASE_TAG:-v${DATE_TAG}-rpnova}"
OS_VERSION="${DATE_TAG}"
EOF

# Preserve /usr/cache/shadow (mode 0000 in upstream SquashFS) so root login works cleanly
if [ -e "${SQFS_ROOT}/usr/cache/shadow" ]; then
  chmod 0600 "${SQFS_ROOT}/usr/cache/shadow"
  unsquashfs -cat "${WORK_DIR}/extract/SYSTEM" usr/cache/shadow > "${SQFS_ROOT}/usr/cache/shadow"
fi

echo "=== [5/6] Repacking SYSTEM SquashFS (zstd level 15, root:root ownership) ==="
NEW_SQFS="${WORK_DIR}/extract/SYSTEM.scarab"
rm -f "${NEW_SQFS}"
mksquashfs "${SQFS_ROOT}" "${NEW_SQFS}" -no-progress -all-root -comp zstd -Xcompression-level 15 -b 131072 -noappend -processors "$(nproc)"
ls -lh "${NEW_SQFS}"

echo "=== [6/6] Updating GPT image FAT32 system partition and compressing .img.gz ==="
OUT_RAW="${WORK_DIR}/extract/${OUT_IMG_NAME}"
cp -f "${RAW_IMG}" "${OUT_RAW}"

# Replace SYSTEM and update SYSTEM.md5 inside FAT32 partition 1
md5sum "${NEW_SQFS}" | awk '{print $1 "  target/SYSTEM"}' > "${WORK_DIR}/extract/SYSTEM.md5"
mdel -i "${OUT_RAW}@@${PART1_OFFSET}" ::SYSTEM 2>/dev/null || true
mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" "${NEW_SQFS}" ::SYSTEM
if mdir -i "${OUT_RAW}@@${PART1_OFFSET}" ::SYSTEM.md5 >/dev/null 2>&1; then
  mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" "${WORK_DIR}/extract/SYSTEM.md5" ::SYSTEM.md5
fi

# Supply boot partition artwork for splash readers with OEM support.
bash "${REPO_ROOT}/tools/install-scarab-splash.sh" "${OUT_RAW}" "${PART1_OFFSET}" \
  "${SQFS_ROOT}/usr/share/scarab/scarab-splash.png"

fat="$OUT_RAW@@$PART1_OFFSET"
if mdir -i "$fat" ::post-sysroot.sh >/dev/null 2>&1; then
  echo "Existing post-sysroot hook, refusing to replace it" >&2
  exit 1
fi
hook="$SQFS_ROOT/usr/share/scarab/post-sysroot.sh"
mcopy -i "$fat" "$hook" ::post-sysroot.sh
mcopy -i "$fat" ::post-sysroot.sh - | cmp - "$hook"

# Update OpenABL/systemd-boot menu display title to ScarabOS (preserve boot=LABEL=ROCKNIX)
if mdir -i "${OUT_RAW}@@${PART1_OFFSET}" ::loader/entries/rocknix.conf >/dev/null 2>&1; then
  mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" ::loader/entries/rocknix.conf "${WORK_DIR}/extract/rocknix.conf"
  sed -i -E 's/^title[[:space:]]+.*/title      ScarabOS (RP Nova)/' "${WORK_DIR}/extract/rocknix.conf"
  sed -i -E "s/^version[[:space:]]+.*/version    ${DATE_TAG}/" "${WORK_DIR}/extract/rocknix.conf"
  mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" "${WORK_DIR}/extract/rocknix.conf" ::loader/entries/rocknix.conf
fi

# Strictly verify OpenABL SM8550 & Retroid Pocket Nova DTB are present in the image
echo "=== Verifying OpenABL SM8550 & RP Nova DTB inside image ==="
for req in "::openabl/abl_signed-SM8550.elf" "::openabl/backup_abl.sh" "::openabl/flash_abl.sh" "::openabl/restore_backup_abl.sh" "::dtbs/qcs8550-retroidpocket-rpnova.dtb"; do
  if ! mdir -i "${OUT_RAW}@@${PART1_OFFSET}" "${req}" >/dev/null 2>&1; then
    echo "ERROR: Required boot file missing from image: ${req}" >&2
    exit 1
  fi
done

bash "${REPO_ROOT}/tools/package-scarab-update.sh" "${OUT_RAW}" "${PART1_OFFSET}" "${NEW_SQFS}" "${OUT_DIR}"
if [[ "${SCARAB_CANDIDATE:-0}" != 1 ]]; then
# Always package standalone OpenABL SM8550 zip for GitHub Releases
echo "=== Packaging standalone ScarabOS-OpenABL-SM8550.zip for Release ==="
OPENABL_STAGE="${WORK_DIR}/extract/openabl-pkg/openabl"
rm -rf "${WORK_DIR}/extract/openabl-pkg"
mkdir -p "${OPENABL_STAGE}"
mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" ::openabl/abl_signed-SM8550.elf "${OPENABL_STAGE}/"
mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" ::openabl/backup_abl.sh "${OPENABL_STAGE}/"
mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" ::openabl/flash_abl.sh "${OPENABL_STAGE}/"
mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" ::openabl/restore_backup_abl.sh "${OPENABL_STAGE}/"
cat > "${OPENABL_STAGE}/README-OPENABL.txt" <<'EOF'
ScarabOS OpenABL Bootloader Package for Retroid Pocket Nova (SM8550 / QCS8550)
=============================================================================
Note: OpenABL is ALREADY bundled inside /openabl/ on the ScarabOS microSD image.
This standalone archive is provided for convenience in GitHub Releases.

Installation (only needed once if your RP Nova still has the stock Retroid ABL):
1. Copy the 'openabl' folder to /sdcard/openabl in Android on your Retroid Pocket Nova.
2. FIRST run backup_abl.sh as root (Retroid Settings -> Handheld Settings -> Advanced -> Run script as Root)
   and copy the generated /sdcard/openabl/abl_a.img and abl_b.img to a safe backup on your PC!
3. Then run flash_abl.sh as root to install abl_signed-SM8550.elf into abl_a and abl_b.
4. Insert your flashed ScarabOS microSD, reboot into OpenABL, and select Retroid Pocket Nova.
To revert to stock ABL later, run restore_backup_abl.sh with your saved abl_a.img / abl_b.img.
EOF
(cd "${WORK_DIR}/extract/openabl-pkg" && zip -q -r "${OUT_DIR}/ScarabOS-OpenABL-SM8550.zip" openabl)
(cd "${OUT_DIR}" && sha256sum ScarabOS-OpenABL-SM8550.zip > ScarabOS-OpenABL-SM8550.zip.sha256)

fi

echo "=== Zero-filling unused FAT32 boot partition space for smaller .img.gz ==="
dd if=/dev/zero of="${WORK_DIR}/extract/zerofill.bin" bs=1M count=320 status=none
mcopy -o -i "${OUT_RAW}@@${PART1_OFFSET}" "${WORK_DIR}/extract/zerofill.bin" ::ZEROFILL.TMP 2>/dev/null || true
mdel -i "${OUT_RAW}@@${PART1_OFFSET}" ::ZEROFILL.TMP 2>/dev/null || true
rm -f "${WORK_DIR}/extract/zerofill.bin"

echo "=== Verifying final FAT32 boot partition ==="
mdir -i "${OUT_RAW}@@${PART1_OFFSET}"

echo "=== Compressing final flashable image ==="
if command -v pigz >/dev/null; then
  pigz -c -5 "$OUT_RAW" > "$OUT_DIR/$OUT_IMG_NAME.gz"
else
  gzip -c -5 "$OUT_RAW" > "$OUT_DIR/$OUT_IMG_NAME.gz"
fi
(cd "$OUT_DIR" && sha256sum "$OUT_IMG_NAME.gz" > "$OUT_IMG_NAME.gz.sha256")
ls -lh "$OUT_DIR"
