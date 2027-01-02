# The session, the login screen and the display

## Session (`session/supervisor.c`)

- Startup order: XP logon screen → WM → tray → notify → fcitx5 → prefix update (`w4w stage`) → proxy → XP shell.
  - Before fcitx5, the supervisor stops the IBus that the Ubuntu login (im-config) started. fcitx5 would stop IBus later, but until then the two compete for the CPU, and fcitx5 waits for IBus to release the XIM (X Input Method) name.
  - After the desktop appears, the supervisor starts the non-urgent things (the Start menu of Linux apps, the network drive watcher, sharing, My Network Places) a few seconds apart. The earlier Python programs took 1 to 2 seconds each on an Atom.
- The supervisor and the watchers that run for the whole session are C programs (`session/*.c`; `bridge-wm/build.sh` builds them into `.local/bridge`).
  - The supervisor uses a few MB and reaps finished child processes immediately.
  - The watchers are Linux notifications (`notify.c`), USB memory sticks (`removable.c`), My Network Places (`network-places.c`), network drives (`netdrive-watch.c`), Linux apps (`linux-apps-watch.c`), the polkit agent (`polkit-agent.c`), and logind lock and sleep (`logind-watch.c`). Each uses a few MB.
  - The lock screen that waits so that it can appear at once is also C (`greeter/xp-lock.c`; it draws with `greeter/welcome.c`, the same code as the logon screen).
  - The logon screen, the lock screen, the administrator password screen and the tool that creates the cursor theme are also C (`greeter/*.c`).
  - Prefix updates (`w4w stage` and the others for each shell) are done by the Go program `w4w`. No Python runs inside the session.
- At logoff, `session/logoff.c` also terminates the other processes of that logind login session (for example Linux programs started from Startup). It does this only when run by the session's own supervisor.
- When a full-screen game changes the screen mode and the taskbar disappears temporarily, the supervisor waits up to 10 seconds (it does not restart the shell).
- The supervisor regards startup as successful when the taskbar appears. If the XP shell or the proxy crashes, the supervisor stops Wine and starts again.
- After 3 failures in 120 seconds, the supervisor shows that Windows version's blue screen (`yesterdesk-shared/screen/stop-screen.cpp`, `stop-screen`) and ends the session when a key is pressed.
  - The same happens when the session cannot be started (no settings, another session is running, the prefix cannot be switched) and when the WM crashes repeatedly.
  - The blue screen uses neither Wine nor the WM. If it cannot open the display, it writes the reason to standard error.
  - The text is what `w4w extract*` wrote into `.local/assets*/stop.txt` from the messages of `ntoskrnl.exe` on the installation media. Without that file, the screen uses its own text.
  - The stop codes are: `C000021A` for the shell and the WM, `6F` for another session, `74` for settings, `75` for a copy failure, and `7B` for not set up.
