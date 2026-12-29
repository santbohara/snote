#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Builds all packages like GitHub does, on any system with podman.
# The build image is kept, remove it with: podman rmi localhost/snote-ci
set -euo pipefail
cd "$(dirname "$0")/../.."
image=localhost/snote-ci

# the project folder keeps its SELinux label
run=(podman run --rm --security-opt label=disable -v "$PWD:/w" -w /w)

if ! podman image exists $image || [ "${1:-}" = --update ]; then
  podman rm -f snote-setup > /dev/null 2>&1 || true
  podman run --name snote-setup --security-opt label=disable -v "$PWD/packaging:/p:ro" docker.io/library/debian:13 bash /p/linux/setup.sh
  podman commit -q snote-setup $image
  podman rm snote-setup > /dev/null
fi

# leave some cores for other programs
cores=$(nproc)
"${run[@]}" -e CMAKE_BUILD_PARALLEL_LEVEL=$((cores > 4 ? cores - 4 : 1)) $image bash packaging/linux/package.sh build-container
