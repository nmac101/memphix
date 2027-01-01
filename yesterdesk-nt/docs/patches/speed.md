# speed: Speed

These patches do the following:

- reduce the queries that are repeated when a folder window opens or a program starts
- reduce the communication with wineserver and the X server, and the drawing computation, when windows are created, drawn and resized (the pixels do not change)
- make login, program startup and system calls faster

Many of them help every program.

Other speed patches also use the shared page of `ntdll-external-registry-remembered`.

## `ntdll-external-registry-remembered`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll, server: do not ask again for the same registry keys and values while they have not changed.

Reason: each time Explorer opens one window, it opens, reads and closes the same keys dozens of times, and asks for keys that do not exist just as often.

How it works:

- wineserver writes the number of changes to keys and values to a shared page (`include/wine/shared_changes.h`).
- While the number is the same, ntdll answers for the keys that did not exist and the values that it has read.
- ntdll keeps the handle of a closed key, and hands it out at the next open of the same kind. This excludes threads with a different token, keys for which change notification was requested, and similar cases.

## `ntdll-external-registry-values-in-lists`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll, server: when registry values are read in order, receive the values from the second one onward in one batch, and use the batch until any value or key changes.

Before: each program that started asked about 190 times for the font list.

ntdll also reads the DLL load order (DllOverrides) in the same way, and looks up names locally.

Evidence: `tests/registry-values-list.sh`, `tests/dll-overrides-change.c`

## `uxtheme-external-profile-fonts-remembered`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: does not read the theme's font settings again while the registry does not change.

## `uxtheme-external-open-theme-without-server`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme, server: stop asking wineserver each time a theme is opened (65 → 0.55 µs).

Programs open a theme each time they draw a title bar, menu or scroll bar.

uxtheme checks the theme change signal only after some registry value has changed (the counter of `ntdll-external-registry-remembered`).

Evidence: 1000 rows of a list box went from 255 → 122 ms.

## `uxtheme-compare-names-without-locale`

Scope: every program (no opt-in)

uxtheme: compares names in a theme without the language's sort order table when the names are ASCII only (the result is the same).

Before: this comparison took most of the theme loading time (about 60 ms at each startup on the same PC).

## `ntdll-external-last-time-zone-first`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll: checks the time zone found last time first, instead of going through all the registry time zones in name order each time a program starts.

Evidence: at the startup of a small program, requests to wineserver went from 1148 → 174.

When the conditions differ from last time, ntdll goes through all time zones, as before.

Test: `tests/time-zone-lookup.sh`

## `combase-one-endpoint-per-process`

Scope: always

combase: uses one COM (Component Object Model) endpoint (RPC endpoint; RPC means remote procedure call) per process instead of one per apartment. This is the same as Windows.

Before: an endpoint cannot be deleted, and one thread can wait for at most 64 of them. After 62 folders had been opened (closing them did not reduce the count), no folder opened until the next login.

## `ntdll-read-a-folder-once-for-a-missing-name`

Scope: every program (no opt-in)

ntdll: when looking for a name that does not exist, reads the folder only once instead of twice. The second read looked for reparse points.

In listings, ntdll reads the reparse point attribute only for files that can have it.

Evidence, in a folder of 5000 entries (`tests/find-file-names.c`):

- one missing name: 3.5–5.4 → 2.2 ms
- listing: 44 → 25–36 ms

## `kernelbase-shell-counters-in-shared-memory`

Scope: every program (no opt-in)

kernelbase: keeps the counts of the shell counters in shared memory, and does not ask wineserver.

A shell counter is a semaphore named `shell.{GUID}`. XP and 2000 read the counters about 7 times per file to learn of setting changes.

Evidence: a folder of 5000 entries appears in 0.75–0.9 seconds instead of 4.0 (`tests/shell-counters.c`).

## `win32u-external-directuser-rests-between-steps`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, user32: make DirectUser (XP's DUSER.dll, the task pane on the left of a folder) wait for messages between animation frames.

Before: DirectUser repeated a check with a wait time of 0 without pause, and one Win+E woke wineserver about 5000 times. With the patch it is about 130 times.

The patch applies only to calls that go through DirectUser's hook.

## `uxtheme-external-frame-painted-once`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: draws the theme frame only once per resize (before, twice).

- The corner shape is rebuilt only when the size, the part or the theme changes (before, 3 times).
- The bitmaps used for scaling are kept and reused (before, about 75 bitmaps were created per resize).

The pixels do not change.

## `win32u-uxtheme-external-folder-resize`

Scope: external shells (the caret, window station and work bitmap changes always apply; the result is the same)

win32u, uxtheme, winex11, server: speed up resizing and repainting of folder windows.

These do not ask the server:

