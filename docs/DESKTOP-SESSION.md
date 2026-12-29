# The desktop session

Memphix is Neo98 as the desktop of an X11 session. The desktop, the windows'
frames, the taskbar, the Start menu and the tray are those of Windows 98; Linux
programs run beside the Windows ones and appear in all of them. There is no
other window manager: Windows places, stacks, moves and sizes every window.

## Installing

Build the package (README.md), then:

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
- **Windows.** A Linux window sits in a real window of Windows, with its title
  bar, system menu, borders and taskbar button. Cascade, Tile and Minimize All
  include it. Full screen covers everything until another window is in front.
- **Tray.** Icons of the StatusNotifierItem kind (AppIndicator, KDE, Qt,
  Electron) appear beside the Windows ones, with their menus. Older XEmbed icons
  appear when `xembedsniproxy` (part of KDE Plasma) is installed.
- **Keys.** The Windows key, Ctrl+Esc and Win+letter reach Windows from any
  window. Alt+Tab goes through all windows, Alt+F4 and Alt+Space are those of
  Windows. Other keys go to the Linux program in front.
- **User name.** The user of Windows has the name of your Linux account.
- **Welcome to Windows 98** opens at every start until you clear its box.
- **Log Off** ends the session. **Shut Down** turns the computer off when the
  session was started from the login screen. **Restart** restarts Windows only;
  Linux programs stay open. If Windows crashes it starts again by itself.

Settings are in `~/.config/memphix/settings.ini`.

## Limits

- Programs that draw their own title bar (GNOME's, some browsers) show it below
  the one of Windows.
- Windows uses the first screen only, and nothing is scaled for HiDPI.
- There is no screen lock, notification service or display settings; programs
  such as `xscreensaver`, `dunst` and `arandr` do that. Log-in autostart entries
  (`~/.config/autostart`) start with the session.
- Updates of Neo98 are not offered in the session: they would lack it.

## Inside

| Part | Does |
|---|---|
| `tools/memphix/memphix-session` | starts the host, restarts the host after a crash |
| `tools/host_desktop_linux.h` | the Linux half: the X11 window manager, tray items over D-Bus, Start menu links, keys |
| `tools/host_devices/desktop.c` | `MEMPHIX.EXE`, the Windows half: a window around each Linux window, Alt+Tab, tray icons, menus |
| `AH_IOCTL_DESKTOP` in `src/host_devices_abi.h` | the records the halves exchange |

Windows draws its desktop in one X11 window at the bottom. Each Linux window lies
over the client area of its window there, cut (XShape) to the part that Windows
says is visible, so menus and other windows cover it. Place, size, order and
focus are read from USER every frame and stored nowhere else.

`python3 tools/test_desktop_session_host.py` tests all of it on a copy of an
installed drive C:.
