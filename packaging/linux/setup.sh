#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Installs what a build needs on Debian 13. Used on GitHub and by build-in-container.sh.
set -euo pipefail
sudo=$([ "$(id -u)" = 0 ] || echo sudo)
export DEBIAN_FRONTEND=noninteractive
$sudo apt-get update -qq
# first the build, then the packaging tools, then what the AppImage has to bring along
$sudo apt-get install -y -qq --no-install-recommends \
  g++ cmake ninja-build extra-cmake-modules gettext git \
  qt6-base-dev qt6-base-private-dev \
  libkf6coreaddons-dev libkf6crash-dev libkf6dbusaddons-dev libkf6guiaddons-dev libkf6i18n-dev \
  libkf6iconthemes-dev libkf6kio-dev libkf6texteditor-dev libkf6widgetsaddons-dev libkf6windowsystem-dev \
  dbus ca-certificates curl desktop-file-utils dpkg-dev file patchelf rpm \
  kf6-breeze-icon-theme kde-style-breeze qt6-svg-plugins qt6-wayland qt6-xdgdesktopportal-platformtheme \
  kio6 libkf6iconthemes-bin sonnet6-plugins \
  > /dev/null
