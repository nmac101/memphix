# How it works

This document explains which components make up yesterdesk-nt and how they connect. [design.md](design.md) explains why yesterdesk-nt is built this way.

## Overall flow

```text
Display manager (LightDM)
 └─ session/supervisor.c ……………… starts and watches the session
      ├─ bridge-wm/wm.c ……………… X11 window manager (WM)
      ├─ bridge-wm/tray.c ……………… broker for Linux tray icons
      ├─ session/notify.c ……………… broker for Linux notifications (libnotify)
      ├─ fcitx5 …………………………… Japanese input
      ├─ proxy.exe (on Wine) ……… proxies for Linux windows, and the XP frames
      └─ xp-explorer.exe (on Wine) … the XP shell (explorer.exe extracted from the ISO)
                    ↑ ↓  files in the IPC directory (WM ⇄ proxy ⇄ tray and notify)
```

The preparation stage creates the following things. Each subsection describes one component and its role.

### `w4w extract`

- `w4w extract` extracts only the needed files from an ISO (or from an XP Windows directory) into `.local/assets`. It does not use the network.
- If the installation media is not XP SP3 (Service Pack 3), `w4w extract` detects this from the file versions of explorer.exe and shell32.dll and stops without writing anything. `w4w media --check` does the same.
- `w4w media` determines the XP language (Japanese or English) from the language of the shell32.dll resources.
- For the English edition, `w4w extract` also extracts the fonts that exist only in the English edition.
- The group `locale` holds `locale.nls`, `kernel32.dll` and `netmsg.dll`. Setup makes the regional data of the prefix from `locale.nls` (`w4w/internal/regional`). It places the other two as `C:\xp\messages.dll` and `C:\xp\netmsg.dll`, and Wine reads only their system messages (patches `ntdll-external-locale-data` and `kernelbase-external-system-messages`).
- XP in any other language is treated as the English edition (this is untested).

### `wine/build.sh`

`wine/build.sh` fetches Wine 11.0, applies `wine/patches/`, and builds it ([patches.md](patches.md)).

### `w4w create`, `w4w stage`

- `w4w create` and `w4w stage` create the Wine prefix for XP and install the XP DLLs, the COM (Component Object Model) registrations and the registry settings (registry profile).
- The settings follow the XP language:
  - Japanese edition: the MS UI Gothic font profile, and "MS ゴシック" (MS Gothic) for the console.
  - English edition: Classic Tahoma, Microsoft Sans Serif for MS Shell Dlg, and Terminal for the console.
- The language is recorded in `language` in `xp-shell.json`.

### `bridge-wm/build.sh`

- `bridge-wm/build.sh` builds the Linux programs (window manager, supervisor and others) and the Win32 helper programs (proxy.exe and others) into `.local/bridge`.
- `bridge-wm/build.sh` leaves a mark of the sources it built from in `yesterdesk-nt-sources`. `setup.sh` does not rebuild if the mark is the same.
- Each release attaches the bundle made by `scripts/bridge-package.sh` (Debian 13, amd64 and arm64).
- The `setup.sh` of that tag uses the bundle after it confirms with `ldd` that the libraries are all present.

### `w4w extras`

