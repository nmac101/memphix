# Tray icons and notifications

## Tray icons (`bridge-wm/tray.c`)

`tray.c` is a resident program written in C (GIO, GdkPixbuf, libxcb), built into `.local/bridge/tray`. A Python version with the same behavior (`tray.py`) preceded it. `tests/tray_host.py` checks it with its own StatusNotifierItem (SNI) and XEmbed icons.

- **StatusNotifierItem**:
  - The tray program owns `org.kde.StatusNotifierWatcher` on the session bus and writes registered icons to `tray.tsv` and `tray-ID.argb`.
  - libappindicator applications register with an object path (`/org/ayatana/NotificationItem/...`), so in that case the tray program uses the sender's unique name and the path.
  - The tray program reads the right-click menu from `com.canonical.dbusmenu` and writes it to `menu-ID.tsv`.
  - So that notifications can be attached to the application's tray icon, the tray program also writes the application's process (`GetConnectionUnixProcessID`) and the SNI `Id` and `IconName` to `tray-ids.tsv`.
  - If another watcher exists and it is the yesterdesk-nt tray of an ended session (nobody holds `proxy.lock` and the `supervisor.pid` process is gone), the tray program takes over the name and re-registers the registered items. If the watcher is the desktop's watcher or the tray of a still running yesterdesk-nt session, the tray program does nothing. `tests/tray_takeover.py` checks this.
  - The tray program itself also exits after 30 seconds with neither a proxy holding `proxy.lock` nor the supervisor of `supervisor.pid`, so that it does not leave behind the watcher of an ended session.
- **XEmbed**: if there is no other X tray, the tray program owns `_NET_SYSTEM_TRAY_S0`, puts the icon windows in an off-screen frame, and reads their images with Composite. For clicks, it injects real button presses with XTest.
- The proxy puts icons in the XP notification area with `Shell_NotifyIconW`. Patch `shell32-external-notify-icon` is what makes them arrive in a format that XP's Explorer can read.

## Notifications (`session/notify.c`)

`notify.c` is a resident program that owns `org.freedesktop.Notifications` (libnotify) on the session bus, built into `.local/bridge/notify`. It shows Linux applications' notifications as balloons in the shell's notification area. `tests/notifications.py` checks it.

- **Notification**:
  - The notify program writes the application name, summary, body, icon, actions, urgency and timeout of `Notify` to `notify.tsv`, `notify-ID.argb`, `notify-ID-image.argb` and `notify-ID.actions`.
  - It turns the markup of the body into plain text, and turns tabs and newlines into one space.
  - It separates the icon into the application's (`app_icon`, `desktop-entry`) and the notification's image (`image-data`, `image-path`), both as 32x32 W4I1.
  - It also writes `desktop-entry` and the sender's PID.
  - `replaces_id` keeps the same ID and gets a new number.
- **Balloon**:
  - The proxy shows notifications one at a time.
  - If a tray icon matches the sender's PID (or else `desktop-entry`, `Id`, `IconName`, tooltip), the proxy attaches the balloon to that application's icon. Otherwise it creates a temporary icon in the notification area and uses the application's icon for it.
  - Urgency becomes the balloon icon (information, none, error).
  - When another notification arrives, the proxy shows it after the previous balloon ends.
  - In Windows 7, the proxy makes the notification's image the balloon's large icon with `NIIF_USER|NIIF_LARGE_ICON` and `hBalloonIcon`.
  - A right click opens the action menu (for a temporary icon). A left click performs the `default` action (or, without one, only closes).
  - The timeout is paused while the menu is open.
  - A notification with critical urgency does not close automatically. When its balloon ends, the proxy keeps only the icon, shows any other notification that arrives first, and then shows the critical one again.
- **End**:
  - The timeout becomes a balloon of 1 to 30 seconds.
  - A timeout of 0 keeps the notification until it is closed (the balloon lasts 30 seconds).
  - The proxy reports balloon clicks and ends through `*.notify`, and the notify program emits `ActionInvoked` and `NotificationClosed` on the session bus (reason 1 is timeout, 2 is clicked or closed, 3 is `CloseNotification`).
- On a desktop that has another notification daemon, the notify program does nothing, the same as the tray bridge.
  The notify program exits after 30 seconds with neither a proxy holding `proxy.lock` nor the supervisor of `supervisor.pid`, so that it does not leave behind the notification name of an ended session.

## The Yesterdesk icon (`session/tray.c`)

This is the Yesterdesk icon in the notification area and its menu (`yesterdesk-tray.exe`). It is a Windows program, so the menu and dialogs have the look of that shell.

- The menu offers: opening programs; restarting Windows only (Linux programs stay open; the program informs the supervisor through `restart-windows` in the IPC directory); Ctrl+Alt+Del; microphone; MIDI sound set (DLS); log report; frame rate limit (patch `win32u-frame-limit`); screen refresh rate; mounting disk images; serial ports.
- `package.py` installs a udev rule (`../yesterdesk-9x/tools/yesterdesk/70-yesterdesk-serial.rules`) that lets the user at the computer use its serial and printer ports.
- The artwork is `yesterdesk-shared/tray/art.h`, the same as in yesterdesk-9x.
- While an LLM is operating, the icon becomes a robot with a blinking dot (registered message `YesterdeskBusy`).
