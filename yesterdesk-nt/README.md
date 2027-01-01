# yesterdesk-nt

This part of [YesterDesk](https://github.com/nmac101/yesterdesk) runs the real desktops of
Windows 2000, XP and 7, and that of ReactOS, on a patched Wine, as X11 sessions beside that
of Windows 98 (yesterdesk-9x). It is based on [win4wine](https://github.com/win4wine/win4wine) v0.22.0.

How to use them is in [docs/WINDOWS-VERSIONS.md](docs/WINDOWS-VERSIONS.md). How they
work is in [docs/](docs/README.md), in Japanese. [AGENTS.md](AGENTS.md) has the rules for changes.

## The package

`python3 tools/package.py nt`, in the folder above, makes the .deb. For it `package/build.sh BUILDS OUT` puts the programs in `OUT`, with
`bin/yesterdesk-nt-{setup,session,wine}`. It builds the bridge, `w4w` and Wine from this source. Wine
takes long, so its build stays in `build/wine` until its patches change.

Not in it: the logon screens (YesterDesk has one), and what needs changes to the system
(User Accounts, folder sharing).

## A new patch for Wine

1. Add it as [docs/patches.md](docs/patches.md) says.
2. Build the package, on Debian 13 if it is for others.

## License

[LGPL-2.1-or-later](LICENSE). The programs with an SPDX line of GPL-2.0-or-later (`session/linux-desktop.cpp`, `../yesterdesk-shared`)
are programs of their own.
