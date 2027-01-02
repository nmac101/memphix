# display: bridge, X11, multiple monitors

These patches cover cooperation with the bridge (the WM (window manager) and the proxy), display on X11, Japanese input and multiple monitors.

## `winex11-export-window-identity`

Scope: every program (no opt-in)

winex11: attaches the Win32 class and HWND (window handle) to X windows. The WM reads them.

## `user32-shell-hook-subscriptions`

Scope: every program (no opt-in)

user32: records shell hook registrations for the proxy.

## `win32u-external-system-menu`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: returns another process's standard system menu to the taskbar.

## `win32u-external-foreign-icons`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

server, win32u: let the taskbar read the icons of another process's windows.

## `win32u-external-task-list-keys`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: opens the Start menu with Ctrl+Esc and the Windows key.

win32u uses the server's key toggle bit to tell whether the Windows key was pressed alone or together with another key.

Before: when another thread processed the release of R in Win+R later, the dialog that had opened did not become active.

## `winex11-external-workarea-refresh`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11, win32u: update the work area without a screen mode change.

When the work area changes, maximized windows are resized to it again, the same as on Windows.

Before: when Windows 7's taskbar was switched between small and large icons, the bottom of a maximized window was hidden behind the taskbar.

## `winex11-external-owner-maximize`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: the window's owner decides the maximized size.

## `winex11-external-popup-underlay`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: keeps the screen underneath popups that do not draw themselves.

## `winex11-external-drop-shadow`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: draws the XP shadow under `CS_DROPSHADOW` windows.

A popup that has a window region (such as a notification area balloon) gets one shadow window that matches its shape.

Before: the balloon's shadow appeared detached, below the tip of the balloon.

Source: LunaticOS

## `winex11-external-live-drop-shadow`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: draws what changes under a shadow into the shadow as well. This holds for windows of the same process, with no other window between them and the shadow.

Before: a shadow kept the picture of what was under it when it was shown. In Windows XP, a light strip crossed the pressed Start button, because the Start menu's shadow covers the top 5 rows of the taskbar.

Windows: a shadow is a layered window, so what changes under it is seen through it.

Evidence: pictures of the open Start menu in an XP session, next to a picture of real Windows XP.

## `shell32-external-notify-icon`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

shell32: sends notification area icons in the XP format.

## `winex11-external-xim-spot`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: remembers the composition position that was specified before the XIC (X input context) was created, and passes the bottom of the caret's line to the input method also for on-the-spot input. The candidate window then appears below the input field.

Reason: Xlib does not accept the position of an on-the-spot XIC at creation, so winex11 sets the position again right after creating the XIC.

Before: the first candidate window in Notepad and similar programs appeared at the bottom left of the window.

## `imm32-external-stale-ime-ui-window`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

imm32: recreates the UI window of the IME (input method editor) when it has disappeared.

Before: from the second time on in XP's "ファイル名を指定して実行" (Run), the characters being composed did not appear.

## `win32u-external-expose-flush`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: immediately puts on the screen the parts of a window that X has exposed.

Before: a window under a dragged window stayed black until the next message.

## `win32u-external-window-snap`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: reports window drags with `EVENT_SYSTEM_MOVESIZESTART/END` and `YesterdeskNtSizeMove`, and restores the original size when a snapped window is pulled away.

With `YESTERDESK_NT_WINDOW_SNAP=1`, dragging a maximized window also restores its original size.

This is for the proxy's window snapping. It is used only when `window_snap` is enabled.

## `winex11-external-gc-flush`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: does not flush to X each time a memory DC (device context) is created.

The request that creates the GC (X graphics context) goes out together with the request that uses the GC.

Before: theme drawing creates several memory DCs, and each one woke the X server.

## `winex11-external-click-outside-capture`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: when a program loses the X focus, passes an outside click, at the pointer position, to the window that has the mouse capture.

Windows: a click outside the foreground application goes to the capture window, and the combo box list closes.

