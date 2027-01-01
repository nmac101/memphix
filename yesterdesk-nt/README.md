# yesterdesk-nt

This part of [YesterDesk](https://github.com/nmac101/yesterdesk) runs the real desktops of
Windows 2000, XP and 7, and that of ReactOS, on a patched Wine, as X11 sessions beside that
of Windows 98 (yesterdesk-9x). It is based on [win4wine](https://github.com/win4wine/win4wine) v0.22.0.

How to use them is in [docs/WINDOWS-VERSIONS.md](docs/WINDOWS-VERSIONS.md). How they
work is in [docs/](docs/README.md), in Japanese. [AGENTS.md](AGENTS.md) has the rules for changes.

## The package

`python3 tools/package.py nt`, in the folder above, makes the .deb. For it `package/build.sh DOWNLOADS OUT` puts the programs in `OUT`, with
`bin/yesterdesk-nt-{setup,session,wine}`. It builds the bridge and `w4w` from this source. Wine
takes long, so it is a build of ours, downloaded and checked against `package/SHA256SUMS`.

Not in it: the logon screens (YesterDesk has one), and what needs changes to the system
(User Accounts, folder sharing, updates in yesterdesk-nt Settings).

## A new patch for Wine

1. Add it as [docs/patches.md](docs/patches.md) says.
2. Build Wine on Debian 13: `YESTERDESK_NT_RELEASE=1 wine/build.sh`.
3. Package it: `scripts/wine-package.sh 11.0-2`, the version of Wine and the next number.
4. Attach the files of `.local/wine-dist` to a release of `nmac101/yesterdesk` named like
   `wine-11.0-1`. The source goes with it, as the LGPL asks.
5. Put the sum of the `linux-amd64` file in `package/SHA256SUMS`, and the name of the release
   in `package/build.sh`.

## License

[LGPL-2.1-or-later](LICENSE). The programs with an SPDX line of GPL-2.0-or-later (`session/linux-desktop.cpp`, `../yesterdesk-shared`)
are programs of their own.
