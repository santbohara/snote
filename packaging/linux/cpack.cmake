# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# .deb, .rpm and .tar.gz from one build, see package.sh
set(CPACK_GENERATOR "DEB;RPM;TGZ")
set(CPACK_PACKAGE_NAME "snote")
set(CPACK_PACKAGE_VERSION "${SNOTE_VERSION}")
set(CPACK_PACKAGE_VENDOR "The sNote Authors")
set(CPACK_PACKAGE_CONTACT "The sNote Authors <snote@localhost>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Text editor that keeps your unsaved text")
set(CPACK_PACKAGE_DESCRIPTION "sNote is a simple text editor based on KWrite. It can be closed at any time
without saving: all open files and their unsaved text are there again on the
next start, also after a crash.")
set(CPACK_PACKAGE_FILE_NAME "snote-${SNOTE_VERSION}-linux-x86_64")
set(CPACK_STRIP_FILES ON)
set(CPACK_THREADS 0)

set(CPACK_DEBIAN_PACKAGE_SECTION "editors")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
# asks Debian which packages and versions the libraries come from
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS "${CMAKE_BINARY_DIR}/bin")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "hicolor-icon-theme")
# to open remote files and for the icons outside of Plasma
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "kio6, kf6-breeze-icon-theme, qt6-svg-plugins, qt6-wayland, sonnet6-plugins")

set(CPACK_RPM_PACKAGE_LICENSE "GPL-2.0-or-later AND LGPL-2.0-only AND LGPL-2.0-or-later AND MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Editors")
set(CPACK_RPM_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION}")
set(CPACK_PACKAGE_RELOCATABLE OFF)
set(CPACK_RPM_PACKAGE_AUTOREQPROV ON)
set(CPACK_RPM_PACKAGE_REQUIRES "hicolor-icon-theme")
set(CPACK_RPM_PACKAGE_REQUIRES_EXCLUDE_FROM "")
set(CPACK_RPM_SPEC_MORE_DEFINE "%global __requires_exclude ^libsnoteprivate\\\\.so.*$
%global __provides_exclude ^libsnoteprivate\\\\.so.*$
%global _build_id_links none")
# folders of the system are not ours
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION /usr/share/applications /usr/share/doc /usr/share/icons /usr/share/icons/hicolor)
foreach(size 16x16 22x22 32x32 48x48 64x64 128x128 256x256 512x512 scalable)
    list(APPEND CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION /usr/share/icons/hicolor/${size} /usr/share/icons/hicolor/${size}/apps)
endforeach()

# this file is included from a subfolder, the packages contain the whole project
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};snote;ALL;/")
include(CPack)
