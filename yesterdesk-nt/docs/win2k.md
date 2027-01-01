# The Windows 2000 shell (prototype)

The Windows 2000 shell session extracts Windows 2000 Professional's `explorer.exe` and the DLLs around it from the user's Windows 2000 SP4 (Service Pack 4) installation media, and runs them in place of the XP shell. The Windows 2000 session runs on the same Wine, the same bridge (WM (window manager), proxy windows, tray) and the same supervisor as the XP shell.

The Windows 2000 session takes over yuyukkuri's PR (pull request) #14 (the Windows 2000 shell). The work was moved over to fit the current master's structure (C session, one patch series, and switching with `YESTERDESK_NT_SHELL=win2k`). Extraction (`w4w extract-win2k`), the Wine prefix (the Wine configuration directory; `w4w win2k`, `prefix/win2k-defaults.c`) and many of the Wine patches are based on the PR's versions.

```sh
scripts/setup.sh --shell win2k --media <Windows 2000 SP4 ISO or installed WINNT folder> [--greeter]
```

The user selects the session "**Windows 2000 Shell (Wine, X11)**" on the login screen. If other shells are also installed, their sessions are listed together. With `--greeter`, the LightDM login screen becomes the Windows 2000 logon screen, and logging on there goes directly into the Windows 2000 shell (see "Logon screen and lock" below).

## Installation media

- Use a Windows 2000 Professional SP4 (with SP4 integrated) ISO, or an installed Windows folder.
- `w4w extract-win2k` expands the compressed files in `I386`, and uses the names in `TXTSETUP.SIF` and `LAYOUT.INF` to extract into `.local/assets-win2k` only what the shell uses.
- `w4w extract-win2k` downloads nothing.
- The media determines the language (Japanese and English).

Media with an unofficial extended kernel integrated cannot be used. The updated DLLs import DLLs that are not on the media (such as `SETUPXPI.dll`), and registration fails while the prefix is being created.

## What works now

- Desktop, taskbar, Start menu (Programs, Administrative Tools, Settings, Search, Run, Shut Down), Quick Launch, folder windows, and My Computer.
- Control Panel applets (Display, Mouse, Regional Options, System, Power Options and others):
  - The applets run on Windows 2000's shell32 (Wine `rundll32-shell32-entry-points`).
  - In Power Options, "モニタの電源を切る" (Turn off monitor) and "システム スタンバイ" (System standby) take effect on Linux, as in XP (Wine `kernelbase-win2k-console-session`, `dlls-power-options-to-linux`).
- Settings that reach Linux:
  - Date, time and time zone (Wine `dlls-date-time-to-linux`).
  - Computer name ("プロパティ" (Properties) of "ネットワーク ID" (Network Identification) in "システムのプロパティ" (System Properties)). The setting changes the Linux hostname and asks for administrator permission (Wine `dlls-computer-name-to-linux`).
  - Screen resolution.
  - Mouse and keyboard.
  - Power options.
  - Volume: "ボリューム コントロール" (Volume Control) and "サウンドとマルチメディア" (Sounds and Multimedia) show and change the Linux volume and mute (Wine `dlls-sound-volume-to-linux`).
- Mouse pointer designs: the 8 pointer schemes of Windows 2000. Selecting a scheme also changes the pointers of running programs immediately (Wine `user32-win7-pointer-scheme`).
- Screen savers and their preview (Wine `winex11-external-screen-saver-setting`, `win32u-win7-other-process-children`):
  - The session has the 10 screen savers that Windows 2000 Setup installs (3D Maze, 3D Pipes, 3D FlowerBox and others), taken from the media.
  - Drawing of 3D Pipes uses Wine `opengl32-single-buffered-front-present`.
