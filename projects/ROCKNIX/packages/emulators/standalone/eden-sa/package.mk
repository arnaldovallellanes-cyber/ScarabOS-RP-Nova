# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026-present ScarabOS (https://github.com/arnaldovallellanes-cyber/ScarabOS-RP-Nova)

PKG_NAME="eden-sa"
PKG_VERSION="fee2923fab92e79547a3e7a0eeca8516b44ba0a7" # 2026-12-20
PKG_LICENSE="GPL-3.0-or-later"
PKG_SITE="https://github.com/eden-emulator/mirror"
PKG_URL="${PKG_SITE}.git"
PKG_DEPENDS_TARGET="toolchain SDL2 qt6 boost ffmpeg lz4 zstd libusb openssl nlohmann_json opus speexdsp ${VULKAN} vulkan-headers wayland"
PKG_LONGDESC="Eden - Modern open-source Nintendo Switch emulator with ARM64 NCE and Adreno Turnip Vulkan optimizations"
PKG_TOOLCHAIN="cmake"

PKG_CMAKE_OPTS_TARGET="-DCMAKE_BUILD_TYPE=Release \
                       -DENABLE_QT=ON \
                       -DENABLE_QT_TRANSLATION=OFF \
                       -DENABLE_SDL2=ON \
                       -DENABLE_WEB_SERVICE=OFF \
                       -DENABLE_LIBUSB=OFF \
                       -DUSE_DISCORD_PRESENCE=OFF \
                       -DYUZU_TESTS=OFF \
                       -DYUZU_USE_BUNDLED_VCPKG=OFF \
                       -DYUZU_USE_BUNDLED_QT=OFF \
                       -DYUZU_USE_EXTERNAL_SDL2=OFF \
                       -DYUZU_ENABLE_LTO=ON \
                       -DENABLE_COMPATIBILITY_LIST_DOWNLOAD=OFF"

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  if [ -f ${PKG_BUILD}/.${TARGET_NAME}/bin/eden ]; then
    cp -a ${PKG_BUILD}/.${TARGET_NAME}/bin/eden ${INSTALL}/usr/bin/eden
  fi
  if [ -f ${PKG_BUILD}/.${TARGET_NAME}/bin/eden-cli ]; then
    cp -a ${PKG_BUILD}/.${TARGET_NAME}/bin/eden-cli ${INSTALL}/usr/bin/eden-cli
  fi
  cp -a ${PKG_DIR}/sources/start_eden.sh ${INSTALL}/usr/bin/start_eden.sh
  chmod 0755 ${INSTALL}/usr/bin/start_eden.sh
}