- `w4w extras` installs into the XP session prefix the additions that come from XP Explorer of [AshesTom's fork](https://github.com/AshesTom/yesterdesk-nt): the XP icons in the notification area, Display Properties, sounds, Internet Explorer 6, Windows Media Player 9 and others.
- `w4w extras` installs them with that fork's prefix creation code (`w4w/internal/xpprefix`).
- XP creates the color schemes of Display Properties (New Schemes) at the first logon. Here `w4w xp-schemes` creates them from HIVEDEF.INF on the ISO and from themeui.dll.
- When the additions change, `VERSION` is raised and setup.sh installs them again.

### `w4w shared`

`w4w shared` swaps the shell part of the prefix that all shells share (`.local/shared`).

How `use` works:

- `use` compares three things: the template of the previous shell, the template of the next shell, and the current content. It changes only the places where the two templates differ.
- `use` compares the registry as .reg files while wineserver is not running.
- Values and files in the shell part that the user changed are saved in `.yesterdesk-nt/layers/SHELL` (one folder per shell). `w4w shared` restores them when the user returns to that shell.
- If `use` stops partway, the next run continues from `plan.json`.
- `use` checks the required free space before it changes anything.
- A file extension association that an app has taken is carried over to every shell for as long as the app exists.
- A visual style that the user added to `windows\Resources\Themes` belongs to the shell in which the user added it, because it would otherwise appear in the list of another shell. When the shell is switched, `w4w shared` moves the style to `.yesterdesk-nt/stash/SHELL` (per shell) and restores it when the user returns.
- `Documents and Settings` in the Windows 2000 template is read as `users`.

How `later` and `prepare` work:

- `later` and `prepare` import apps, files and settings once from the per-shell prefixes of earlier versions.
- `later` and `prepare` also import added visual styles and wallpapers (`windows\Resources`, `windows\Web`).
- Earlier versions excluded visual styles and wallpapers. For a prefix whose import was completed with such a version, only visual styles and wallpapers are imported afterwards.

`.update-timestamp`:

- `w4w shared` does not treat `.update-timestamp` as a shell file. Every `use` sets it to the template's value, because the Wine part of the shared prefix and the shell registrations on top of it come from the template.
- `w4w shared` does not run `wineboot -u` here.
- `use` also replaces a time written by another Wine or by a previous session. It keeps only a `disable` set by the user.
- When Wine updated this prefix by itself, it wrote registrations: classes of the shell DLLs, their names, and interface proxies. `w4w shared` does not regard these as user changes and reverts them to the template's values (`wineClass` in `registry.go`).

Order in the supervisor: at the start of a login, the supervisor takes `.yesterdesk-nt/session.lock`, stops any Wine left by the previous session, calls `use`, updates the shell (`stage`), and then calls `prepare`.

### `w4w wine-install`

- `w4w wine-install` replaces `.local/wine-install` without taking it away from a running session.
- If `.local/wine-install` is in use (a wineserver from it is running), the new Wine waits in `.local/wine-install.next`. The start of the next login (`session/supervisor.c`) or the next `setup.sh` swaps it in.
- The XP additions (`w4w extras`) stop the Wine of the prefix. Therefore, if a session is running, `setup.sh` places `.additions-pending`, and the next XP login installs the additions with `scripts/xp-additions.sh`. The log is `additions.log`.

### `w4w wine-hold`

- When the `.update-timestamp` of the prefix that the session uses is not the time of the current Wine's `wine.inf`, `w4w wine-hold` sets it to `disable:w4w-update`. This stops Wine from updating the prefix by itself.
- Reason: if Wine updates the prefix during a session, Wine asks to install Wine Mono (on XP, "Add or Remove Programs" opens) and overwrites the shell registrations with Wine's own (on ReactOS, the desktop and the taskbar no longer appear).
- Updating is the job of `stage` (which registers the shell again after the update) and of `w4w shared` (which installs the template's part). `w4w wine-hold` is a safeguard for the case where the prefix is still old after them.
- After `stage` and `shared prepare`, and before the session's first Wine program (the proxy and the shell), the supervisor calls `w4w wine-hold` only if the prefix is old. The check is `session/prefix-update.c`, shared with `yesterdesk-nt-wine`.
- The `stage` or `w4w shared` of the next login updates the prefix.
- `yesterdesk-nt-wine`, started from outside the session, also calls `w4w wine-hold` when the prefix is old.

## How the XP shell is run

- XP's `explorer.exe` is placed under the name `C:\xp\xp-explorer.exe`. This makes it a separate process from Wine's own explorer (which manages the desktop).
- AppDefaults makes **only the xp-explorer.exe process** use XP's (native) shell32, browseui, shdocvw, shlwapi, comctl32 and other DLLs. Other Wine apps keep using Wine's DLLs.
- Many of the Wine patches take effect only when the environment variable `YESTERDESK_NT_EXTERNAL_SHELL` is set (opt-in, [patches.md](patches.md)).
- The prefix is 64-bit (WoW64, Windows 32-bit on Windows 64-bit). The XP DLLs are placed in `syswow64`. The COM registrations for the XP shell are written only to the 32-bit side.
- The ReactOS shell (`C:\ros\ros-explorer.exe`) and the Windows 7 shell (`C:\w7\w7-explorer.exe`, 64bit) run in the same form from dedicated templates ([reactos.md](reactos.md), [windows7.md](windows7.md)).
- `shell` in session.json selects the shell. The supervisor uses the `stage` for that prefix (`w4w reactos`, `w4w win7`).
- For the Windows 7 shell, `YESTERDESK_NT_SHELL=win7` is also set. The proxy then gives each Linux window an AppUserModelID per `WM_CLASS`; the Windows 7 taskbar groups buttons by this ID.
- For an app that is in the Start menu, the proxy also attaches the jump list title and icon and the command of the pinned button (`relaunch.tsv` of `linux-apps.c`).

## Parts of this document

- [architecture/windows.md](architecture/windows.md): Windows on the screen. The window manager, its Win32 proxy, the files between them, frames, icons, keys, programs that hang.
- [architecture/tray-and-notifications.md](architecture/tray-and-notifications.md): Tray icons and notifications. Tray icons of Linux programs, balloons, the Yesterdesk icon.
- [architecture/session.md](architecture/session.md): The session, the login screen and the display. The supervisor, logon and lock screens, DPI, font smoothing.
- [architecture/linux-programs.md](architecture/linux-programs.md): Linux programs in the session. Desktop services, themes, the Start menu, Windows Update, control by an AI model.
- [architecture/linux-settings.md](architecture/linux-settings.md): Windows' settings that change Linux. Which page of the Control Panel sets what on Linux, and how.
- [architecture/lunaticos-features.md](architecture/lunaticos-features.md): Features that came from LunaticOS. What each one does and where it is.