- "デザイン" (Appearance) in "画面のプロパティ" (Display Properties):
  - The tab offers the 36 color schemes of Windows 2000 (from Setup's `hivedef.inf`).
  - The preview is drawn in the selected scheme (Wine `win32u-sys-colors-temp`).
  - Applying a scheme also changes running programs, such as the taskbar and desktop, immediately (Wine `win32u-win7-reload-sys-colors`).
  - The default "Windows スタンダード" (Windows Standard) scheme shows no language warning (Wine `win32u-enumerate-linked-charsets`).
  - The font of the Japanese color schemes stays Tahoma (8 points) in `hivedef.inf`. Tahoma becomes a small, different typeface in Wine. The session therefore uses MS UI Gothic 9 points, the same as the Japanese default in the same `hivedef.inf`.
  - Visual effects are the Windows 2000 default (menu bar that is not flat).
- In "ファイル名を指定して実行" (Run), `control` and `control printers` open the Windows 2000 Control Panel and Printers folder, and `control desk.cpl` and similar commands open Windows 2000 applets (Wine `control-external-shell-folders`).
- The following behave the same as in XP: minimize and maximize animation (Wine `user32-external-xp-caption-animation`), Briefcase (Wine `ntdll-external-xp-readonly-folders`), and not creating files with stream names (Wine `ntdll-external-xp-no-stream-files`).
- Explanations of dialog controls: right-clicking a control and choosing "ヘルプ" (Help), or pressing F1, shows the explanation from the media's help files (`windows\help`) in a balloon (Wine `user32-winhlp32-context-popups`, the same as XP).
- "ユーザーとパスワード" (Users and Passwords):
  - The applet shows Linux users and groups (Administrators are administrators such as sudo users).
  - Adding, deleting, full name and description, group membership and password setting reach Linux (the session asks for administrator permission).
  - The applet uses the same mechanism as XP's "ユーザー アカウント" (User Accounts): the account provider of Wine `netapi32-local-accounts` and `session/account.c`.
- The "ハードウェア" (Hardware) tab of Mouse and Keyboard: the tab shows the Linux mouse and keyboard as devices matched against the media's msmouse.inf, keyboard.inf and input.inf, and also opens their properties (General, Driver) (Wine `setupapi-input-devices`, the same as XP).
- "ネットワークとダイヤルアップ接続" (Network and Dial-up Connections), reached from Control Panel, "設定" (Settings) in the Start menu, and "通信" (Communications) in Accessories:
  - Linux Ethernet and wireless interfaces are listed as "ローカル エリア接続" (Local Area Connection) (Wine `setupapi-win2k-connection-name`).
  - "状態" (Status) shows connection time, speed and byte counts (Wine `ndis-query-selected-stats`).
  - The connections offer "無効にする" (Disable) and "有効にする" (Enable).
  - "プロパティ" (Properties) shows Windows 2000's default components (Client for Microsoft Networks, File and Printer Sharing, TCP/IP, from the media's INF files).
  - The TCP/IP IP address and DNS (Domain Name System) settings show the Linux values, and changes reach Linux (NetworkManager) (the same as XP: Wine `setupapi-reactos-network-adapters`, `setupapi-win7-network-components`, `setupapi-xp-network-adapters`, `netman-xp-connections`).
  - Windows 2000's own policies (`NC_ShowSharedAccessUi`, `NC_NewConnectionWizard`) hide connection sharing and the creation of new (dial-up) connections.
