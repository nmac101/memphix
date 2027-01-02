# window: window placement and behavior

These patches cover window placement, UI (user interface) state, menus, WM_PRINT and wallpaper. They also make maximizing, taskbar animations and frame dragging follow the pointer without showing half-drawn pictures.

## `win32u-external-default-cascade`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u cascades windows that do not specify a position, the same as XP.

## `win32u-external-ui-state`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u keeps the UI state of keyboard cues (underlines and focus frames).

## `win32u-external-xp-popup-menus`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u lays out and draws popup menus the same as XP.

## `user32-external-print-children`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: user32 also draws descendant windows into the WM_PRINT image.

## `user32-external-rebar-alignment`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: user32 states the default ReBar alignment explicitly.

## `user32-external-stretched-wallpaper`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: user32 draws stretched wallpaper (also "Fit" and "Fill" of the ReactOS shell).

## `win32u-external-no-selection-fade`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u answers that "クリック後にメニュー項目をフェードアウトする" (Fade out menu items after clicking) is disabled.

Before: Wine cannot show window opacity here, so the selected item stayed on the gray log-off screen.

## `win32u-external-other-process-placement`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u supports SetWindowPlacement on a window of another process. win32u sends the request to the window's thread, and that thread applies the placement.

With this, "Show Desktop" of XP and Windows 7 (taskbar, right-end button, Quick Launch, Win+D) restores the minimized windows on the second use.

- If the calling process is in the foreground, win32u brings the restored window to the foreground. On Windows, the caller restores the window with its foreground right. The Start button stayed in the foreground without this.
- The process that had the foreground keeps the right to pass the foreground for as long as SetWindowPlacement calls continue (2 seconds). When that process restores its own window from minimized, win32u also brings that window to the foreground.

Before: the second "Show Desktop" restores windows from the bottom up and activates each one. If the first restored window, which belonged to another process, took the foreground, the remaining windows were restored without being activated. The stacking order was then swapped.

Evidence: confirmed on a real Windows machine.

## `user32-external-xp-caption-animation`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP and Windows 2000 sessions)

user32, win32u: user32 and win32u show the title bar animation of XP and Windows 2000 for minimize, maximize and restore. The animation is IDANI_CAPTION of DrawAnimatedRects, and moves between the window and the task band in 200 ms.

- SPI_GETANIMATION and SPI_SETANIMATION read and write WindowMetrics\MinAnimate.
- The default is on, the same as Windows. This applies to all of Wine.

Source: AshesTom.

## `user32-external-caption-animation-frames`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32, win32u: during maximize and taskbar animations, user32 and win32u put the flying title bar on screen frame by frame.

Before: user32 and win32u drew the title bar but did not send it to the screen, so the title bar looked stopped at an intermediate width.

## `winex11-external-keep-shared-memory`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: winex11 keeps finished drawing shared memory and reuses it, up to 3 segments, 20 MB in total, for 30 seconds.

## `winex11-external-owned-window-stays-active`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: a program can show a window and then immediately show a second window owned by the first. The window manager (WM) notification that it activated the owner (`_NET_ACTIVE_WINDOW`) can arrive late. winex11 then keeps the second window, which is not yet on screen, in the foreground.

Before: the XP log-off confirmation (a dialog on top of a dimmed screen) closes when it stops being active. So in an X11 session, the confirmation did not appear from the second time on.

## `win32u-external-xp-system-menu-marks`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (classic popup menus)

win32u: win32u puts the size and position of the system menu marks (minimize, maximize, close and so on) and the start of the text on the same pixels as XP.

- The text starts after the wider of the check mark width and the system menu mark width.
- A row with a mark is 1 px lower.

Before: the text touched the marks.

Evidence: the left 40 px of the menu match a real XP machine (Japanese, 96 DPI (dots per inch)).

## `winex11-external-taskbar-drag`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: Wine itself moves and resizes the taskbar (Shell_TrayWnd), instead of handing these operations to the window manager (WM) with _NET_WM_MOVERESIZE. This covers dragging to make the bar thicker and moving the bar to another screen edge.

## `win32u-winex11-external-maximize-in-one-step`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, winex11: for a maximized or restored window, win32u and winex11 wait until the window is drawn, then put the position, size and contents on screen together.

- The wait is at most 300 ms, the same limit as `win32u-external-hold-unpainted-surface`.

Before: Wine sent the whole window, pure white or half-drawn, 4 to 5 times.

## `win32u-external-no-half-painted-window-at-setcursor`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when a program sets the cursor to the same shape again, win32u still does not put on screen a window that has pending drawing.

Before: when a window changed size under the pointer, the half-drawn window was visible for a moment.

Evidence: `tests/cursor-while-drawing.c`.

## `win32u-winex11-external-live-border-drag`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, winex11: while the user drags a frame to resize a window, win32u and winex11 immediately show the previous picture fitted to the new size.

How it works:

- The frame and the title bar buttons go to the new edges. The neighboring pixels are stretched to fill the space between.
- When the window shrinks, win32u and winex11 shrink the window after the picture is on screen. Until then, they hide the old edge.
- The background is erased at drawing time. If the program has not drawn for 100 ms, the background is drawn immediately.
- The size shown on screen and the size reported to the program are separate.
- On screen, the last drawn picture is shown every 12 ms at the size that matches the pointer position, even while the program is drawing.
- The program is told the new size 40 ms after it finishes processing the previous size, or when it has no messages.
- The frame follows the pointer to the end, even with a program that releases mouse capture when its size changes (XP Task Manager).

Before: the stretched part was white until it was drawn, and the sidebar and logo of XP folder windows flickered.

## `winex11-external-own-move-loop`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: in an X11 session, winex11 moves and resizes windows of Windows programs with the Win32 handling, even when the window manager (WM) would respond to `_NET_WM_MOVERESIZE`.

- The reason is the handling for edge snapping and for moving the frame and contents together.
- The WM handles the request for Linux programs that draw their own title bar, such as Firefox.

Source: LunaticOS L0056.

## `winex11-restack-is-no-answer`

Scope: every program (no opt-in)

winex11: while winex11 waits for the answer to a position request, it does not treat a ConfigureNotify that still has the old position as the answer. Such a ConfigureNotify comes from a window manager (WM) that only changed the stacking order. When the WM refuses a request, the WM says so with a synthetic event (ICCCM (Inter-Client Communication Conventions Manual) 4.1.5).

Before: in one of every 2 times, the user picture of the Windows 7 Start menu appeared at the top edge of the screen.

## `winex11-unmanaged-config-request`

Scope: all

winex11: a size or position requested while a window was unmanaged no longer holds back the requests made after it became managed.

Before: the Windows 7 Start menu stayed 1x1 pixel the first time it was opened after the logon, and only the account picture was seen. X sends no ConfigureNotify for a request that changes nothing, and Wine waited for one.

Evidence: a `+x11drv` trace of the first opening after the logon.

## `hide-keyboard-cues`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, user32, comctl32, comctl32_v6: hide the underlines of access keys and the focus rectangles until the keyboard is used.

- `UIS_INITIALIZE` shows the cues after key input and hides them after mouse input. Without flags it means both cues.
- The dialog manager sends it to each top-level dialog.
- Buttons, labels, lists, combo boxes, tabs and sliders follow the state. Owner-drawn items get `ODS_NOACCEL` and `ODS_NOFOCUSRECT`.
- The user's choice is `UserPreferencesMask`. Japanese XP always shows the cues; the other languages hide them.

Before: only the Windows 7 session did this, and only some controls.

Windows: `UIS_INITIALIZE` is documented since Windows 2000.

Evidence: `tests/ui-state.c`.
