#!/bin/sh
# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
# Create the PNG files after changing a drawing. 16 and 22 have their own, a scaled down large icon is blurry.
cd "$(dirname "$0")" || exit 1
for size in 16 22; do
    ksvgtopng5 $size $size "$PWD/small/$size.svg" "$PWD/$size-apps-snote.png"
done
for size in 32 48 64 128 256 512; do
    ksvgtopng5 $size $size "$PWD/sc-apps-snote.svg" "$PWD/$size-apps-snote.png"
done