- Private Character Editor (Accessories), the editor for user-defined characters (EUDC):
  - The editor can save drawn characters (`EUDC.TTE`), and the characters also appear inside text in other programs (Wine `gdi32-eudc`, `win32u-eudc-glyph-substitution`, and the PR's `gdi32-uniscribe-fallback-baseline`, `user32-mui-icons`, `uxtheme-v4-documentation`).
  - The XP and Windows 7 sessions have the same.
- Network drives:
  - "ネットワーク ドライブの割り当て" (Map Network Drive), in the Windows 2000 dialog, connects Samba shares (the same `linuxnp.dll` and gvfs as XP, and Wine's `mpr-persistent-connections`, `mpr-external-connect-dialogs`, `credui-credential-control`, `mpr-network-browsing`).
  - "切断" (Disconnect) in the drive's right-click menu removes a drive.
  - The session reconnects "ログオン時に再接続する" (Reconnect at logon) drives at logon, and removes them while the other end does not respond (`netdrive-watch`).
  - There is no list dialog for "ネットワーク ドライブの切断" (Disconnect Network Drive) in "ツール" (Tools). Windows 2000's mprui.dll has no function in a form that Wine can call.
- My Network Places: the session places shortcuts to computers on the LAN that have shares (the same `network-places` as XP; Avahi).
- Web view: Windows 2000's mshtml.dll renders the left pane of folder windows (description, related items, pie chart of drive capacity). Only w2k-explorer.exe loads the media's HTML engine; other programs have no mshtml.
- Explorer bars: the media's Internet Explorer 6 shdocvw.dll provides "フォルダ" (Folders, the folder tree), "お気に入り" (Favorites) and "履歴" (History, with entries such as "今日" (Today)).
- Search:
  - Search covers file names and contained text, the search results folder, and computer search.
  - The user starts it from "検索" (Search) in the Start menu, F3, or "検索" (Search) in a folder window.
  - The class and menu registrations come from the registration data of the media's shell32.dll, browseui.dll and shdocvw.dll.
  - Text search looks for the string in the raw file content, as on a real machine. It therefore does not find words in UTF-16 text or words split by tags in HTML.
- File types:
  - The session adds extensions that Wine does not register, from the registration data of the media's HIVECLS.INF and mshtml.dll.
  - The session does not change associations already in the prefix. It replaces Wine's English type names with the Windows 2000 names.
  - Among images, BMP opens in Paint, TIFF in Imaging, and GIF, JPEG and PNG in the Linux default application, the same as Web pages.
  - Audio and video open in Windows Media Player.
- The "効果" (Effects) tab of Display Properties (desktop icons, visual effects), and "アダプタ" (Adapter), "モニタ" (Monitor) and "トラブルシューティング" (Troubleshoot) under "詳細" (Advanced) of "設定" (Settings) (Windows 2000's plustab.dll, deskadp.dll, deskmon.dll, deskperf.dll).
- "フォント サイズ" (Font size) under "詳細" (Advanced) of "設定" (Settings) in Display Properties:
  - The choices are "小さいフォント" (Small Fonts) and "大きいフォント" (Large Fonts) (from the media's font.inf).
  - Changing the size asks "既存のファイルを使いますか?" (Use the existing files?), as Windows 2000 does (Wine `setupapi-win2k-disk-prompts`).
  - From the next logon, title bars, menus, fonts and system fonts (120 DPI (dots per inch) bitmap fonts) are the same as at 120 DPI on a real machine (Wine `win32u-external-xp-dpi`, `setupapi-addreg-view-flags`).
- The size grip in the corner of scroll bars (same shape as Windows 2000). Dragging the grip resizes the window (Wine `win32u-scroll-corner-size-grip`).
- AutoPlay:
  - The session runs autorun.inf on CDs and disk images, as Windows 2000 does.
  - There is no dialog.
  - Shift skips it. It obeys the CD-ROM bit of NoDriveTypeAutoRun and the Autorun value of the Cdrom service.
  - `autoplay.exe --watch` does this. Windows 2000's Explorer does not pick up AutoRun from Wine drives.
- Sharing:
  - The "共有" (Sharing) tab of folders and drives (Windows 2000's ntshrui.dll) creates and removes Samba shares (the same `linuxshare.dll` and `smb-share` as XP; Wine `netapi32-local-shares`, `hnetcfg-no-firewall-services`, `advapi32-effective-rights`).
  - A new share grants Everyone read access, as in XP.
- Notification area (all with the same defaults as Windows 2000):
  - The volume icon of Windows 2000's stobject.dll: clicking it gives volume and mute, which reach the Linux volume (Wine `winmm-preferred-device-init`).
  - The power icon: shown when there is a battery, or when "アイコンをタスク バーに常に表示する" (Always show icon on the taskbar) is on.
  - The network connection icon: controlled by the connection's "接続時にタスク バーにアイコンを表示する" (Show icon in taskbar when connected). Toggling the option adds or removes the icon immediately (Wine `netman-xp-connections`).
- Also working:
  - Startup and shutdown sounds (Windows 2000's "Windows の起動" (Start Windows) and "Windows の終了" (Exit Windows); logoff also plays "Windows の終了").
  - Message box sounds (Wine `message-beep-sound-scheme`, `winmm-expand-sound-paths`).
  - Input languages (Wine `win32u-external-input-languages`).
  - A Start menu of Linux applications.
  - `yesterdesk-nt-wine` from outside the session.

## Logon screen and lock

All of these screens read Windows 2000's `msgina.dll` dialogs (templates, banner bitmaps, strings) and the strings of `winlogon.exe` at run time, and draw them in C (`greeter/w2kdialog.c`). The layout and fonts follow the rules that yuyukkuri measured on a real Windows 2000 in PR #14 (`greeter/w2kdialog.py`), ported to C. The logon, shutdown, please-wait, Windows Security and logoff dialogs are identical to the PR's Python rendering down to 1 pixel.

- **Logon screen** (`greeter/win2k-greeter.c`, `greeter/install.sh --win2k`):
  - The "Windows へログオン" (Log On to Windows) dialog appears from the start.
  - The name of the user who last logged on from this screen is filled in, and the user can type in the password field.
  - "オプション" (Options) expands the dialog, and "シャットダウン" (Shutdown) offers shutdown, restart and standby (hibernation).
  - A wrong password shows msgina's message.
  - With `"ctrl_alt_del": true` in `/etc/yesterdesk-nt/win2k-greeter.json`, the greeter first shows "Ctrl+Alt+Del キーを押してログオンしてください" (Press Ctrl+Alt+Del to log on). The default is not to show it (the same as Windows 2000 with DisableCAD).
- **Startup and shutdown screens** (`greeter/w2k-splash.c`): the "お待ちください..." (Please wait...) dialog, with a moving band, shows "個人設定を適用しています..." (Applying your personal settings...), "ログオフ スクリプトを実行しています..." (Running logoff scripts...), "設定を保存しています..." (Saving your settings...) and "Windows をシャットダウンしています..." (Windows is shutting down...).
- **Screen lock** (`greeter/shell-lock.c --shell win2k`): Win+L, the screen saver and resume from sleep show "コンピュータのロック" (Computer Locked). Ctrl+Alt+Del then shows "コンピュータのロックの解除" (Unlock Computer). The password is the Linux password.
- **Ctrl+Alt+Del** (`greeter/win2k-security.c`): inside the session, Ctrl+Alt+Del shows "Windows のセキュリティ" (Windows Security). The dialog offers Lock Computer, Log Off, Shut Down (log off, shut down, restart), Change Password (`passwd` in a terminal) and Task Manager (the Windows 2000 one).
- **Administrator permission** (`greeter/permission-w2k.c`): Windows 2000 has no such dialog. The project therefore uses its own layout, built from msgina's band and the Windows 2000 classic look.

The two dialogs shown while locked (Computer Locked, Unlock Computer) and the permission dialog have not been measured, because no Windows 2000 machine is available to the project. Their layout is inferred from msgina's templates and the PR's rules (Unlock Computer is the collapsed form without the domain and "オプション" (Options)). No English media is available to the project, so the English rendering has not been checked.

## Not there yet

- The file association for MIDI files (`.mid`). Wine's DirectShow, which Windows Media Player uses, cannot read MIDI, so the session does not register the association.
- The window that opens font files such as `.ttf` (`fontview.exe`).
- The "Web" tab of Display Properties (shell32's DeskHtmlExt). Registering the tab replaces the "背景" (Background) tab with shell32's version, as in Windows 2000. That "背景" tab does not appear, so the session does not register DeskHtmlExt.
- The PR's Windows-2000-only differences in character advance widths (the PR's `comctl32-propsheet-frame-own-context`, `user32-set-display-config`) and synthetic bold (`win32u-external-xp-simulated-bold`). XP uses the same values as Wine. The Windows-2000-only differences cannot be verified without a Windows 2000 machine, so the project has not included them.

This import does not include the PR's improvements to X11 as a whole or the parts that run as root (Plymouth, audio permissions, settings helpers).
