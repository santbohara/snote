#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Packs the program and the Qt and KDE libraries it needs into an AppImage.
#
#   packaging/linux/appimage.sh path/to/build/folder path/to/output.AppImage
set -euo pipefail

if [ "$#" -ne 2 ]; then
  echo "usage: $0 BUILD_FOLDER OUTPUT" >&2
  exit 2
fi
build=$1
output=$2

# Fixed versions with their checksums, so every build uses the same tools.
tool_url=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
tool_sha=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
runtime_sha=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Kept for the next build, but always checked.
tools="$build/appimage-tools"
mkdir -p "$tools"
fetch() {
  if ! echo "$3  $2" | sha256sum --check --status - 2> /dev/null; then
    curl --fail --silent --show-error --location --retry 5 --retry-all-errors --output "$2" "$1"
    echo "$3  $2" | sha256sum --check --quiet -
  fi
}
fetch "$tool_url" "$tools/appimagetool" "$tool_sha"
fetch "$runtime_url" "$tools/runtime" "$runtime_sha"
chmod +x "$tools/appimagetool"

app="$work/sNote.AppDir"
lib="$app/usr/lib"
plugins="$app/usr/plugins"
system=/usr/lib/x86_64-linux-gnu
DESTDIR="$app" cmake --install "$build" --strip > /dev/null

# What Qt and KDE load by name only while running.
while read -r plugin; do
  for file in $system/qt6/plugins/$plugin; do
    if [ ! -f "$file" ]; then
      echo "$plugin is missing, does setup.sh install it?" >&2
      exit 1
    fi
    install -Dm644 "$file" "$plugins/${file#"$system/qt6/plugins/"}"
  done
done <<'PLUGINS'
platforms/libqxcb.so
platforms/libqwayland*.so
platforms/libqoffscreen.so
platformthemes/libqxdgdesktopportal.so
platforminputcontexts/*.so
wayland-shell-integration/*.so
wayland-decoration-client/*.so
wayland-graphics-integration-client/*.so
xcbglintegrations/*.so
imageformats/libqsvg.so
iconengines/*.so
styles/breeze6.so
kiconthemes6/iconengines/*.so
kf6/kio/kio_file.so
kf6/kwindowsystem/*.so
kf6/sonnet/sonnet_hunspell.so
PLUGINS

# Everything the program and the plugins link to, apart from what belongs to
# the system: the C and C++ library, graphics drivers, X11 and Wayland, and fonts.
# (After https://github.com/AppImage/pkg2appimage/blob/master/excludelist)
skip='^(ld-linux-x86-64|linux-vdso|libc|libm|libdl|libpthread|librt|libresolv|libstdc\+\+|libgcc_s|libGL|libEGL|libGLX|libGLdispatch|libOpenGL|libdrm|libgbm|libX11|libX11-xcb|libxcb|libwayland-client|libfontconfig|libfreetype|libharfbuzz|libfribidi|libexpat|libz|libuuid|libsnoteprivate)\.so'
find "$app/usr/bin/snote" "$lib/snote" "$plugins" -type f -print0 | xargs -0 ldd | awk '/=> \// { print $3 }' | sort -u | while read -r file; do
  if ! basename "$file" | grep -qE "$skip"; then
    cp -L "$file" "$lib/"
    # The licence of each library travels with it.
    package=$(dpkg -S "$(realpath "$file")" 2>/dev/null | head -n 1 | cut -d: -f1 || true)
    if [ -n "$package" ] && [ -f "/usr/share/doc/$package/copyright" ]; then
      install -Dm644 "/usr/share/doc/$package/copyright" "$app/usr/share/doc/$package/copyright"
    fi
  fi
done

# Each file finds the libraries next to it. No LD_LIBRARY_PATH, programs started
# by sNote, e.g. the web browser, would get our libraries, too.
patchelf --set-rpath '$ORIGIN/../lib/snote:$ORIGIN/../lib' "$app/usr/bin/snote"
find "$lib" -maxdepth 1 -type f -exec patchelf --set-rpath '$ORIGIN' {} +
patchelf --set-rpath '$ORIGIN/..' "$lib/snote/libsnoteprivate.so"
find "$plugins" -type f -name '*.so' | while read -r file; do
  up=$(realpath --relative-to="$(dirname "$file")" "$lib")
  patchelf --set-rpath "\$ORIGIN/$up" "$file"
done
printf '[Paths]\nPrefix = ..\nPlugins = plugins\n' > "$app/usr/bin/qt.conf"

# file types, else everything is just plain text
install -Dm644 /usr/share/mime/mime.cache "$app/usr/share/mime/mime.cache"
cp /usr/share/mime/{globs2,magic,aliases,subclasses,icons,generic-icons,types} "$app/usr/share/mime/" 2> /dev/null || true

cp "$app/usr/share/applications/local.snote.desktop" "$app/"
cp "$app/usr/share/icons/hicolor/256x256/apps/snote.png" "$app/snote.png"
ln -s snote.png "$app/.DirIcon"

cat > "$app/AppRun" <<'RUN'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
export XDG_DATA_DIRS="${XDG_DATA_DIRS:-/usr/local/share:/usr/share}:$here/usr/share"
# open and save dialogs of the desktop, the add-ons of the system don't fit our Qt
export QT_QPA_PLATFORMTHEME=xdgdesktopportal
unset QT_PLUGIN_PATH QT_STYLE_OVERRIDE
exec "$here/usr/bin/snote" "$@"
RUN
chmod +x "$app/AppRun"

# Extracting instead of mounting works where FUSE is missing, as on CI.
ARCH=x86_64 "$tools/appimagetool" --appimage-extract-and-run \
  --runtime-file "$tools/runtime" --no-appstream "$app" "$output"
