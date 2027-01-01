# Login screen

YesterDesk can be the login screen (display manager) of the computer, in the place
of LightDM and others. It is the logon of Windows 98 itself, not a copy of its look.

    sudo yesterdesk-dm --enable     from the next start of the computer
    sudo yesterdesk-dm --disable    back to the login screen before it

Installing the package does not switch it on, and removing the package switches it
off. `--enable` needs a Windows that is set up already: that of the user who runs
`sudo`. If the login screen cannot start three times in a row, the computer goes to
a text console (also Ctrl+Alt+F1), where `--disable` works too.

It was switched on while YesterDesk was called Memphix? Removing that package switched
it off: run `--enable` once more.

## Which window

The one that **Control Panel > Network > Primary Network Logon** is set to, in the
Windows of whoever was logged in last:

| Setting | Window |
| --- | --- |
| Windows Logon | Welcome to Windows |
| Microsoft Family Logon | Enter Password, with a list of the users |
| Client for Microsoft Networks | Enter Network Password. As in Windows, "Welcome to Windows" follows when that password is not the right one |

The names and passwords are those of Linux. Capitals matter in the password, unlike
in Windows 98.

## Guests

Cancel, Esc or the X of the window lets you in without a password, as in Windows 98,
but as a guest: nothing that a guest saves or changes stays after the log off.

- Guests have the installed programs, and Windows with the settings of a new user. They
  do not see the documents, desktop, mail, cookies and passwords of the user, nor
  other files and folders on C: that do not belong to Windows or an installed program.
- Saved games and other files that a program keeps in its own folder are visible to them.
- They can use the network that the computer is connected to, and shut it down. Home
  folders that every user of the computer may read are open to guests too.

**Anyone who can reach the keyboard can be a guest.** To switch guests off:

    sudo usermod --expiredate 1 guest     (and --expiredate '' to allow them again)

Then Cancel only brings the window back. It also does when guests cannot be had: they
need Linux 6.6 or later and a file system that can show its files to another user
(ext4, Btrfs, XFS; not every one can).

## After it

- The session is YesterDesk, without a question. Who wants another desktop names it in
  `~/.dmrc`: `Session=` under `[Desktop]`, with the name of a file in
  `/usr/share/xsessions` without `.desktop`. Other versions of Windows are
  `yesterdesk-win2k`, `yesterdesk-xp`, `yesterdesk-win7` and `yesterdesk-reactos` (the package yesterdesk-nt: [WINDOWS-VERSIONS.md](../../yesterdesk-nt/docs/WINDOWS-VERSIONS.md)).
- Logging off ends the X server and brings the window back. When a program of Windows
  asks for a restart, only Windows starts again, in the same session and without a logon.
- A login that needs more than a password (a code, a new password because the old one
  has expired) has no window in Windows 98; the message says to use a text console.

## How it works

`yesterdesk-dm` runs as root: it starts the X server, asks PAM (service
`yesterdesk-dm`) and starts the session. Windows runs beside it as the user `yesterdesk-dm`,
which has no rights, and passes on only what was typed.

- `--enable` copies the parts of Windows that the logon needs (about 125 MB) to
  `/var/lib/yesterdesk-dm`, where only root can change them, because they see every
  password. Each login screen gets a layer over it that is thrown away.
- In that copy `YDESKL.DLL` (`yesterdesk-9x/tools/host_devices/logon.c`) stands for `MSPWL32.DLL`, the
  password list that all three logons check with. It sends the password to
  `yesterdesk-dm` (`yesterdesk-9x/tools/host_logon_linux.h`).
- The logon program is the only one that may start there. After it Windows ends, so
  there is never a desktop without a login.
- Client for Microsoft Networks asks its drivers `VREDIR` and `IFSMGR` before it shows its
  window; `Application::LogonRedirector` answers that there is a network without servers.
- A guest is the user `guest`, without a password. Where the computer has a user of this name already there are no guests. Its home and all its changes
  to C: are in memory (`guest_computer` in `yesterdesk-dm`): an overlay over the Windows of the
  user who switched the login screen on, which is only read. Its registry is that
  Windows' without the part of the user.
- Windows sets up some thirty things for a new user. It does that once, before the first
  logon after `--enable`, on an X server without keyboard and mouse, and every guest starts
  with a copy of the result (`/var/lib/yesterdesk-dm/guest`). That first time the desktop
  appears by itself for up to a minute before the logon.
- A session writes the setting to `~/.config/yesterdesk/logon` when it starts and ends.

`python3 yesterdesk-shared/login/test_login_screen.py FOLDER` tests all of this with the real package, in
containers.
