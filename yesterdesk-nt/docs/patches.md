# Wine patches

`wine/patches/` contains the patches that are applied to unmodified Wine 11.0 (the commit in `wine/upstream.env`). The patches are placed in one folder per area. Only `wine/patches/series` holds the order of application (one line is `FOLDER/NAME.patch`, applied from top to bottom).

`wine/build.sh` applies the patches. `w4w patch-state` performs the actual application (for a partially patched source, it applies only the missing patches).

A patch is referred to by its name (the file name without `.patch`; for example `uxtheme-theme-sys-color-index`). Names do not collide even across folders, and names are never changed. Until 2026-12-27, patches had 4-digit numbers.

## Opt-in (`YESTERDESK_NT_EXTERNAL_SHELL`)

The changes made for the XP shell take effect only in processes that have the environment variable `YESTERDESK_NT_EXTERNAL_SHELL`. The session (`session/supervisor.c`) and the prefix helper tools set this variable. Running an ordinary Windows app on the same Wine behaves no differently.

The `Scope:` line of each patch in `patches/FOLDER.md` says where it takes effect.

- The check is concentrated in one function, `yesterdesk_nt_external_shell()` in `include/wine/yesterdesk_nt.h`, which `include-external-shell-check` adds. ntdll uses an Rtl (run-time library) function, and wow64.dll (`wow64-external-xp-shell-native`) uses an ntdll function, to read the same variable.
- The following take effect without opt-in:
  - Fixes of documented Win32 behavior: most of `wine-fixes`; the APIs that the XP components in `shell-base` call (7 patches such as `services-xp-scm-readiness`); `uxtheme-parent-background-origin`; `uxtheme-classic-metrics-exports`; `uxtheme-display-properties-styles`; `uxtheme-negative-theme-margins`; `apphelp-advapi32-run-checks`; `uxtheme-export-ordinals`; `uxtheme-is-theme-active-by-policy`.
  - `winex11-export-window-identity` and `user32-shell-hook-subscriptions`, which do not change the look or behavior of ordinary apps.
  - In `win7-shell`, most of the APIs that the Windows 7 shell calls and of the Wine fixes.
  - Theme fixes that take effect only for version 4 styles (the 7 patches of `theme` from `uxtheme-msstyles-format-4` to `uxtheme-min-part-size`).
