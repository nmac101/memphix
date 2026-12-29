# The desktop session

Memphix is Neo98 as the desktop of an X11 session. The desktop, the taskbar,
the Start menu and the tray are those of Windows 98; Linux programs run beside
the Windows ones and appear in all four.

## Installing

Memphix needs the package `openbox`. Build the package (README.md), then:

```sh
sudo build/Neo98.AppDir/usr/share/memphix/install.sh            # to /opt/memphix
sudo build/Neo98.AppDir/usr/share/memphix/install.sh --remove   # and away again
```

Choose **Memphix** as the session on the login screen. Drive C: is the one
Neo98 already uses (`~/.local/share/neo98/Machines/Windows98`); without one the
setup assistant opens first (closing it three times ends the session). Do not use it in Neo98 and Memphix at once.

To try it without installing, in a window of another desktop:

```sh
Xephyr :5 -screen 1024x768 &
DISPLAY=:5 build/Neo98.AppDir/usr/share/memphix/memphix-session
```

## What works how

- **Start menu.** Linux programs are in **Programs > Linux**, by category. The
  list follows what is installed while the session runs.
- **Taskbar.** Every Linux window has a button, with the usual menu.
- **Tray.** Icons of the StatusNotifierItem kind (AppIndicator, KDE, Qt,
  Electron) appear beside the Windows ones, with their menus. Older XEmbed icons
  appear when `xembedsniproxy` (part of KDE Plasma) is installed.
- **Keys.** The Windows key, Ctrl+Esc and Win+letter reach Windows from any
  window. Alt+Tab goes through all windows.
- **Log Off** ends the session. **Shut Down** turns the computer off when the
  session was started from the login screen. **Restart** restarts Windows only;
  Linux programs stay open. If Windows crashes it starts again by itself.

Settings are in `~/.config/memphix/settings.ini`. A file `openbox.xml` in that
folder replaces the window manager's settings.

## Limits

- Windows uses the first screen only, and nothing is scaled for HiDPI.
- There is no screen lock, notification service or display settings; programs
  such as `xscreensaver`, `dunst` and `arandr` do that. Log-in autostart entries
  (`~/.config/autostart`) start with the session.
- Updates of Neo98 are not offered in the session: they would lack it.

## Inside

| Part | Does |
|---|---|
| `tools/memphix/memphix-session` | starts openbox and the host, restarts the host after a crash |
| `tools/host_desktop_linux.h` | the Linux half: X11 windows, tray items over D-Bus, Start menu links, keys |
| `tools/host_devices/desktop.c` | `MEMPHIX.EXE`, the Windows half: an off-screen window per Linux window, tray icons, menus |
| `AH_IOCTL_DESKTOP` in `src/host_devices_abi.h` | the records the halves exchange |

`python3 tools/test_desktop_session_host.py` tests all of it on a copy of an
installed drive C:.
