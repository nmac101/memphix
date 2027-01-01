# xp-reactos: the XP and ReactOS shells

This file lists the patches for the ReactOS shell and its settings applets, and the patches for details of the XP and ReactOS shells. Many of the details use mechanisms added for the Windows 7 shell:

- the themed menus of `win32u-themed-menus`
- TS_MIN of `uxtheme-min-part-size`
- the comctl32 switching of `ntdll-external-win7-comctl32`
- the control detection of `comctl32-external-win7-control-details` and `comctl32-external-win7-listview`
- the system icon loading of `user32-external-win7-system-icons`
- the message box layout of `user32-external-win7-message-boxes`

The 7 patches from `apphelp-advapi32-run-checks` through `user32-external-xp-plain-comctl32-classes` (in `series` order) were taken from AshesTom's fork (XP Display Properties, Internet Explorer 6 and others).

## `explorer-external-folder-shell`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

explorer: passes folder windows opened with `explorer.exe` to the external shell's explorer (only when `YESTERDESK_NT_FOLDER_SHELL` is set).

## `uxtheme-negative-theme-margins`

Scope: every program (no opt-in)

uxtheme: reads negative values in theme margins (MARGINS) correctly.

The Start button of the ReactOS themes has negative margins. XP's Luna theme has no negative margins.

## `user32-external-switch-to-this-window`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: SwitchToThisWindow also brings the window to the foreground.

Before: a window restored from the ReactOS taskbar did not become active.

## `user32-external-reactos-dialog-resource-names`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (only when `YESTERDESK_NT_SHELL=reactos`)

user32: passes the resource numbers of dialog controls as "#number" names, as ReactOS does.

This lets ReactOS's Static control read the banner and icon.

## `win32u-external-xp-menu-bar`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions)

win32u: draws the XP menu bar.

- The items start at the top edge of the bar (19 px).
- The last row is COLOR_MENU (white in Luna).
- The menu bar of a disabled window (such as the owner of a message box) is gray.
- While visual styles are on, win32u paints the bar with COLOR_MENUBAR even when the menu is not a flat menu (the same as XP).

Before: after switching to Classic and then applying "現在のマイ テーマ" (My Current Theme), the bar kept the menu color.

## `comctl32-external-xp-control-details`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions; the fill part in every shell)

comctl32: draws XP's Common Controls 6 details (compared with a real machine by xpcmp.exe).

