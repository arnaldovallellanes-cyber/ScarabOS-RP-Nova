# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2026-present ScarabOS (https://github.com/arnaldovallellanes-cyber/ScarabOS-RP-Nova)

PKG_NAME="scarab-ui"
PKG_VERSION="2.0.1"
PKG_LICENSE="GPL-3.0"
PKG_SITE="https://github.com/arnaldovallellanes-cyber/Scarab"
PKG_DEPENDS_TARGET="toolchain SDL2 noto-sans-cjk"
PKG_LONGDESC="Scarab Amolith AMOLED Native Linux Frontend for Retroid Pocket Nova (1280x960 4:3 120Hz)"
PKG_TOOLCHAIN="cmake"

pre_unpack() {
  mkdir -p ${PKG_BUILD}
  cp -a ${PKG_DIR}/src/* ${PKG_BUILD}/
}

PKG_CMAKE_OPTS_TARGET="-DCMAKE_BUILD_TYPE=Release"

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  cp -a ${PKG_BUILD}/.${TARGET_NAME}/scarab-ui ${INSTALL}/usr/bin/scarab-ui
  chmod 0755 ${INSTALL}/usr/bin/scarab-ui

  cp -a ${PKG_DIR}/sources/scarab-hwctl ${INSTALL}/usr/bin/scarab-hwctl
  cp -a ${PKG_DIR}/sources/start_scarab.sh ${INSTALL}/usr/bin/start_scarab.sh
  cp -a ${PKG_DIR}/sources/scarab-webdrop.py ${INSTALL}/usr/bin/scarab-webdrop.py
  chmod 0755 ${INSTALL}/usr/bin/scarab-hwctl ${INSTALL}/usr/bin/start_scarab.sh ${INSTALL}/usr/bin/scarab-webdrop.py

  mkdir -p ${INSTALL}/usr/config/modules ${INSTALL}/usr/share/scarab
  cp -a ${PKG_DIR}/sources/"Switch to Scarab UI.sh" ${INSTALL}/usr/config/modules/
  chmod 0755 ${INSTALL}/usr/config/modules/"Switch to Scarab UI.sh"
  if [ -d ${PKG_DIR}/src/assets ]; then
    cp -a ${PKG_DIR}/src/assets/*.png ${INSTALL}/usr/share/scarab/
  fi
}
