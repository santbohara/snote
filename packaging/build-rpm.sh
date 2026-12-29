#!/bin/bash
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# Build the Fedora package from the current state of this folder, committed or not.
# The result is in build-rpm/, install it with: sudo dnf install ./build-rpm/snote-*.rpm
set -euo pipefail
cd "$(dirname "$0")/.."

spec=packaging/snote.spec
version=$(sed -n 's/^Version: *//p' $spec)
if ! grep -q "SNOTE_VERSION \"$version\"" apps/snote/CMakeLists.txt; then
    echo "The versions in $spec and apps/snote/CMakeLists.txt differ" >&2
    exit 1
fi

top=$PWD/build-rpm
mkdir -p "$top/SOURCES"
rm -f "$top"/snote-*.rpm

git ls-files -z --cached --others --exclude-standard \
    | while IFS= read -r -d '' file; do [ -e "$file" ] && printf '%s\0' "$file"; done \
    | tar --null --files-from=- --transform "s,^,snote-$version/,S" -czf "$top/SOURCES/snote-$version.tar.gz"

# leave some cores for other programs
export RPM_BUILD_NCPUS=${RPM_BUILD_NCPUS:-$(( $(nproc) > 4 ? $(nproc) - 4 : 1 ))}
nice rpmbuild -bb --define "_topdir $top" $spec

cp "$top"/RPMS/*/snote-"$version"-*.rpm "$top/"
ls -l "$top"/snote-*.rpm
