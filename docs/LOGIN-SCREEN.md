# Login screen

Memphix can be the login screen (display manager) of the computer, in the place
of LightDM and others. It is the logon of Windows 98 itself, not a copy of its look.

    sudo memphix-dm --enable     from the next start of the computer
    sudo memphix-dm --disable    back to the login screen before it

Installing the package does not switch it on, and removing the package switches it
off. `--enable` needs a Windows that is set up already: that of the user who runs
`sudo`. If the login screen cannot start three times in a row, the computer goes to
a text console (also Ctrl+Alt+F1), where `--disable` works too.

## Which window

The one that **Control Panel > Network > Primary Network Logon** is set to, in the
Windows of whoever was logged in last:

| Setting | Window |
| --- | --- |
| Windows Logon | Welcome to Windows |
| Microsoft Family Logon | Enter Password, with a list of the users |
| Client for Microsoft Networks | Enter Network Password. As in Windows, "Welcome to Windows" follows when that password is not the right one |

The names and passwords are those of Linux. Capitals matter in the password, unlike
in Windows 98. Cancel lets nobody in, also unlike in Windows 98: the window comes back.

## After it

- The session is Memphix, without a question. Who wants another desktop names it in
  `~/.dmrc`: `Session=` under `[Desktop]`, with the name of a file in
  `/usr/share/xsessions` without `.desktop`.
- Logging off ends the X server and brings the window back. When a program of Windows
  asks for a restart, only Windows starts again, in the same session and without a logon.
- A login that needs more than a password (a code, a new password because the old one
  has expired) has no window in Windows 98; the message says to use a text console.

## How it works

`tools/memphix/login/memphix-dm` runs as root: it starts the X server, asks PAM (service
`memphix-dm`) and starts the session. Windows runs beside it as the user `memphix-dm`,
which has no rights, and passes on only what was typed.

- `--enable` copies the parts of Windows that the logon needs (about 125 MB) to
  `/var/lib/memphix-dm`, where only root can change them, because they see every
  password. Each login screen gets a layer over it that is thrown away.
- In that copy `MEMPHIXL.DLL` (`tools/host_devices/logon.c`) stands for `MSPWL32.DLL`, the
  password list that all three logons check with. It sends the password to
  `memphix-dm` (`tools/host_logon_linux.h`).
- The logon program is the only one that may start there. After it Windows ends, so
  there is never a desktop without a login.
- Client for Microsoft Networks asks its drivers `VREDIR` and `IFSMGR` before it shows its
  window; `Application::LogonRedirector` answers that there is a network without servers.
- A session writes the setting to `~/.config/memphix/logon` when it starts and ends.

`python3 tools/test_login_screen.py FOLDER` tests all of this with the real package, in
containers.