Before: pressing the application's own taskbar button did not close an open list.

## `riched20-external-ime-composition`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

riched20: shows the characters being composed by the IME with underlines, the same as Windows, instead of with the selection color.

- Unconverted text has a wavy line.
- The clause being converted has a thick line.
- The other clauses have a thin line.
- The cursor is after the clause being converted.

Evidence: the result matches Windows 7's search box pixel for pixel.

## `winex11-external-keep-shell-window-down`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: does not raise the external shell's desktop window (the shell window) to the top in X when it receives the focus.

Before: when a window was closed, XP's taskbar was hidden, and the desktop looked as if it had closed and reopened (AshesTom).

## `win32u-external-input-languages`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`): XP, Windows 7 and Windows 2000 sessions

win32u: reads the input languages of XP and Windows 7 sessions from `HKCU\Keyboard Layout\Preload` (and `Substitutes`). This serves `GetKeyboardLayoutList`, the default layout, and `ActivateKeyboardLayout` to another language.

What works with the patch:

- The user can change the input languages in "テキスト サービスと入力言語" (Text Services and Input Languages) of XP and Windows 7, and the session keeps them. `session/keyboard.c` configures XKB (X Keyboard Extension) for the keys from the same values.
- `LoadKeyboardLayout` returns the layout named.
- `SPI_SETDEFAULTINPUTLANG` and `UnloadKeyboardLayout` succeed.
- Windows 2000's "地域のオプション" (Regional Options), input locales, uses the same values.

Before:

- Each change of the input language showed "既定の入力言語は変更されませんでした" (The default input language was not changed).
- Removal showed "使用中のため削除されませんでした" (It was not removed because it is in use).

The first value of `Preload` is written only when it does not exist (this applies to all of Wine).

## `win32u-external-stale-activation`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when another thread made a window foreground, the receiving thread does not activate that window if the receiving thread has since made one of its own windows foreground. The sender attaches the time of sending.

Before: a jump list or XP's Start menu opened right after a taskbar click immediately became inactive, because the taskbar's activation arrived late.

Time stamps:

- win32u takes the time of this message to another thread (`WM_WINE_SETACTIVEWINDOW`), and of a foreground change in the thread itself, before the change.
- Before: the time was taken after the old window had been deactivated. The change therefore looked newer than a Start menu that a click had opened in between. The taskbar became active again and the menu closed (pressing Start right after Alt+F4).

Deactivation messages:

- When the foreground has moved to another window of the same thread, win32u ignores the message that deactivates the old window. Activating the new window deactivates the old window.
- Reason: all frames of Linux windows are in one thread of the proxy. When the taskbar moved the foreground from frame to frame, the thread first activated the new frame itself. A deactivation that arrived later then cancelled that activation, and there was no active window.
- Before: the WM did not give the focus to the Linux window, the keyboard did not reach the restored window, and Ctrl+Esc did not open the Start menu.

`SetFocus` in a thread without an active window:

- It does not make a hidden top-level window foreground. It only activates the window within that thread, the same as Windows.
- Before: ReactOS's tray thread put the focus on the hidden dialog "General" at startup and took the foreground from the desktop. The Windows key and Ctrl+Esc did not work until the first click.
- A window that was first activated in this way has the inactive appearance. win32u sends `WM_NCACTIVATE` to it again when it becomes foreground. Before: the title bar of ReactOS's "ファイル名を指定して実行" (Run) was gray right after it opened.

## `dlls-external-multi-monitor-desktop`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

dlls: make the shell's desktop and windows work with 2 monitors.

- `PaintDesktop` draws on each monitor that monitor's wallpaper (a tiled wallpaper spans the whole desktop). Before: the second monitor was white on XP and Windows 2000.
- `PaintMonitor` draws in screen coordinates. Before: Windows 7's wallpaper was shifted when a monitor was placed to the left of the primary monitor.
- Monitor handles are built from the layout and change when the layout changes. Before: Windows 7's desktop showed the wallpaper of the previous layout.
- winex11 places windows again when the corner of the virtual screen moves on the root window. Before: the taskbar and windows appeared on another monitor.

