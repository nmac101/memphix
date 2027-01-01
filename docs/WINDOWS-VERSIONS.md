# Other versions of Windows

Windows 98 is the desktop of Memphix. Windows 2000, Windows XP, Windows 7 and ReactOS can be
there beside it: each is a desktop of its own, chosen for the login, with its own Start menu,
taskbar and tray for Windows and Linux programs. They are [win4wine](https://github.com/win4wine/win4wine),
which runs the real shell of each on Wine; the fork in the submodule `win4wine` is in the package.

## Using them

**Start > Programs > Windows Versions** (`memphix-versions`) lists the versions.

1. Choose one and click **Install**. It asks for an ISO file, except for ReactOS, which it downloads.
   Nothing of Microsoft's is in the package.
2. Click **OK**. That version starts the next time you log in.

**Back to Windows 98** in the Start menu of the other one makes Windows 98 start again.

| Version | What it needs |
| --- | --- |
| Windows 2000 | Professional with SP4 |
| Windows XP | Professional with SP3, 32-bit |
| Windows 7 | SP1, 64-bit |
| ReactOS | The Internet |

One takes up to 3 GB of the home folder. Without a window:

```sh
memphix-versions --install win2k ~/win2k.iso   # win2k, xp, win7 or reactos
memphix-versions --use win2k                   # memphix is Windows 98
```

## How it works

- The choice is `Session=` in `~/.dmrc`, where `memphix-dm` and LightDM look. Each has an entry
  of its own in a login screen that lets its user choose, such as LightDM (`/usr/share/xsessions/memphix*.desktop`).
  The entry of one that is not installed for this user starts Windows 98 with the window Windows Versions,
  and one that fails in its first 30 seconds makes Windows 98 start the next time.
- Each user has them apart: programs and Windows files in `~/.local/share/win4wine`, settings in
  `~/.config/win4wine`, logs in `~/.local/state/win4wine` (`install.log` is that of the installation).
- `win4wine/package/build.sh` puts win4wine's own release, checked against its checksums, into
  `/opt/memphix/win4wine`.

## Limits

- Programs, files on drive C: and settings are not shared with Windows 98. The home folder is.
- What win4wine does as root is not there: User Accounts, folder sharing, updates from its Settings.
  Updates come with Memphix.
- X11 only, 64-bit x86 only.
- Tried in Memphix: ReactOS. The others need an ISO of yours and were not.
