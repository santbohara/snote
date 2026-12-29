# SPDX-FileCopyrightText: 2026 The sNote Authors
# SPDX-License-Identifier: LGPL-2.0-or-later

# personal package, no need for extra packages with debug information
%global debug_package %{nil}

# our own library is of no use for others
%global __provides_exclude_from ^%{_prefix}/lib/snote/.*$
%global __requires_exclude ^libsnoteprivate\\.so.*$

Name:           snote
Version:        0.1.0
Release:        1%{?dist}
Summary:        Text editor that keeps your unsaved text
License:        GPL-2.0-or-later AND LGPL-2.0-only AND LGPL-2.0-or-later AND MIT
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  desktop-file-utils
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  gettext
BuildRequires:  ninja-build
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6Crash)
BuildRequires:  cmake(KF6DBusAddons)
BuildRequires:  cmake(KF6GuiAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6TextEditor)
BuildRequires:  cmake(KF6WidgetsAddons)
BuildRequires:  cmake(KF6WindowSystem)
BuildRequires:  cmake(Qt6Concurrent)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  qt6-qtbase-private-devel

Requires:       hicolor-icon-theme

%description
sNote is a simple text editor based on KWrite. It can be closed at any time
without saving: all open files and their unsaved text are there again on the
next start, also after a crash.

%prep
%autosetup

%build
%cmake -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=OFF -DBUILD_KATE=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/local.snote.desktop

%files
%license LICENSES/*.txt
%{_docdir}/snote/
%{_bindir}/snote
%{_prefix}/lib/snote/
%{_datadir}/applications/local.snote.desktop
%{_datadir}/icons/hicolor/*/apps/snote.*

%changelog
* Tue Dec 29 2026 The sNote Authors - 0.1.0-1
- First version, based on KWrite 26.12.0
