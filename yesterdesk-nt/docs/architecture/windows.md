# Windows on the screen

## WM (`bridge-wm/wm.c`)

`wm.c` is the X11 window manager (WM). The WM draws no frames itself (it does not reparent windows) and does the things listed below.

`wm.c` is a WM written in C with libxcb that came in from LunaticOS. `bridge-wm/build.sh` builds it into `.local/bridge/wm`.

- A Python version (`wm.py`, python-xlib) existed earlier. The Python version used about 5 ms of CPU time on an Atom N550 for every step of a window drag. `wm.c` uses one fifth of that or less.
- `tests/wm_steps.txt` is a record made when the two versions reached the same state. `tests/wm_steps.py` compares against the record one step at a time ([testing.md](../testing.md)).
- If `wm.c` exits in the middle of a session, the supervisor starts it again.
- At startup, `wm.c` takes over the visible windows and the windows that the previous WM minimized (`WM_STATE` is Iconic).
- At startup, `wm.c` also adds the hidden proxy frames to its management, and shows each frame together with its window when the window comes back.
- `wm.c` does not reposition Linux windows that the previous WM had already fitted to a frame (those windows have `_NET_FRAME_EXTENTS`).
- If `wm.c` exits 3 times within 1 minute, the supervisor ends the session.

What the WM does:

- The WM tells apart the XP desktop (Progman), the taskbar (Shell_TrayWnd), the Start menu (DV2ControlHost), proxy frames, ordinary Wine windows and Linux windows. It uses `_YESTERDESK_NT_CLASS` and `_YESTERDESK_NT_HWND`, which Wine's X11 driver sets (patch `winex11-export-window-identity`).
- The WM puts the desktop at the bottom, and the taskbar and the Start menu on top.
  - The WM does not treat a top-level WorkerW as the desktop. The reason: "Show Desktop" in XP and Windows 7 minimizes the windows, then moves the desktop icons into a WorkerW and raises the WorkerW above the windows (confirmed on a real machine).
  - The WorkerW covers the whole screen, so Wine makes it fullscreen. The WM still places the WorkerW below the taskbar.
  - Closing the WorkerW would remove the icons with it. So Alt+F4 on the WorkerW opens "Turn off computer", the same as on the desktop.
  - The WM places Win32 topmost windows (`_NET_WM_STATE_ABOVE`), and the windows they own, above the taskbar.
  - Topmost windows keep the order among themselves that the program asked for. For example, the XP logo screen saver puts a topmost logo window above a topmost black window.
  - Above the lock screen, the WM places all screen saver windows in that order.
- The WM handles fullscreen (`_NET_WM_STATE_FULLSCREEN`).
  - A Linux window that asks for fullscreen (or appears already in that state) has no frame and covers the monitor it was on before going fullscreen. Monitors are RandR monitors; a monitor created with `xrandr --setmonitor` also counts as one.
  - When the Linux window leaves fullscreen, it returns to its original rectangle.
  - While the window is fullscreen, the XP frame stays at the original rectangle (the WM passes that rectangle to the proxy in `geometry.tsv`), and the taskbar button stays too.
  - While the window is fullscreen, frame moves, the proxy's `geometry` command and the window's own requests do not move it. Maximize and restore change only the rectangle that the window will return to.
  - Wine decides the size of a fullscreen Wine window.
  - As in XP, an active fullscreen window (Linux or Wine) covers the taskbar, together with the windows it owns. Topmost windows stay above the fullscreen window.
  - The Windows 7 Start button is a window that the WM does not manage. The WM places it immediately above its owner, the taskbar, and not at the very top. So a fullscreen window covers the Start button together with the taskbar (the same as Windows).
