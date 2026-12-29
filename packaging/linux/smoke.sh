#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Installs a finished package on a clean system and tries it, window included.
# Meant for a throw-away container, as root, with the project as the current folder:
#
#   docker run --rm -v "$PWD:/w:ro" -w /w fedora:latest bash packaging/linux/smoke.sh rpm
set -euo pipefail
kind=${1:?usage: $0 deb|rpm|AppImage}
file=$(ls "$PWD"/dist/snote-*."$kind")
export DEBIAN_FRONTEND=noninteractive
run=snote

case $kind in
  deb)
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends "$file" xvfb dbus libglib2.0-bin procps fonts-dejavu-core > /dev/null
    ;;
  rpm)
    dnf install -y -q --setopt=install_weak_deps=False "$file" xorg-x11-server-Xvfb dbus-daemon glib2 procps-ng dejavu-sans-mono-fonts > /dev/null
    ;;
  AppImage)
    # Only what every desktop has. Qt and KDE must come from the AppImage.
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends xvfb dbus libglib2.0-bin procps libgl1 libegl1 libopengl0 \
      libgbm1 libfontconfig1 libharfbuzz0b libfribidi0 libx11-xcb1 libwayland-client0 fonts-dejavu-core > /dev/null
    if ls /usr/lib/x86_64-linux-gnu/libQt6* 2> /dev/null; then
      echo "Qt is installed here, so this would prove nothing" >&2
      exit 1
    fi
    cp "$file" /tmp/snote.AppImage
    chmod +x /tmp/snote.AppImage
    (cd /tmp && ./snote.AppImage --appimage-extract > /dev/null)
    run=/tmp/squashfs-root/AppRun
    if find /tmp/squashfs-root/usr -name '*.so*' -type f -exec ldd {} + | grep 'not found' | sort -u; then
      echo "The AppImage misses these libraries" >&2
      exit 1
    fi
    ;;
esac

QT_QPA_PLATFORM=offscreen "$run" --version
echo "command line: ok"

# The window opens, text typed into it survives a crash, and it quits when asked.
cat > /tmp/window.sh <<'E2'
set -eu
Xvfb :7 -screen 0 1280x800x24 > /dev/null 2>&1 &
sleep 1
drafts=$HOME/.local/share/snote/drafts
call() { gdbus call --session --dest local.snote --object-path /MainApplication --method "org.kde.Kate.Application.$@"; }
start() {
  "$@" 2>> /tmp/window.log &
  app=$!
  for _ in $(seq 60); do
    if call activate '' > /dev/null 2>&1; then return; fi
    sleep 0.5
  done
  cat /tmp/window.log
  echo "the window never answered" >&2
  exit 1
}
kept() { test "$(cat "$drafts"/*.draft)" = "not saved to any file" || { echo "$1" >&2; ls -la "$drafts"; exit 1; }; }

start "$1"
call openInput 'not saved to any file' '' > /dev/null
sleep 3
kept "the text was not kept while typing"
kill -9 "$(pgrep -x snote)"
wait "$app" || true
echo "text is kept while typing: ok"

start "$1"
sleep 1
kept "the text did not survive a crash"
kill -TERM "$(pgrep -x snote)"
wait "$app"
kept "the text did not survive closing"
echo "text survives a crash and closing: ok"

cat /tmp/window.log
if grep -iE 'could not (find|load)|cannot open shared object|undefined symbol|version .* not found' /tmp/window.log; then exit 1; fi
echo "window: ok"
E2
export HOME=/tmp/home DISPLAY=:7 QT_QPA_PLATFORM=xcb XDG_RUNTIME_DIR=/tmp/runtime
mkdir -p "$HOME"
mkdir -pm 700 "$XDG_RUNTIME_DIR"
timeout 90 dbus-run-session -- bash /tmp/window.sh "$run"