- `user32-external-session-request` takes effect only when `YESTERDESK_NT_SESSION_REQUEST` is set.
- `explorer-external-folder-shell` additionally takes effect only when `YESTERDESK_NT_FOLDER_SHELL` is set (a session that leaves folder windows to the shell's own explorer sets it).
- A ReactOS shell session also sets `YESTERDESK_NT_SHELL=reactos`. In that case `comctl32-external-themed-shell-controls` does not substitute the components meant for XP.
- Changes described as "XP session" take effect only when `YESTERDESK_NT_EXTERNAL_SHELL` is set and `YESTERDESK_NT_SHELL` is not set (an XP shell session). They do not affect the ReactOS or Windows 7 shells.
- In `win7-shell`, many of the patches for the Windows 7 shell session and look take effect only when `YESTERDESK_NT_EXTERNAL_SHELL` is set and `YESTERDESK_NT_SHELL=win7`.
  - `server-external-stored-dacl` decides from the environment that wineserver was started with.
  - The check of the shell kind is concentrated in one function, `yesterdesk_nt_shell()`, in the header of `include-external-shell-check`.
  - In that case `uxtheme-external-win7-taskbar` disables the XP-oriented replacements of `uxtheme-external-taskbar-background` and `uxtheme-external-clock`.

## List

Each folder of `wine/patches/` has a document here with one heading for each patch:

- [patches/wine-fixes.md](patches/wine-fixes.md): fixes of Wine in general
- [patches/shell-base.md](patches/shell-base.md): what every external shell needs
- [patches/display.md](patches/display.md): X11, monitors, the bridge
- [patches/window.md](patches/window.md): where windows are and how they move
- [patches/text-gdi.md](patches/text-gdi.md): text and the pixels of GDI
- [patches/controls.md](patches/controls.md): controls
- [patches/theme.md](patches/theme.md): themes (uxtheme)
- [patches/xp-reactos.md](patches/xp-reactos.md): the shells of XP and ReactOS
- [patches/win7-shell.md](patches/win7-shell.md): the shell of Windows 7
- [patches/win7-control-panel.md](patches/win7-control-panel.md): Windows 7's Control Panel and user accounts
- [patches/win2k.md](patches/win2k.md): the shell of Windows 2000
- [patches/storage.md](patches/storage.md): drives, discs and removable media
- [patches/network.md](patches/network.md): connections, network drives, shares, accounts, access rights
- [patches/printing.md](patches/printing.md): printing
- [patches/settings.md](patches/settings.md): settings of the shell that change Linux
- [patches/sound.md](patches/sound.md): volume and sounds
- [patches/taskmgr.md](patches/taskmgr.md): Task Manager
- [patches/console.md](patches/console.md): the console
- [patches/speed.md](patches/speed.md): speed
- [patches/backports.md](patches/backports.md): fixes from newer Wine, Wine Staging and Proton

In each document:

- The patches are in the order of `series`. Later patches use the code of earlier ones. The folders do not affect the order, and patches in different folders may change the same file.
- `Scope:` says where the patch takes effect.
- `Before:` says what was wrong without the patch. It is not how things are now.
- `Windows:` and `Evidence:` say how the behavior is known: a measurement on a real Windows, a public document, or a test in `tests/`.
- A number after "LunaticOS" is the number that the patch had there.

## Format

- The file is `wine/patches/FOLDER/DLL-[external-][win7-]CONTENT.patch`. Do not add a number.
  - `external` marks a patch that takes effect only with opt-in.
  - `win7` marks a patch for the Windows 7 shell (`external-win7` takes effect only when `YESTERDESK_NT_SHELL=win7`).
  - A patch that spans several DLLs uses `dlls` as the DLL part.
  - The name must not collide with the names of patches in other folders either.
- The file starts with `From:` and `Subject: [PATCH] DLL: CONTENT`. The body is written in English and contains whichever of the following items are needed. Refer to other patches by name.
  - `Purpose:` the purpose
  - `XP behavior:` / `Windows behavior:` the behavior measured on real XP or Windows 7 (on the reference virtual machine (VM), through public APIs and the screen)
  - `Wine before:` Wine's behavior before the change, and its cause
  - `Change:` the content of the change
  - `Evidence:` the tests (`tests/`) or measurements that support the change
  - `Scope:` where the change takes effect (opt-in or not, target windows or classes)
  - `Old patches:` the numbers from before the first reorganization (2026-10-10) (left as they were when written)
- After the body come `---`, a diffstat, and a diff in `git diff` form.

## Adding a patch

- Put the file in the folder for its area and add one line at the end of `series`. Do not add a number, and do not change the names or order of other patches. Create a new folder only when no folder fits.
- If a change fixes an existing patch and the later patches still apply as they are, include the change in that patch. If they would no longer apply, make a new patch and add it at the end.
- Add a heading with the patch's name, a `Scope:` line and the text at the end of `docs/patches/FOLDER.md`. A `w4w` test (`TestPatchLayout` in `w4w/internal/patchstate`) checks for mismatches between `series`, the files and these documents.
- Limit behavior for the XP shell with `yesterdesk_nt_external_shell()`. A fix of documented Win32 behavior that is also correct for ordinary Wine apps is not opt-in (the same treatment as the `wine-fixes` patches).
- Confirm with `.local/bin/w4w patch-state SOURCE wine/patches --apply` (`SOURCE` is a folder with Wine's source) that all patches apply to unmodified Wine 11.0.
- In a WoW64 build, the PE (Portable Executable) modules are built for both i386 and x86_64.
  - Give structures that are passed between processes fixed handle widths and sizes (`shell32-external-notify-icon`).
  - Make floating-point results on the Unix side round the same way in 32bit and 64bit (`winex11-external-drop-shadow`).
- When you add a new file, verify by running configure and building with a fresh source and a fresh build directory. In a reused build directory you will not notice omissions from the Makefile lists or stale objects.