- When the desktop or the taskbar has the keyboard and the user presses Alt+F4, the WM tells the proxy with `alt-f4` in `shellkeys.tsv`. The proxy sends WM_CLOSE to the desktop (Progman), which opens "Turn off computer" (the same as XP).
- The keyboard volume keys (XF86AudioRaiseVolume, LowerVolume, Mute) change the volume of the default output (PipeWire's `wpctl`, or PulseAudio's `pactl` if `wpctl` is absent).
- The keyboard brightness keys (XF86MonBrightnessUp, Down, Cycle) change the brightness of the built-in screen in 5% steps (`session/brightness.c`).
  - `session/brightness.c` uses logind's `SetBrightness`, so it needs no root.
  - The lowest brightness is 5%, so the screen never turns off.
  - On a machine without a backlight, the brightness keys do nothing.
- **Print Screen and Alt+Print Screen**: these keys copy the whole screen, or with Alt the active window (a Linux window including its XP frame), to the clipboard (the same as Windows).
  - The WM grabs the key and starts `screenshot` (`session/screenshot.c`). The WM passes the key on to the focused window unchanged.
  - `screenshot` offers the image as `image/png` and `image/bmp` (Wine turns `image/bmp` into CF_DIB). `screenshot` holds the image until another program takes the clipboard.
- The WM builds the work area (`_NET_WORKAREA`) from the position of the taskbar.
- The WM activates a window on click. A click on the desktop or the taskbar gives the keyboard to it.
  - When the WM raises a window, it keeps the windows that the raised window owns (`WM_TRANSIENT_FOR`, such as modal dialogs) above it, the same as Windows.
  - A click on the parent of a modal dialog brings the parent forward and leaves the dialog active. The WM detects a disabled Wine window by whether `_MOTIF_WM_HINTS` has "close", and detects a modal state on a Linux window by `_NET_WM_STATE_MODAL`.
  - When the dialog closes, its owner becomes active.
  - When the user clicks a window from the Start menu or the taskbar, that window stays active. Explorer asks to activate the taskbar when it closes the menu; the WM does not obey that request until the user's next action (at most 1 second).
- The WM places the frame of a Linux window (a proxy window) immediately below that window and moves them together (see "XP frames for Linux windows" below).
- The WM receives Alt+Tab, the Windows key and Ctrl+Esc, and passes them to the XP shell (see "Key handling" below).
- The WM automatically redirects Wine windows (except proxy frames) with the X Composite extension, so that the X server remembers their contents (`composite` in `session.json`, default `true`).
  - Why: when moving or closing a window exposes a Wine window below it, the X server shows the remembered contents directly. So the exposed area does not look black until the window's process repaints (Wine sets the background of its X windows to black).
  - The WM does not redirect Linux windows, because Linux windows repaint quickly by themselves.
  - The WM does not redirect Linux windows or frames, because their size changes often (a redirected window recreates its image every time its size changes).
  - Exception: the WM redirects a frame only while the frame is moving (and reverts when the size changes). The reason: in every step of a drag, the Linux window moved first and hid the edge of the frame on the leading side, so the X server could not copy that edge when the frame moved, and the edge looked black until Wine repainted (about 5 ms). This was conspicuous with the thick borders of Windows 7.
  - There are no effects such as shadows or transparency.

The WM does not wake periodically. It wakes on X events, on inotify for the IPC (inter-process communication) directory, and on signals, and writes only the files whose contents changed.

- The WM remembers window positions and titles from X events, to reduce queries to the X server.
- A window drag produces an X event for every step. For a Wine window move, the WM does not re-examine the files. When only the position of a Linux window changed, the WM rewrites only `geometry.tsv`.

The WM adds no frame to Wine windows and creates no proxy for them. Wine itself decides the maximized size of a Wine window (patch `winex11-external-owner-maximize`).

## proxy (`bridge-wm/proxy.c`)

The proxy is a Win32 process that runs on Wine. For each Linux window, the proxy creates one Win32 window of class `YesterDeskNtProxy` (the proxy window).

