#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Builds and runs all tests, as normal user: some check what happens without permissions.
#
#   packaging/linux/test.sh [BUILD_FOLDER]
set -euo pipefail
cd "$(dirname "$0")/../.."
build=${1:-build-test}
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build "$build"
QT_QPA_PLATFORM=offscreen dbus-run-session -- ctest --test-dir "$build" --output-on-failure --timeout 120 -j "$(nproc)"
