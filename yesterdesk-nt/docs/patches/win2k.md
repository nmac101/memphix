# win2k: Windows 2000 shell

These patches are for the Windows 2000 explorer and its DLLs (dynamic-link libraries). The project took them over from pull request (PR) #14 by yuyukkuri.

## `user32-win2k-system-icons`

Scope: Windows 2000 shell

user32: under the Windows 2000 shell, user32 reads the system icons from the Windows 2000 user32.dll (loaded as data from `C:\win2k\res\user32-win2k.dll`).

- user32 also uses those icons for the module-less resource numbers 100 to 105.
- explorer reads the Start button flag with `LoadImageW(NULL, 105)`.

## `user32-win2k-composed-icons`

Scope: Windows 2000 shell

user32: under the Windows 2000 shell, `CreateIconIndirect` does not use the alpha channel of a bitmap that is not a DIB (device-independent bitmap) section. Windows 2000 has no translucent icons.

Before:

- For a file type that has no registered icon, the Windows 2000 shell32 uses an icon that it draws itself: the program's small icon drawn on top of a sheet of paper.
- Only the part that shell32 drew got alpha.
- The paper became transparent, and folder icons were blank.

## `shell32-win2k-registered-folders`

Scope: Windows 2000 shell

shell32: under the Windows 2000 shell, `_SHRegisterFolders` creates the registered folders, not the default English paths.

Before: in a Japanese Wine prefix (prefix), an empty "Programs" folder appeared as an item in the Start menu.

## `shell32-win2k-profile-layout`

Scope: Windows 2000 shell

shell32, wineboot: under the Windows 2000 shell, shell32 and wineboot use the Windows 2000 profile layout.