- The XP taskbar treats a proxy window as an ordinary Win32 window (title, minimized state, icon, shell hook notifications).
- A proxy window has `WS_OVERLAPPEDWINDOW`, and Wine draws the XP (Luna) frame on it. The WM stacks this window immediately below the Linux window, so the Linux window appears to have an XP frame.
- When a Linux window has decided that it needs no frame (the frame flag in `windows.tsv` is 0), the proxy leaves the style unchanged, removes the non-client area (`WM_NCCALCSIZE`) and shows no frame.
- The proxy reports actions on the frame buttons or the taskbar (minimize, maximize, close, move) to the WM through command files.
- The proxy sends shell hooks (such as HSHELL_WINDOWCREATED) to the subscribers that the Wine patch `user32-shell-hook-subscriptions` recorded.
- The proxy does not wake periodically. It wakes on change notifications for the IPC directory and on Win32 WinEvents (foreground changes, minimize, window creation and destruction, title changes).
- Only once, immediately after startup, the proxy sends the taskbar a `WM_SIZE` with its current size, so that the XP shell's own layout code adjusts the sizes of the child windows.

## IPC (files between the WM, proxy and tray)

For each session, the project creates a directory under `$XDG_RUNTIME_DIR` that only the user can read (0700). Writers write a temporary file in the same directory and then rename it, so readers never see a partly written file. Every file is written only when its contents change.

Each entry below gives the file, the writer and the reader, and the contents. TAB means a tab character.

- `windows.tsv` (WM → proxy): the list of Linux windows.
  - One line is `XID (hex) TAB minimized (0/1) TAB active (0/1) TAB wishes TAB title`.
  - The wishes field is `kind:min width:height:max width:height:base width:height:increment width:height`. 0 means no limit. A terminal grows one character at a time.
  - The kind value is the sum of: 1 has a frame, 2 fixed size, 4 no taskbar button.
  - A window without a frame gets no XP frame (see "XP frames for Linux windows" below).
- `hung.tsv` (WM → proxy): Wine windows that have not answered a ping for 1 second.
  - One line is `XID TAB HWND TAB whether it is being closed TAB whether it is active` (see "Programs that stop responding" below).
  - A Linux window that was asked to close also appears, with HWND 0, if it supports ping and does not answer.
- `ghosts.tsv` (proxy → WM): ghost windows and the windows they stand in for. One line is `ghost HWND and window HWND` (hex). The proxy writes the file before it shows a ghost.
- `owners.tsv` (WM → proxy): the owners of the Linux windows in `windows.tsv` that have an owner (transient windows). One line is `XID TAB owner's XID`. The WM writes `owners.tsv` before `windows.tsv`.
- `classes.tsv` (WM → proxy): the application of each Linux window. One line is `XID TAB class from WM_CLASS`. The proxy uses it to group Windows 7 taskbar buttons. The WM writes `classes.tsv` before `windows.tsv`.
- `pids.tsv` (WM → proxy): the process of each Linux window.
  - One line is `XID (hex) TAB PID (decimal)`; the PID is 0 when unknown.
  - The WM uses the number that the X server knows (X-Resource `QueryClientIds`; this is the number seen from outside, even for an application inside a sandbox such as Flatpak). Only when that is unavailable, the WM uses `_NET_WM_PID` from the same host.
  - The proxy stores the PID in the frame window property `YesterDeskNtUnixPid`, and Task Manager's "Go To Process" selects that process. Without a PID, Task Manager selects nothing; it is not allowed to select proxy.exe.
  - The WM writes `pids.tsv` before `windows.tsv`.
- `geometry.tsv` (WM → proxy): `XID x y width height maximized (0/1) work area x work area y work area width work area height` (the position of the contents of the Linux window).
- `frames.tsv` (proxy → WM): `HWND XID left right top bottom maximized minimized frame width x frame width y` (the sizes of the frame margins).
- `PID-number.cmd` (proxy → WM): commands.
  - The commands are `activate`, `minimize`, `close`, `maximize` or `restore` with an XID, or `geometry XID x y width height`, `switch XID`, and `kill XID PID`.
  - `kill XID PID` is "End Now" in "End Program". The WM sends SIGKILL to the process of the Linux window. The WM first looks up the window's process again and kills only when it equals PID. The WM never sends SIGKILL to a Wine window, to PID 1, to the WM itself or to the WM's parent.
  - The WM reads the command files of each process in number order.
