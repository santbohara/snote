#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Builds sNote and puts the .deb, .rpm, AppImage and .tar.gz into dist/.
# Run it on Debian 13 after setup.sh: the packages work there and on anything newer.
# On other systems use build-in-container.sh.
#
#   packaging/linux/package.sh [BUILD_FOLDER]
set -euo pipefail
cd "$(dirname "$0")/../.."
build=${1:-build-release}
version=$(sed -n 's/^set(SNOTE_VERSION "\(.*\)")$/\1/p' apps/snote/CMakeLists.txt)
name="snote-$version-linux-x86_64"

desktop-file-validate apps/snote/data/local.snote.desktop
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF
cmake --build "$build"

mkdir -p dist
rm -f dist/snote-*
(cd "$build" && cpack -G "DEB;RPM;TGZ" -B packages > cpack.log 2>&1) || { cat "$build/cpack.log"; exit 1; }
cp "$build/packages/$name".{deb,rpm,tar.gz} dist/
bash packaging/linux/appimage.sh "$build" "dist/$name.AppImage"

# The packages must at least hold the program, and the AppImage must start.
dpkg-deb --contents "dist/$name.deb" | grep 'usr/bin/snote' > /dev/null
rpm -qlp "dist/$name.rpm" | grep -x '/usr/bin/snote' > /dev/null
QT_QPA_PLATFORM=offscreen "dist/$name.AppImage" --appimage-extract-and-run --version | grep -F "$version"
ls -l dist
