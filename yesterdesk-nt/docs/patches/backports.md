# backports: fixes from newer Wine, Wine Staging and Proton

These patches contain changes that other people made after Wine 11.0. There is one patch for each part of Wine. The start of each patch lists its changes with their author and the commit, or the Wine Staging patch, that they are from.

- All of them are under the LGPL 2.1 or later, as Wine is.
- Tests are left out. "(adapted)" at a commit means that it was changed to fit the patches before it.
- When Yesterdesk moves to a newer Wine, remove the changes from "Wine": that version contains them. Keep those from Wine Staging and Proton if that version still lacks them.
- Left out on purpose: workarounds for one game, Vulkan, Wayland, and large redesigns.

## `backport-include`

Scope: all

3 changes to include: 2 from Wine, 1 from Wine Staging.

## `backport-advapi32`

Scope: all

1 change to advapi32: 1 from Wine.

## `backport-comctl32`

Scope: all

19 changes to comctl32: 15 from Wine, 4 from Wine Staging.

## `backport-comctl32-v6`

Scope: all

5 changes to comctl32_v6: 5 from Wine.

## `backport-comdlg32`

Scope: all

5 changes to comdlg32: 4 from Wine, 1 from Wine Staging.

## `backport-d3drm`

Scope: all

19 changes to d3drm: 19 from Wine Staging.

## `backport-ddraw`

Scope: all

10 changes to ddraw: 6 from Wine, 2 from Proton, 2 from Wine Staging.

## `backport-explorer`

Scope: all

1 change to explorer: 1 from Wine Staging.

## `backport-gdi32`

Scope: all

5 changes to gdi32: 5 from Wine.

## `backport-gdiplus`

Scope: all

76 changes to gdiplus: 76 from Wine.

## `backport-inseng`

Scope: all

1 change to inseng: 1 from Wine Staging.

## `backport-kernel32`

Scope: all

2 changes to kernel32: 1 from Wine, 1 from Wine Staging.

## `backport-kernelbase`

Scope: all

4 changes to kernelbase: 4 from Wine.

## `backport-mciavi32`

Scope: all

5 changes to mciavi32: 5 from Wine.

## `backport-mmsystem`

Scope: all

2 changes to mmsystem: 2 from Wine Staging.

## `backport-mshtml`

Scope: all

9 changes to mshtml: 8 from Wine, 1 from Wine Staging.

## `backport-msi`

Scope: all

30 changes to msi: 29 from Wine, 1 from Wine Staging.

## `backport-msvcrt`

Scope: all

2 changes to msvcrt: 2 from Wine.

## `backport-msvfw32`

Scope: all

1 change to msvfw32: 1 from Proton.

## `backport-ntdll`

Scope: all

10 changes to ntdll: 7 from Wine, 3 from Proton.

## `backport-ole32`

Scope: all

9 changes to ole32: 9 from Wine.

## `backport-oleaut32`

Scope: all

18 changes to oleaut32: 17 from Wine, 1 from Wine Staging.

## `backport-quartz`

Scope: all

10 changes to quartz: 10 from Wine.

## `backport-riched20`

Scope: all

7 changes to riched20: 6 from Wine, 1 from Wine Staging.

## `backport-server`

Scope: all

2 changes to server: 2 from Wine.

## `backport-shell32`

Scope: all

7 changes to shell32: 5 from Wine, 1 from Proton, 1 from Wine Staging.

## `backport-urlmon`

Scope: all

1 change to urlmon: 1 from Wine.

## `backport-user32`

Scope: all

14 changes to user32: 11 from Wine, 3 from Wine Staging.

## `backport-uxtheme`

Scope: all

2 changes to uxtheme: 2 from Wine.

## `backport-win32u`

Scope: all

19 changes to win32u: 19 from Wine.

## `backport-windowscodecs`

Scope: all

11 changes to windowscodecs: 11 from Wine.

## `backport-wined3d`

Scope: all

8 changes to wined3d: 6 from Wine, 1 from Proton, 1 from Wine Staging.

## `backport-winex11`

Scope: all

8 changes to winex11: 8 from Wine.

## `backport-wininet`

Scope: all

3 changes to wininet: 3 from Wine.

## `backport-winmm`

Scope: all

3 changes to winmm: 2 from Wine, 1 from Wine Staging.
