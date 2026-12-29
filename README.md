# <img src="apps/snote/icons/sc-apps-snote.svg" width="40" align="top" alt=""> sNote

A simple, fast text editor for Linux that keeps your unsaved text.

Close it at any time without saving. All open files and their unsaved text are
there again on the next start, also after a crash. sNote is based on
[KWrite](https://apps.kde.org/kwrite/).

- If another program changed a file in the meantime, you choose which version to keep.
- Files open as tabs in the sNote that is already running.
- Nothing is sent to KDE or anyone else.

Unsaved text is stored in `~/.local/share/snote`. Only your user account can read
it, but it is not encrypted.

> [!WARNING]
> This is a personal project. Updates, fixes and security are not guaranteed.
> Use it at your own risk, and keep a copy of anything important.

## Install

Download the package for your system from the
[latest release](https://github.com/santbohara/snote/releases/latest). The packages are
for 64-bit Intel and AMD computers.

| System | Command |
| --- | --- |
| Debian 13, Ubuntu 26.04 or newer | `sudo apt install ./snote-<version>-linux-x86_64.deb` |
| Fedora 45 or newer | `sudo dnf install ./snote-<version>-linux-x86_64.rpm` |
| Ubuntu 24.04 and others | `chmod +x snote-<version>-linux-x86_64.AppImage`, then run it (local files only) |
| Any with KDE Frameworks 6.13 or newer | unpack the `.tar.gz` and run `bin/snote` |

## Command line

```bash
snote notes.txt              # open a file, in the running sNote if there is one
snote --line 20 notes.txt    # go to a line
ls | snote --stdin           # show the output of another program
snote --new notes.txt        # own window that asks to save and keeps nothing
```

Use `snote --new` as editor of other programs, or for files with passwords.

## Build

`packaging/linux/build-in-container.sh` makes all packages in `dist/` on any system
with podman. The first run downloads about 350 MB.
`packaging/build-rpm.sh` makes an RPM for the Fedora version it runs on.

To build and test without packages, install what `packaging/linux/setup.sh` lists for
Debian, or the `BuildRequires` in `packaging/snote.spec` for Fedora, then:

```bash
packaging/linux/test.sh
build-test/bin/snote
```

The code of sNote itself is in `apps/snote` and `apps/lib/snotedrafts.cpp`.
Everything else comes from KWrite 26.12.0.

## Release

Set the version in `apps/snote/CMakeLists.txt` and `packaging/snote.spec`, add a
section for it to `CHANGELOG.md` (it becomes the release notes), commit, then push
a matching tag such as `v0.1.0`. GitHub Actions runs the tests, builds the packages,
tries each on a clean system and publishes them. Running the Release workflow by
hand does the same without publishing.

## License

GPL-2.0-or-later as a whole. The first lines of each source file name its authors
and license, the full texts are in [LICENSES](LICENSES).