## `win32u-external-turned-monitors`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: supports rotated monitors.

Mode lookup:

- "向き" (Orientation) in Windows 7's "画面の解像度" (Screen Resolution) asks with the size before rotation and the new orientation (for portrait, 1024x768 and `DMDO_90`). When the mode is not found, win32u searches with width and height swapped.
- Before: "ディスプレイの設定を保存できません" (Unable to save display settings).

Reported sizes:

- For a monitor turned to portrait, the mode list that returns all orientations (`EDS_ROTATEDMODE`) and the source and target of `QueryDisplayConfig` give the size before rotation, the same as Windows.
- Before: on this page, a portrait monitor had a landscape picture and showed "1280 × 800 (推奨)" (1280 × 800 (recommended)).

When the screen changes, win32u repaints the whole shell window. Before: after the primary monitor was turned to portrait, XP's wallpaper stayed in the previous landscape orientation.

## `win32u-external-unplugged-monitor-windows`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when a monitor disappears, moves the windows that were on it to the same position on a remaining monitor. Maximized windows move to that monitor's work area.

Minimized windows move when they are restored.

bridge-wm moves Linux windows.

## `win32u-external-maximized-on-one-monitor`

Scope: external shells, 2 or more monitors

win32u: clips the outer part of a maximized window's frame at the edge of the window's monitor.

This is the same as Windows Vista and later. On real XP and 2000, the frame was visible on the neighbor monitor.

Before: with 2 monitors, about 8 pixels were visible on the neighbor monitor (also for the frames of Linux windows).

## `win32u-external-host-modes-saved`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: also writes a mode that was changed on the Linux side (`xrandr`, the Linux display settings, plugging or unplugging a monitor) to the saved settings in the registry.

Reason: Windows 2000's taskbar follows only changes to the saved mode. Real Windows 2000 does the same: the taskbar does not move for temporary changes by games and similar programs.

Before:

- After a resolution change on the Linux side, the taskbar stayed at its old position.
- A game that restores the screen (`ChangeDisplaySettings(NULL)`) returned to the resolution of the start of the session.

win32u does not count notifications that arrive within 3 seconds of a change by the program itself.

## `winex11-win32u-flush-direct-drawing`

Scope: every program (no opt-in)

win32u, winex11: send to the X server, when the program starts to wait, what the program drew with GDI on windows without a window surface (Direct3D, OpenGL, WPF and others).

Before: drawing that had not been sent stayed behind, and title bars were left partly drawn.

Evidence: confirmed with `tests/direct-drawing.c`.

Source: LunaticOS L0013

## `win32u-frame-limit`

Scope: every program (no opt-in)

win32u: limits the number of frames that a program displays per second.

- win32u reads `FrameLimit` in `HKCU\Software\Wine\X11 Driver` every 1 second. The value is a number, or `monitor` for the screen's refresh rate.
- The limit applies to OpenGL (also Direct3D) and Vulkan.
- If there is no value, nothing changes.
- The Yesterdesk icon in the notification area sets the value.

Evidence: confirmed with `tests/frame-limit.c`.

## `winex11-adapter-name-from-udev`

Scope: every program (no opt-in)

winex11.drv: When Vulkan does not know a graphics card, the display adapter gets the name from the udev database and the PCI ID from `/sys/bus/pci/devices`. With no RandR provider, this happens only on a computer with exactly one graphics card.

Before: The adapter was "nouveau" (the name of the X driver) or "Wine Adapter", with PCI ID 0000:0000.

Evidence: with a stand-in RandR provider "nouveau" and a sysfs tree with one 10de:06e4, the name is "NVIDIA GeForce 8400 GS Rev. 2". Not tested on nouveau itself. If X does not drive one of several cards, the names of the later cards can be wrong.