- `%ALLUSERSPROFILE%`, `%PUBLIC%` and `%ProgramData%` are Documents and Settings\All Users.
- shell32 reads a folder that is missing from User Shell Folders (Administrative Tools) from Shell Folders.
- The session environment has ALLUSERSPROFILE and HOMEPATH `\`, and does not have LOCALAPPDATA.
- The Start menu shows the All Users items and Administrative Tools.

## `win32u-win2k-display-mode-fields`

Scope: Windows 2000 shell

win32u: under the Windows 2000 shell, each mode in the list from `EnumDisplaySettingsExW` has only the depth, size, display flags and refresh rate (1 if the refresh rate is unknown). With this, the "設定" (Settings) tab of the Windows 2000 "画面のプロパティ" (Display Properties) opens.

## `kernelbase-win2k-console-session`

Scope: Windows 2000 shell

kernelbase: under the Windows 2000 shell, `ProcessIdToSessionId` answers 0 for the console session (1 in Wine). Before Windows Vista, the console session is 0.

Before: the Windows 2000 "電源オプション" (Power Options) stops in CPL_INIT if the session is not 0, so it did not appear in Control Panel.

With this patch:

- Control Panel lists the power settings.
- The powrprof of `dlls-power-options-to-linux` saves the power settings.
- The session applies the power settings to Linux monitor power and standby, the same as with XP.

Source: PR #14 found the cause.

## `win32u-sys-colors-temp`

Scope: programs that call SetSysColorsTemp (Display Properties)

win32u, user32: user32 also passes the SetSysColorsTemp colors (`user32-sys-colors-temp`) to win32u. Until the program restores the colors, everything win32u draws in that process (DrawCaptionTemp, DrawEdge and so on) uses those colors, and brushes and pens of those colors.

Windows: Windows does the same.

Before: the sample title bar on the "デザイン" (Appearance) tab of the Windows 2000 "画面のプロパティ" (Display Properties) kept the colors in use instead of the selected color scheme.

## `setupapi-win2k-connection-name`

Scope: Windows 2000 shell

setupapi: under the Windows 2000 shell, setupapi names the connection of a Linux network interface "ローカル エリア接続" (Local Area Connection) from the Windows 2000 netshell.dll (string 16022).

- A wireless interface gets the same name.
- setupapi adds a number from the second connection on, the same as Windows.

Before: the XP and Windows 7 strings (1811, 1813) do not exist in the Windows 2000 netshell.dll, so the name was in English.

## `ntdll-win2k-explorer-image-list-depth`

Scope: Windows 2000 shell

ntdll: under the Windows 2000 shell, ntdll makes 24-bit the image lists that w2k-explorer.exe creates (`ImageList_Create`) without specifying a color depth.

Before:

- The Windows 2000 comctl32 creates such an image list as 4-bit.
- Notification area icons of today's Linux programs (such as the keyboard icon of an input method) became black squares.

Source: PR #14 by yuyukkuri.

## `win32u-win2k-menu-bar-layout`

Scope: Windows 2000 shell

win32u: under the Windows 2000 shell, win32u lays out menu bar items from the top edge of the bar, and draws the bar text 1 pixel above the DT_VCENTER position.

- The 1 leftover pixel row is at the bottom.
- XP lays out the items the same way.

Source: PR #14 by yuyukkuri (measured on Windows 2000).

## `win32u-external-shared-window-icons`

Scope: external-shell sessions

win32u: the owner of a window places the window icon (WM_SETICON) on the Wine server, through the window properties YesterDeskNtIcon and YesterDeskNtIconSm. When another process draws the title of that window (DC_ICON of DrawCaptionTemp), it uses that icon.

Before:

- The Windows 2000 taskbar draws each button with DrawCaptionTemp (DC_NOSENDMSG) and does not send WM_GETICON.
- So the button of a Linux application (a proxy window) that sets its icon only with WM_SETICON showed the Windows logo.

Details:

- The icon that is drawn is the other-process icon of `win32u-external-foreign-icons`.
- When the icon of a top-level window changes, win32u sends HSHELL_REDRAW to the RegisterShellHookWindow windows (`user32-shell-hook-subscriptions`), the same as Windows. The taskbar then redraws the button. This covers Wine programs that send WM_SETICON after they show the window.

## `comctl32-win2k-start-button-bitmap`

Scope: Windows 2000 shell

comctl32: comctl32 draws the bitmap of the Windows 2000 Start button (YesterDeskNtStartButton) 2 pixels to the right of the XP classic position, and clips the bitmap inside the frame.

- When the button is pressed, comctl32 moves the bitmap 1 pixel right and down.
- comctl32 draws the focus rectangle 3 pixels inside the edge.

Windows: a real Windows 2000 machine does the same.

## `setupapi-win2k-disk-prompts`

Scope: Windows 2000 and XP sessions (the scan confirmation applies to a prefix that names the shell's setupapi.dll)

setupapi: the font size setting (font.inf) in the Windows 2000 and XP "画面のプロパティ" (Display Properties) asks the user, the same as Windows.

- If all files in the queue exist, `SetupScanFileQueue` with `SPQ_SCAN_INFORM_USER` asks whether to use the current files, with the message (0xEA68) of the shell's setupapi.dll.
- If a file is missing from the source, the default callback asks with `SetupPromptForDisk`.
- The default callback skips the prompt if the owner window is hidden. wineboot installs wine.inf with a hidden rundll32 window.

Before: setupapi kept answering with the same folder, and "画面のプロパティ" (Display Properties) froze when a font was missing.

## `shell32-external-win2k-no-vista-folders`

Scope: Windows 2000 shell

shell32: during a prefix update (`wineboot -u`), shell32 does not create or register folders that Windows 2000 does not have.

- These folders are Music, Videos, Contacts, Downloads, Links, Saved Games, Searches, the common Music, Pictures and Videos, and so on.
- shell32 creates Temp and Microsoft in their registered Windows 2000 locations.

Before: each update added more of these folders to the All Users folder and the user folder. w4w was cleaning up the empty ones.

This patch continues `shell32-win2k-registered-folders` and `shell32-win2k-profile-layout`.

## `win32u-external-win2k-inactive-press`

Scope: `YESTERDESK_NT_SHELL=win2k`

win32u: under the Windows 2000 shell, if a window that was pressed with the mouse answers `MA_NOACTIVATE`, win32u tells that thread that there is no foreground window (`GetForegroundWindow` is NULL) until the button release has been processed. win32u does not change the actual foreground window or the keyboard target.

Before: the Windows 2000 taskbar does nothing while the foreground window is still the button's window. So pressing the button of the active window did not minimize the window.

Windows: Windows reports no foreground window from the moment of the press.

Evidence: `tests/noactivate-click.c`.