- `switch.tsv` (WM → proxy): the Alt+Tab state. The line is `number Tab-count state` (state: o = shown, c = committed, x = cancelled).
- `shellkeys.tsv` (WM → proxy): the Windows key and Ctrl+Esc pressed over a Linux window, and Alt+F4 over the desktop or the taskbar. A line is `number windows VK...` (100 is added to a VK if Shift is held), `number ctrl-escape` or `number alt-f4`.
- `icon-XID.argb` (WM → proxy): the icon of a Linux window (see "Icons" below).
- `tray.tsv`, `tray-ID.argb`, `menu-ID.tsv`, `tray-ids.tsv` (tray → proxy): tray icons, and the PID, Id and IconName of applications, used to match notifications to them (see "Tray icons" below).
- `*.tray` (proxy → tray): clicks on tray icons and menu selections.
- `notify.tsv`, `notify-ID.argb`, `notify-ID-image.argb`, `notify-ID.actions` (notify → proxy): Linux notifications (see "Notifications" below).
- `*.notify` (proxy → notify): notification clicks, action selections and the end of a balloon.
- `proxy.lock` (proxy): while the proxy runs, it holds the first byte locked with LockFile. The WM checks with F_GETLK that the proxy is alive.
- `supervisor.pid` (supervisor → tray): the PID of the session's supervisor. If the tray of an ended session still holds the watcher, the tray of the next session takes over the name (see "Tray icons" below).

## XP frames for Linux windows

