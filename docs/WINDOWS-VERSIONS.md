# Other versions of Windows

Windows 98 is the desktop of Memphix. Windows 2000, Windows XP, Windows 7 and ReactOS can be
there beside it: each is a desktop of its own, chosen for the login, with its own Start menu,
taskbar and tray for Windows and Linux programs. They are [win4wine](https://github.com/win4wine/win4wine),
which runs the real shell of each on Wine; the fork in the submodule `win4wine` is in the package.

## Using them

Each version has an entry of its own on the login screen: Windows 98, Windows 2000, Windows XP,
Windows 7 and ReactOS. None knows of the others. To change, log off and choose another.

The first time, its Setup comes before the desktop, on the same text screen as that of Windows 98. It asks for an ISO file, except for ReactOS,
which it downloads. Nothing of Microsoft's is in the package.

The login screen of Memphix has no list to choose from yet; LightDM and others do
([LOGIN-SCREEN.md](LOGIN-SCREEN.md) tells how to name one in `~/.dmrc`).

| Version | What it needs |
| --- | --- |
| Windows 2000 | Professional with SP4 |
| Windows XP | Professional with SP3, 32-bit |
| Windows 7 | SP1, 64-bit |
| ReactOS | The Internet |

One takes up to 3 GB of the home folder.

## In a window

```sh
/opt/memphix/usr/share/memphix/memphix-nt --window xp              # 1024x768
/opt/memphix/usr/share/memphix/memphix-nt --window=1280x960 win2k
```

(`win2k`, `xp`, `win7` or `reactos`) shows that desktop in a window of another one, as
`memphix-session --window` does for Windows 98. Shut Down and closing the window end only what is
in it. Use one version either so or from the login screen, not both at a time: its files are the same.

There is no seamless mode, with single windows of it on the desktop of Linux: win4wine is the
window manager itself. Windows 98 has one.

## How it works

- The entries are `/usr/share/xsessions/memphix*.desktop`. Those of the other versions start
  `memphix-nt VERSION`, which shows Setup (`tools/host_setup_dos_linux.h`) when this user does not have that version, and then the desktop.
  `/opt/memphix/usr/share/memphix/memphix-nt --install win2k FILE.iso` does it without the screen of Setup.
- Each user has them apart: programs and Windows files in `~/.local/share/win4wine`, settings in
  `~/.config/win4wine`, logs in `~/.local/state/win4wine` (`install.log` is that of the installation).
- `win4wine/package/build.sh` puts win4wine, checked against its checksums, into
  `/opt/memphix/win4wine`: the programs of its release, and the Wine that the fork builds, with fixes
  for the common controls from [LiberNT](https://github.com/LiberNT/LiberNT).

## Limits

- Programs, files on drive C: and settings are not shared with Windows 98. The home folder is.
- What win4wine does as root is not there: User Accounts, folder sharing, updates from its Settings.
  Updates come with Memphix.
- X11 only, 64-bit x86 only.
- Tried in Memphix: ReactOS. The others need an ISO of yours and were not.