- Progress bar blocks.
- Status bar height (24 px) and text position.
- Header height (keeps the value set at creation) and the remaining area (part 0).
- Text position in list views and list boxes.
- Group boxes.
- Captions of check boxes and radio buttons.
- Drop-down buttons.
- Track bar channel.
- Tabs.
- A progress bar in a style without a fill part (such as ReactOS's Mizu) is drawn with the chunk part, in every shell.

## `uxtheme-external-xp-details`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions)

uxtheme: matches XP's drawing details for themes.

- uxtheme takes TS_MIN from the content margins in XP themes too.
- uxtheme insets the text of a caption without an icon by 2 px.
- uxtheme draws the title bar image of a maximized window inside the off-screen frame, as XP does.
- uxtheme moves the title by the difference between the text margins of MAXCAPTION and CAPTION (6 px to the right in Silver).
- uxtheme does not cap the title bar at the height of the image.

Before: with large fonts, the buttons were shifted up by 4 px.

## `user32-external-xp-system-icons`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions; the downscaling also in the Windows 2000 shell)

user32: reads the XP system icons (IDI_APPLICATION and others) from XP's user32.dll and downscales them by picking pixels.

- The prefix (Wine configuration directory) places XP's user32.dll as data at `C:\xp\res\user32-xp.dll`.
- The Windows 2000 shell also downscales by picking pixels (the small class icon of IDI_APPLICATION).

Before: in the Windows 2000 shell, the icon was downscaled smoothly and differed from a real machine by 38 pixels in title bars and taskbar buttons.

## `user32-external-xp-message-boxes`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP and Windows 2000 sessions; the focus rectangle also in the Windows 7 shell)

user32: lays out message boxes as XP does and draws DrawFocusRect as a checkerboard pattern.

- The XP message box layout is decided in pixels and rounded to dialog units (it matches 30 cases from a real machine).
- The DrawFocusRect checkerboard is an XOR with the DC (device context)'s text color and background color.
- The Windows 7 shell also XORs the checkerboard with the DC's text color (on pixels of the same color as (0, 0)) and with the background color (on other pixels). This behavior follows focuscol.exe run on a real machine.
- The Windows 2000 shell draws the same pattern as Windows 7.
- The Windows 2000 message boxes have the same layout as XP (all match mbx.exe run on a real machine).

Before: in Windows 7, the dotted line of the Classic Start button inverted the button face instead of being black. In Windows 2000, Wine's dotted pen put the dots of a pressed Start button off by 1 pixel.

## `ntdll-external-reactos-comctl32`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (`YESTERDESK_NT_SHELL=reactos`)

ntdll: makes the ReactOS shell (ros-explorer.exe) use `C:\ros\comctl32.dll` beside it (ReactOS's Common Controls 6).

The mechanism is the same as `ntdll-external-win7-comctl32`. Other programs keep Wine's assembly.

Before: the project replaced the Wine assembly, and 32-bit applications did not create their buttons and other controls.

## `apphelp-advapi32-run-checks`

Scope: every program (no opt-in)

apphelp, advapi32: adds ApphelpCheckExe (allows every program), SaferGetLevelInformation (every level is fully trusted) and SaferRecordEventLogEntry.

XP's shell32 calls these functions before it launches a program or a Control Panel item.

Source: AshesTom

## `uxtheme-export-ordinals`

Scope: every program (no opt-in)

uxtheme: exports the named functions at the same ordinals as XP (GetCurrentThemeName is 42, DrawThemeBackground is 6, and so on).

The "デザイン" (Appearance) page of XP's Display Properties looks the functions up by ordinal.

Source: AshesTom

## `uxtheme-is-theme-active-by-policy`

Scope: every program (no opt-in)

uxtheme: adds IsThemeActiveByPolicy (ordinal 73; whether Group Policy has SetVisualStyle).

With this function, XP's Display Properties lets the user select "ウィンドウとボタン" (Windows and buttons).

Source: AshesTom

## `uxtheme-external-caption-small-icons`

Scope: partly opt-in

uxtheme, win32u: title bar icons use the small icon first.

- The title bar uses the program's 16x16 image, as XP does, and does not downscale the large icon.
- A small icon made from a large icon comes from the 16x16 in the resource (LR_COPYFROMRESOURCE; applies to Wine as a whole).

Source: AshesTom

## `user32-external-xp-themed-controls-beside-comctl32`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: uses the external shell's themed buttons and other controls even in a process that loaded XP's comctl32 from beside the executable, such as Display Properties (rundll32's desk.cpl and themeui.dll).

Source: AshesTom

## `ntdll-external-xp-comctl32-beside-exe`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions)

ntdll: in XP sessions, when XP's comctl32.dll (native; the system directory excluded) is beside the executable, does not use the comctl32 SxS (side-by-side assembly) redirection and uses only that XP Common Controls 6.

- In the Windows directory, the patch applies only to rundll32.exe.
- The ReactOS shell uses `ntdll-external-reactos-comctl32` instead.

Before: the buttons of Display Properties became Classic. 64-bit Notepad and Registry Editor loaded Wine's comctl32 5.81 and had no edit field or list.

Source: AshesTom (the before-behavior of 64-bit Notepad and Registry Editor: LunaticOS)

## `user32-external-xp-plain-comctl32-classes`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions)

user32: in XP sessions, a process with XP's comctl32 beside it does not version the common control class names.

The target processes are the same as for `ntdll-external-xp-comctl32-beside-exe`.

Before: Internet Explorer 6 did not create its menu bar, toolbar, address bar or status bar.

Source: AshesTom (handling of the Windows directory: LunaticOS)

## `user32-two-size-icons-own-images`

Scope: every program (no opt-in)

user32: when PrivateExtractIconsW extracts 2 sizes at once (32 and 16, 48 and 16), builds the icon of each size from the image selected for that size.

- The patch applies to XP's Quick Launch and system image list icons.
- The result differs from a real machine by 0 pixels.
- The patch applies to Wine as a whole.

Before: the 16x16 icon was a downscale of the 32x32 or 48x48 one and had no edge alpha.

## `wineboot-external-quote-run`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

wineboot: at external-shell logon, resolves unquoted commands in Run (such as the Winamp agent) in the PathProcessCommand way, as XP's explorer does, and launches the program instead of opening a `C:\Program Files` window.

Source: LunaticOS 0202

## `ntdll-external-xp-readonly-folders`

Scope: XP and Windows 2000 shells

ntdll: in XP and Windows 2000 sessions, marks the folder that New » Briefcase creates as read-only, as XP does, so that it gets the Briefcase icon and view.

The read-only mark makes the CLSID in desktop.ini take effect.

Source: LunaticOS 0215

## `dlls-reactos-tray-icons`

Scope: the exports in every program, the numbering in the ReactOS shell

setupapi, winmm: show ReactOS's volume and power icons (stobject.dll) on the taskbar of the ReactOS shell.

- The patch adds `CM_Request_Device_Eject_ExA` and `ExW` (stubs) so that stobject.dll can load.
- In the ReactOS shell, the patch makes the mixer's master mute control 0 and the volume control 1.
- ReactOS's volume control and Sounds applet look up controls by type.

Before: ReactOS's volume icon returns before it searches for the mute control and reads control 0 as mute, so it showed the muted image whenever the volume was not 0.

## `uxtheme-reactos-clock`

Scope: ReactOS shell

uxtheme: makes the clock of the ReactOS shell draw itself, without the patch `uxtheme-external-clock` (the subclass of XP's clock window).

`uxtheme-external-clock` draws the background by `WM_PRINTCLIENT` to the notification area, but ReactOS's notification area does not handle that message.

Before: each minute's time was drawn over the previous time.