- Pressing F8 on the screen shown after a shell crash starts Wine's standard explorer and xterm in a separate prefix that uses no XP DLLs (for recovery). In this case the supervisor unsets `YESTERDESK_NT_EXTERNAL_SHELL` and `YESTERDESK_NT_SHELL`, which gives unmodified Wine behavior where the patches' changes do not take effect.
- On Windows 7, the prefix may lack a display language (MUI, Multilingual User Interface) that matches the session locale (for example `en_US.UTF-8` with a prefix from Japanese media). In that case the supervisor writes this to the log before startup and shows the reason and the usable locales on the blue screen.
- At XP logoff or shutdown (the patch `user32-external-session-request` writes the request to a file), the supervisor shows the logoff screen and ends the session. For shutdown and restart, it runs `shutdown_command` or `reboot_command` from `session.json`.
- Environment:
  - The supervisor puts the session's Wine at the front of `PATH` for Wine and Linux apps.
  - It sets the Japanese input variables (`XMODIFIERS` and others).
  - It sets the font configuration (`linux_font` fontconfig). The size comes from the Windows message font, serif is Times New Roman, and monospace and xterm are Lucida Console. Whether fonts are smoothed also follows the Windows setting.
  - It sets the DPI (dots per inch) settings (see "DPI" below) and the cursor theme.
  - `session/shells.c` assembles the variables for Wine programs (prefix, opt-ins such as `YESTERDESK_NT_EXTERNAL_SHELL`, `WINEDLLOVERRIDES`, locale). The supervisor and `yesterdesk-nt-wine` (`session/wine.c`, installed into `~/.local/bin`) use it.
  - `yesterdesk-nt-wine` makes Windows programs started from outside the session look and behave the same as in the session (without the opt-in they get Wine's standard look). Inside the session it just starts `wine`.
  - `YESTERDESK_NT_FOLDER_SHELL` is the name of the shell's explorer. A folder that Wine's `explorer.exe` opens (`explorer C:\PATH`, that is `explorer C:\path`, and similar) is handed to a shell window (`explorer-external-folder-shell`; for any of the XP, ReactOS and Windows 7 shells).
  - `control` and `control printers` also open the shell's Control Panel and "プリンタと FAX" (Printers and Faxes) (`control-external-shell-folders`; XP and ReactOS).
- The supervisor does not wake up periodically (it checks once per second only while it waits for the taskbar during startup).
- Logs are written to `~/.local/state/yesterdesk-nt/`. At each startup the previous log is renamed to `*.log.1`.
- By default the Wine log contains only errors (`WINEDEBUG=+timestamp,fixme-all`; all Windows programs of the session inherit it). To investigate, select Wine channels with `"debug"` in `session.json` (for example `"+timestamp,+seh,+loaddll"`).

## Login screen (`greeter/`)

- `xp-greeter` (`greeter/xp-greeter.c`) is a LightDM greeter. It reads images and strings as PE (Portable Executable) resources from the user's XP logonui.exe, msgina.dll, winlogon.exe and others (it does not run their code). `greeter/welcome.c` draws the screen with cairo and Pango.
- The greeters also run under YesterDesk's own login manager, which starts them with a socket in place of LightDM (`../../../yesterdesk-shared/login/LOGIN-SCREEN.md`).
- If a required file is missing, `xp-greeter` switches to the ordinary greeter (lightdm-gtk-greeter) before it connects to LightDM.
- The XP screens during logon and logoff are shown inside the session by `xp-splash` (`greeter/xp-splash.c`). Until the shell starts, it is the screen with only the large "welcome" that XP shows during startup. If the greeter is not installed, `xp-splash` draws from `.local/assets` of this checkout.
- Windows 7 uses `w7-splash`, Windows 2000 uses `w2k-splash`, and ReactOS uses `ros-splash`. Each draws from the original files of the prefix.
- `greeter/cursors.c` (`.local/bridge/cursor-theme`) creates the XP cursors as an X cursor theme (`yesterdesk-nt-xp`) from the user's user32.dll.
  - The session passes the theme to Linux apps with `XCURSOR_THEME`, and also passes it to GTK through XSETTINGS (`session/xsettings.c`; `Gtk/CursorThemeName`).
  - GTK gives the cursor theme in the user's `~/.config/gtk-3.0/settings.ini` (written by KDE Plasma and others) priority over `XCURSOR_THEME`, but XSETTINGS has priority over that file.
  - If another XSETTINGS manager exists, the session leaves the job to it.
  - The ReactOS and Windows 7 shells do the same.

## DPI

- As in XP, the DPI is set by `HKCU\Control Panel\Desktop\LogPixels` of the prefix (`w4w display --dpi`).
- The XP shell and Wine apps draw themselves at that DPI (the patch `win32u-external-xp-dpi` makes them system DPI aware).
- The XP and Windows 2000 shells use the HKLM `LogPixels` chosen in "画面のプロパティ" (Display Properties) first, as Windows does. `dpi_prefix` of the supervisor reads in the same order.
- The supervisor passes the same value to Linux apps (`session/dpi.c`). It sets `Xft.dpi`, the fontconfig dpi, `XCURSOR_SIZE`, and, at 192 or higher, also GTK's `GDK_SCALE`.
- The accounts on the XP Welcome screen scroll when there are more than fit between the top and bottom bands (Luna scroll bar, wheel, arrow keys; measured on a real machine with 800x600 and 15 users). Names that do not fit are cut with "...".
- Hibernate on the logon screen appears when logind answers that it can hibernate. As on a real XP machine, on XP "スタンバイ" (Stand By) in "コンピュータの電源を切る" (Turn off computer) becomes "休止状態" (Hibernate) while Shift is held (from the start if standby is not possible). The H key also selects it.
- In the same place (X resources), the supervisor adds Ctrl+Shift+C (copy) and Ctrl+Shift+V and Shift+Insert (paste) to xterm. The reason is that xterm used only the X PRIMARY selection and could not exchange text with Windows programs. An `XTerm*VT100.translations` that the user defined takes priority.
- The DPI of the Welcome screen is set by `dpi` in `/etc/yesterdesk-nt/greeter.json` (in XP, too, this is a machine-wide setting).

## Font smoothing (ClearType)

- XP's "Smooth edges of screen fonts" choices, "標準" (Standard) and "ClearType", are set by `FontSmoothing` and `FontSmoothingType` (1 or 2) in `HKCU\Control Panel\Desktop` of the prefix (`w4w display --font-smoothing`). The default is "標準" (Standard), as in XP.
- With ClearType, the patch `win32u-external-cleartype` draws the text of the XP shell and Wine apps with the same method as XP. Sizes that have embedded bitmaps, such as those of MS UI Gothic (up to 22 pixels), do not become ClearType, as in XP.
- With ClearType, the supervisor also tells Linux apps to render with RGB subpixels (`session/dpi.c`; `Xft.rgba`, fontconfig `rgba`).
- Without ClearType ("標準" (Standard), or smoothing off), no font is smoothed in Linux apps, whoever made the font. The lock screen and the permission prompt do the same: the supervisor sets `YESTERDESK_NT_SMOOTHING=0` for them. Windows programs follow Windows' own setting, so "標準" still smooths their large text, as in XP.
- Linux apps get the shell's message font for `sans-serif`, `Sans`, `system-ui` and the fonts of other desktops (Cantarell, Adwaita Sans, Ubuntu).
- A changed setting takes effect for programs started after the change. Also when "標準" (Standard) is selected, the prefix setting takes priority over the fontconfig (subpixel order) of a session that logged on with ClearType (patch `win32u-shell-standard-smoothing`). The running shell and Linux apps change from the next logon.
- The Welcome screen does not change.