1. When the WM writes a Linux window to `windows.tsv`, the proxy creates a proxy window.
2. The proxy writes the frame margins of the proxy window (values measured with the public APIs GetWindowRect and GetClientRect) to `frames.tsv`.
3. The WM pairs the frame's X window with the Linux window, using `_YESTERDESK_NT_HWND` and the HWND in `frames.tsv`, and stacks the frame immediately below the Linux window. The WM also publishes the margins in `_NET_FRAME_EXTENTS`.
4. When the user moves the title bar or a corner of the frame, ordinary Win32 processing (Wine's move loop) moves the frame.
   - Inside the processing of the frame's move request, the WM also moves the Linux window to the position and size computed from the margins. The WM moves the Linux window first, so the empty area inside the frame is not visible.
   - The proxy writes no `geometry` command during the loop, and writes it only once when the loop ends. That command covers the case that the WM could not yet fit (a window that was maximized at the start of the drag). The WM ignores a command that arrives late with a position that the WM has already applied.
   - When a Linux window moves by itself (for example a drag of a GTK header bar), the WM also moves the frame inside the processing of that request.
   - Some programs do not move by themselves but ask the WM to do it (Firefox's own title bar, `_NET_WM_MOVERESIZE`). The WM moves or resizes such a window until the button is released.
   - Windows program windows do not use `_NET_WM_MOVERESIZE` (patch `winex11-external-own-move-loop`).
   - Wine receives the new position of the X window the same way as when any other WM moves it. The WM then writes `geometry.tsv`, and the proxy checks the frame position.

- When a window gets a frame for the first time and has no position specified, the proxy places it at the next position of the same cascade as XP (a window without a frame is offset by the same width as the last frame).
- The proxy also corrects a window that has a position specified, so that its title bar does not go outside the work area.
- For maximize, the proxy really maximizes the proxy window with `ShowWindow(SW_MAXIMIZE)`, and the WM sizes the Linux window to "the work area minus the frame margins" (as in XP, the outer frame goes off screen).
- Minimize hides the frame and the window together.
  - When minimize and restore follow each other, the last action wins.
  - When the proxy minimizes, through Win32, the frame of a window that the WM hid, Wine reports this to the WM a little later. So the WM does not count a report of its own action as a new action.
  - The proxy likewise does not send back to the WM the `SC_MINIMIZE` or `SC_RESTORE` that winex11 generated from `WM_STATE`.
- In XP and Windows 2000 sessions, minimize, maximize and restore show the same title bar animation as Wine windows (`DrawAnimatedRects`).
- A frame looks active only while the Linux window has the X keyboard ("active" in `windows.tsv`).
  - The proxy switches the frame appearance directly with `WM_NCACTIVATE`.
  - The reason: as in Windows, Wine refuses SetForegroundWindow from a process that did not receive the last input. Input goes to the Linux window, so the proxy window often cannot become the Win32 foreground window.
  - The Luna frame is also drawn, as in XP, from the `WM_NCACTIVATE` state and not from which window is foreground (patch `uxtheme-external-window-frames`).
- A transient (dialog) Linux window gets, like an XP owned window, a frame owned by the owner's frame (from LunaticOS).
  - The dialog has no taskbar button and no Alt+Tab entry, and its only button is close.
  - The proxy creates the dialog's frame after the owner's frame (`owners.tsv`).
  - A dialog whose owner has no frame gets an ordinary frame.
  - The proxy does not cascade dialogs; it places them where they appear.
  - The proxy shrinks a dialog larger than the work area (GTK's file chooser dialog on a small screen) to fit in the work area.
  - The proxy centers a dialog that specifies no position (GTK 4) on the parent window.
- A window whose application decided with `_MOTIF_WM_HINTS` that it needs no frame gets no XP frame (windows that draw their own decorations, such as GTK header bars, and frameless games).
  - The proxy frame has the same size as the window, and the taskbar button, the Alt+Tab entry and Win+D work as usual.
  - The WM does not change `Gtk/DecorationLayout`, so applications draw their own buttons unchanged.

## Tips of Linux programs (`bridge-wm/tips.c`)

- The WM makes the tips of Linux programs look like the tips of Windows: it cuts the corner pixels that the theme leaves out, and it puts a shadow under the tip.
- It knows a tip by the window type `_NET_WM_WINDOW_TYPE_TOOLTIP`. GTK 4 gives all its popups the type of a menu. Of these, a tip is the one that still has no `_NET_WM_OPAQUE_REGION` 100 ms after it is shown, because only the tips of our theme have transparent corners.
- A popup that names its opaque region later loses the cut corners and the shadow again. Programs that load `../yesterdesk-shared/portal/gtk4_module.c` give their menus the type `_NET_WM_WINDOW_TYPE_POPUP_MENU` and their tips the type `_NET_WM_WINDOW_TYPE_TOOLTIP` before they are shown, so the WM does not have to guess. Flatpak programs do not load it. In Windows XP their GTK 4 tips get no shadow, because tips without transparent corners look like menus to the WM.
- `session/look.c` reads from Windows whether shadows are on. `session/look-theme.cpp` takes the corners from the theme's picture of a tip. It puts both on the root window, in the property `_YESTERDESK_NT_TIP`.
- Wine does the same for the tips of Windows programs (patch `winex11-external-drop-shadow`).
- Test: `tests/wm_tips.py`.

## Programs that stop responding (`bridge-wm/hung.c`)

This mechanism was taken from LunaticOS.

The problem it solves:

- A Wine thread paints, moves, raises and activates its own windows. When the thread hung, its windows stayed as they were, and whatever waited for them stopped too.
- The XP taskbar switched windows with `SwitchToThisWindow`, and `SwitchToThisWindow` waited for the window's thread.
- The proxy also shared input with the foreground thread to satisfy the Win32 foreground rules, so the proxy's activation waited.
- A thread that hung during a window drag or with a menu open still held the X pointer grab, so clicks reached nothing else.

With patch `user32-hung-windows`, `SwitchToThisWindow` now asks without waiting, and the proxy shares input with no thread.

A hung window gets a **ghost**, as in XP.

- A window of class `Ghost` appears in the place of the hung window, with the frame, the last image (from the X server, which remembers the window contents) and the title with "（応答なし）" (Not Responding) added.
- The user can move, minimize and close the ghost. On close, XP's **"End Program"** dialog asks for confirmation.
- The dialog template and text come from XP's `winsrv.dll` (`C:\xp\tray`; extraction group `tray`).
- "End Now" terminates the program's process.
- When the program responds again, the window returns to the ghost's place and the ghost disappears.
- The proxy does not terminate shell windows or proxy windows; it shows XP's "システムによってロックされています" (locked by the system) message instead. The reason: terminating them would make the supervisor restart Wine, which ends every program.
- Other shell sessions have no `C:\xp\tray\winsrv.dll`. So in Windows 2000 and ReactOS, `hung.c` shows a dialog with the same layout, and in Windows 7 a task dialog shaped like the one in Windows 7 ("プログラムを終了します" (Close the program) and "プログラムの応答を待ちます" (Wait for the program to respond)). The text is Japanese or English text from `hung.c`.

- **Linux windows**: the frame is a proxy window, so the frame always answers.
  - "End Task" and "Close" on the taskbar button ask the window to close, the same as the frame's close button.
  - When the WM asks, it also pings a Linux window that supports ping. If the window does not answer for 1 second, the WM lists it in `hung.tsv` with HWND 0.
  - The proxy shows "End Program" for a listed window and for a window that is still there after 5 seconds. The text says "応答していません" (not responding) if the window is listed, and otherwise says that it is waiting for a response.
  - On "End Now", the proxy has the WM terminate the process (`kill XID PID`; PID is the frame property `YesterDeskNtUnixPid`).
  - For a window whose process is unknown, the proxy refuses with the same message as for shell windows. The proxy never terminates proxy.exe.
- **Detection**:
  - The WM pings a Wine window when it activates it (click, Alt+Tab, taskbar) and when it asks it to close (`_NET_WM_PING`; Wine answers from the thread's message loop).
  - The WM lists a window that has not answered after 1 second in `hung.tsv` until the window answers. The WM wakes only for that 1 second.
  - The proxy's thread for unresponsive windows then queries `IsHungAppWindow` (no messages retrieved for 5 seconds; the same test as Task Manager) every 0.5 seconds, for at most 30 seconds if the window is not hung.
  - While every program is answering, nothing goes to check.
  - The proxy watches a window in a drag or with an open menu every 1 second, from `EVENT_SYSTEM_MOVESIZESTART` and `EVENT_SYSTEM_MENUSTART` (patch `win32u-menu-start-end-events`) until that loop ends.
- **Swapping**:
  - The proxy writes `ghosts.tsv` before it shows a ghost.
  - The WM puts the ghost immediately above the window.
  - The WM hides the window, the windows it owns, and whatever its thread shows without going through the WM (menus; a window that becomes invisible loses its grab).
  - If the hung window has the keyboard, the WM gives the keyboard to the ghost.
  - Wine has one X connection per thread, so windows with the same resource base are windows of the same thread.
  - The taskbar button stays in the same place (`HSHELL_WINDOWREPLACING`, then `HSHELL_WINDOWREPLACED`), and Alt+Tab shows the ghost instead of the window.
- **End**:
  - When the window answers a ping, the WM ends the hung state and returns the window to the ghost's place (if the ghost is minimized, the WM minimizes the window).
  - The proxy then destroys the ghost.
  - If the program exits, the ghost disappears together with the window.
- **"End Program" without a ghost**:
  - A window without a title bar (a fullscreen game) gets no ghost. The dialog still appears for Alt+F4 after the hang, "Close" on the taskbar button, and Task Manager's "End Task" (`EndTask`, patch `user32-hung-windows`).
  - A program that responds but has not closed 5 seconds after `EndTask` gets XP's "応答を待っています" (waiting for a response) dialog.
- The ghost's icon is the window's X icon, which the WM writes the same way as for Linux windows (because another process cannot get the Win32 icon without asking the window).

## Icons

- The WM reads the icon of a Linux window from `_NET_WM_ICON` (or, if absent, the pixmap in `WM_HINTS`) and writes it to `icon-XID.argb`.
  - The format is `W4I1`, then width and height (32-bit, little endian), then the straight ARGB pixel array.
  - The proxy creates an HICON from it.
- The XP taskbar reads the icons of other processes' windows with `WM_GETICON` and `GetClassLongPtr`. Wine does not allow reads across processes. So patch `win32u-external-foreign-icons`, only with opt-in, registers the icon pixels with wineserver so that they can be read.

## Key handling

- **Alt+Tab**: the WM grabs the keyboard while Alt is held and writes `switch.tsv`. The proxy draws the XP switcher window. On commit, the proxy sends `switch XID`, and the WM activates that window. If the proxy is not running, the WM cycles through the windows itself.
  - The switcher shape differs per shell (`YESTERDESK_NT_SWITCHER`): there are XP (default), ReactOS and Windows 7 shapes.
  - The Windows 7 shape is drawn with the parts of the `AltTab` class of the theme (aero.msstyles), and its entries include "Desktop" (selecting it minimizes all windows).
  - Entries are ordered by most recent activation (from LunaticOS). In Windows, an activated window rises, so the Z order gives this order. Here, activating the frame of a Linux window does not change the Win32 Z order, so the proxy remembers the order.
  - The proxy itself makes the selected window the Win32 foreground window (it shares input with the foreground thread to ask).
  - As in XP, windows linked by ownership are merged into one entry, for the first visible one.
  - An application with a modal dialog open appears in the list, and selecting it activates the dialog.
  - A dialog whose owner is hidden (file properties, the Run dialog) appears in the list even without a taskbar button.
  - Tool windows, and dialogs beside a visible owner, have no entry of their own.
- **Windows key and Ctrl+Esc**:
  - When a Wine window has the focus, the WM passes these keys to Wine unchanged (with patch `win32u-external-task-list-keys` the Start menu opens, and Wine also handles hotkeys such as Win+R).
  - When a Linux window has the focus, the WM receives the keys until the Windows key is released and writes them to `shellkeys.tsv`, and the proxy injects them into Wine with `SendInput`.
- **Ctrl+Alt+Del and Ctrl+Shift+Esc**: the WM grabs both and writes `task-manager` to `shellkeys.tsv`. The proxy starts Task Manager (`taskmgr.exe`), or brings it forward if it is already open.
  - XP, Windows 7 and Windows 2000 use the genuine Task Manager from the user's installation media (the 64-bit one for Windows 7). ReactOS uses Wine's.
  - In each of them, the process list includes Linux processes, and the user can end them from there (patches `ntdll-external-linux-processes`, `taskmgr-linux-processes-and-layout`, `ntdll-external-windows-task-manager`).
  - When minimizing leaves no active window, the WM gives the focus to the desktop, so the keyboard is never left reaching nothing (from LunaticOS).
- **Window snapping (Windows 7 shell only; `window_snap`)**: the proxy receives Win+←/→/↑/↓, Win+Shift+arrow and Win+Home with `RegisterHotKey`, and snaps the foreground window (or, if a Linux window has the focus, its frame) to the left or right half of the work area, or maximizes, restores or minimizes it.
  - The proxy remembers the position before snapping, and Win+↓ or Win+arrow to the opposite side restores it.
  - The proxy learns of title bar drags from the EVENT_SYSTEM_MOVESIZESTART/END events that Wine's move loop sends (patch `win32u-external-window-snap`).
  - When the pointer is at the left, right or top edge of the screen, the proxy shows the destination with the same hatched outline as the XP drag frame, and snaps the window on release.
  - The proxy sets `YesterDeskNtSnapRestore` on a snapped window, and when the user drags the window away, Wine restores its original size.
  - When the user drags the title bar of a maximized window, Wine restores the original size and continues moving it (when `YESTERDESK_NT_WINDOW_SNAP=1`).
  - The proxy performs vertical maximize (Win+Shift+↑, or dragging the top or bottom frame edge), moving to the adjacent monitor, and minimizing the other windows (Win+Home, or a shake: reversing direction 3 times within 1 second while dragging the title bar) with `SetWindowPos` and the like.
  - The proxy also sets `YesterDeskNtSnapRestore` on a vertically stretched window, so that a title bar drag restores the original height.