- the queries made each time a child window is moved (window shape, parent's client area, the window at the top left)
- `BeginPaint` of a window without a caret
- `SetCursor` with the same cursor
- getting the window station

Other changes:

- Theme parts draw only the visible areas. The 9 pieces (corners, edges and center) are assembled and then drawn in one operation.
- The Expose events for the new edges of a window with rounded corners are merged (about 5 transfers per resize become 3).
- winex11 does not ask X again for the size hints that winex11 itself sent.
- There are separate work bitmaps for wide and tall shapes, and they are not created again for each drawing.

The pixels do not change.

Test: `tests/theme-part-clip.c`

## `uxtheme-external-copy-rows`

Scope: parts drawn with `draw_pieces`

uxtheme: copies the pictures of stretched parts by rows or by runs of the same color, not one dot at a time.

It avoids 64-bit division on 32-bit.

The pixels are the same.

Test: `tests/theme-part-clip.c`

## `win32u-external-window-creation`

Scope: external shells (the queries for the owner and similar always apply; the result is the same)

win32u, user32, server: omit the following:

- updating the parent window each time a child window is created or destroyed
- repainting hidden windows
- WinEvents that nobody asked for
- queries for the window's owner, the default keyboard layout, and the window to notify of icon changes (`win32u-external-shared-window-icons`)

With `WINEVENT_TOPLEVEL_ONLY`, a custom flag of `SetWinEventHook`, the bridge is not told about child windows.

## `server-win32u-external-fewer-resize-requests`

Scope: external shells (the `GetProp` change applies to all)

server, win32u: reduce the queries to wineserver when a window is resized by about 15 %.

- The visible region of a DC (device context) is reused until a related window changes.
- The number of windows with a pending erase is kept in shared memory. When there are none, win32u does not ask.
- `WM_NCPAINT` of a window without a frame does not get a DC.
- Up to 512 `GetProp` answers are remembered.

Test: `tests/visible-region-changes.c`

## `win32u-external-window-order-shared`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, winex11, server: read the windows' Z order, parent, and first and last child from shared memory.

- `GetWindow`, `SetWindowPos` and `DestroyWindow` no longer need requests.
- Handles of menus and `DeferWindowPos` are received 16 at a time, and are also returned in batches when freed.
- `GetProp` on a window that has never had a property set is answered without asking.
- winex11 stops examining all windows of the desktop for each popup.

Tests: `tests/window-order.c`, `tests/handle-groups.c`

## `win32u-external-visible-with-update`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, server: when erasing the background and when painting, receive the window's visible region together with the update region. This reduces 2 server requests to 1.

win32u does not use the visible region if the window moved in between.

Test: `tests/paint-visible.c`

## `win32u-user32-external-transparent-blt-in-one-step`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, user32: do a `TransparentBlt` to a 32-bit destination with one write, instead of a mask and 4 transfers (38 → 2 µs; the result is the same down to the 4th byte).

A `FillRect` with a width or height of 0 returns without doing anything.

XP's folder windows use both heavily.

Test: `tests/transparent-blt-targets.c`

## `winex11-external-no-alpha-for-opaque-windows`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

winex11: when sending a 24-bit window to the screen, does not rewrite the unused 4th byte pixel by pixel.

## `win32u-scroll-bar-arrows-when-changed`

Scope: every program (no opt-in)

win32u, uxtheme: draw scroll bar arrows only when the enabled/disabled state changes.

When a value is set again, only the track and the thumb are drawn. This is the same behavior as measured on XP. They are drawn even if the value is the same.

Test: `tests/scroll-bar-repaint.c`

## `win32u-faster-halftone-stretch`

Scope: every program (no opt-in)

win32u: makes `HALFTONE` scaling up and down of 32-bit images about 4 times faster (the resulting pixels are the same).

Reason: a wallpaper stretched to fit the screen is scaled again each time it appears from under a window.

Evidence: 800x600 → 1920x1200 went from 55.6 → 12.6 ms.

## `winex11-win32u-remember-font-answers`

Scope: common (all)

winex11, win32u: remember the font antialiasing settings and the glyph numbers of characters.

## `win32u-external-metrics-cache`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: remembers the results instead of creating 3 fonts and measuring their height on each `GetSystemMetrics` or `AdjustWindowRect`.

Adding or removing a font discards the remembered results.

Test: `tests/metrics-cache.c`

## `win32u-external-keep-more-fonts`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: keeps up to 48 fonts, with their glyph images, after use (glyph images up to 2 MB in total).

After a font is added or removed, win32u does not use a font that was selected before. This fixes a problem: a font stayed with substitute glyphs right after it was added.

Test: `tests/font-cache.c`

## `server-save-registry-keys-created-by-full-path`

Scope: every program (no opt-in)

server: also saves registry keys that were created by full path (no parent passed to `NtCreateKey`).

Before: such a key, and later changes under it, were not saved, not even at exit, until some other part of the same file changed.

The server also notifies programs that watch the parent for changes.

Test: `tests/registry-saved.c`

## `server-write-the-registry-less-often-and-faster`

Scope: every program (no opt-in)

server: does not write a registry that has not changed, and writes the registry faster (5 MB in 16 ms instead of 42; not a single byte of the content changes).

Before: the server always wrote everything 30 seconds after startup, and all programs stopped during that time.

## `combase-find-a-started-server-sooner`

Scope: every program (no opt-in)

combase: checks for a started COM server after 20 ms and then at growing intervals, instead of every 1 second.

Evidence: a server that is ready quickly can be used in 0.2 seconds or less instead of 1.03.

The upper limit of the wait (30 seconds) is the same.

Test: `tests/com-server-start.c`

## `win32u-list-of-fonts-in-a-file`

Scope: every program (no opt-in)

win32u: records the font list in `PREFIX/.fonts-*.list`, and programs that start later read it.

win32u rebuilds the list if the size, time or inode of any original font, folder or fontconfig setting has changed.

Before: every startup opened all fonts (632 typefaces, about 0.2 seconds on a power-saving laptop).

## `user32-external-copyimage-return-original`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: `CopyImage` with `LR_COPYRETURNORG` returns an icon or cursor of the matching size as is, without copying it (the same as XP on real hardware).

Before: the XP shell read about 200 icons again at login.

Test: `tests/copy-icon.c`

## `wineboot-external-desktop-beside-services`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

wineboot: starts the desktop process (`explorer.exe /desktop`) early, alongside the services.

Before: the shell started the desktop process after all services had started, and then waited for the graphics check to finish.

## `ntdll-server-calls-without-signal-masks`

Scope: every program (no opt-in)

ntdll: replaces the 2 system calls that block and restore signals around each wineserver request with a per-thread flag (x86_64).

ntdll sends a SIGUSR1 (suspend, APC (asynchronous procedure call)) or SIGINT that arrived during a request again after the request.

Test: `tests/suspend-while-calling.c`

## `ntdll-server-own-ntsync-interface`

Scope: every program (no opt-in) (Linux 6.14 or later with the `ntsync` module loaded)

ntdll, wineserver: make ntsync (events, mutexes and semaphores inside the Linux kernel) usable regardless of the headers of the build environment.

Before: releases built on Debian 13 did not include ntsync.

Without `/dev/ntsync`, wineserver does the work, as before.

Evidence:

- setting and waiting on an event: 41 → 0.7 µs
- a round trip with another thread: 41 → 19 µs

## `wow64-cheaper-user-callbacks`

Scope: every program (no opt-in)

wow64, wow64cpu: when Wine's Unix side calls a 32-bit program's window procedure or similar, read and write the registers without system calls, and also omit the stack unwind on return.

One call takes one third of the time. This helps all 32-bit programs.

## `winebuild-strip-one-at-a-time`

Scope: only Wine installations that were built the same way as the releases

winebuild: processes modules one at a time when `make install` strips unneeded information from them.

Before: when the modules were passed together, the strip of Debian 13's MinGW packed the file alignment of the second and later files from 4096 → 512 bytes. Wine could not share such modules and read them into memory for each process (1323 of 1353 modules in v0.20.0).

`wine/build.sh` checks the alignment at the end.

## `ntdll-external-registry-values-by-name`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll: when a second value of the same key is read, receives all the remaining values in one batch (the list of `ntdll-external-registry-values-in-lists`).

After that, ntdll answers locally, including for values that do not exist, until some key or value changes.

This covers all keys that the process opened or created. Before, keys such as keys with long paths were not remembered.

Evidence: value queries at the startup of Windows 7's Explorer went from about 7100 → 1400 (`tests/registry-values-by-name.c`).

## `ntdll-server-external-no-token-known`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll, server: for a thread that does not have its own token, ntdll answers "none" without asking wineserver.

Before: the class registry and COM asked every time, about 2200 times at the startup of Windows 7's Explorer.

When another thread or process gives the thread a token, the server reports it through the shared page (`ntdll-external-registry-remembered`).

Test: `tests/thread-token.c`

## `gdiplus-blend-bitmap-rows`

Scope: every program (no opt-in)

gdiplus: does fills and blending onto bitmaps row by row instead of with one function call per pixel.

Evidence for 640x480: a fill went from 4.5 → 1.5 ms, and a translucent fill went from 6.0 → 2.4 ms.

The resulting pixels are the same as before.

## `gdiplus-sample-fewer-rounding-switches`

Scope: every program (no opt-in)

gdiplus: switches the rounding mode less often when computing the pixels of scaled or rotated images and of texture brushes.

Evidence: a 640x480 upscale in a 32-bit program went from 148 → 20 ms.

The resulting pixels are the same as before. The hashes of the probe's 872 cases match on both 64-bit and 32-bit.

## `edit-wrap-long-paragraph-item-widths`

Scope: every program (no opt-in)

user32, comctl32: in a multiline edit control with wrapping, remember the widths of each Uniscribe item and add them up.

Before: the control analyzed the whole rest of the paragraph for each line.

Evidence: one key press in the middle of a 20,000-character paragraph went from 153 → 33 ms in Japanese.

The line breaks are the same as before. The probe's 672 cases × 2 classes match on both 64-bit and 32-bit.
