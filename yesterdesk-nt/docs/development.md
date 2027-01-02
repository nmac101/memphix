# Development

If you only want to use the project, `scripts/setup.sh` is enough ([setup.md](setup.md)). This document gives the steps for changing the patches or the bridge and trying the changes.

Abbreviations used in this file: WM = window manager, prefix = Wine prefix, DPI = dots per inch.

## Repository layout

- `wine/`: the base Wine (`upstream.env`), the patches (`patches/` and `series`) and the build script (`build.sh`).
- `bridge-wm/`: the X11 WM (`wm.c`), the Win32 proxy (`proxy.c`), the tray bridge (`tray.c`) and an investigation tool (`inspect.c`).
- `session/`: session startup and supervision.
  - `supervisor.c` supervises the session; `screen.c` handles screen locking and similar functions.
  - `notify.c` handles notifications from Linux applications.
  - The resident C watchers are `*.c`; `bridge-wm/build.sh` builds them.
  - `linux-apps.c` builds the Start menu of Linux applications.
  - `wine.c` is `yesterdesk-nt-wine`, which you use from outside the session. Its Wine environment comes from the same `shells.c` that the supervisor uses.
  - The folder also contains the session registration.
- `w4w/`: `w4w`, a tool written in Go (`w4w/build.sh` builds it to `.local/bin/w4w`). [w4w/README.md](../w4w/README.md) has the details. `w4w` does the following:
  - extracts only the needed files from an ISO (`w4w extract` and so on)
  - determines the language of XP (`w4w media`)
  - creates a prefix (`w4w create`)
  - updates a prefix (`w4w stage`)
  - sets the appearance and DPI (`w4w display`)
  - applies registry settings (registry profile)
  - applies patches (`w4w patch-state`)
  - provides tools that you run by hand: saving and restoring saved DACLs (discretionary access control lists) with `w4w dacl-backup`, showing the permissions of a path with `w4w show-rights`, and fixing the permissions of existing shares with `w4w share-rights`
- `prefix/`: helper programs that run inside the prefix (`theme-settings.c` and so on; `bridge-wm/build.sh` builds them), and the switching of the DLL combination of the XP prefix (`profile.sh`).
- `greeter/`: the XP Welcome screen for LightDM, the logon and log off screens, and the XP cursors.
- `scripts/`: the all-in-one installer (`setup.sh`), the development chroot (`debian.sh`), Wine run through Box64 on ARM64 (`box64-wine.sh`) and the x86-64 libraries that Box64 Wine needs (`box64-libs.sh`).
- `tests/`: integration tests, and public API probes (C) that run on both Wine and real XP.
- `xp-explorer/helpers/`: helper programs of the XP shell:
  - notification area (`xptray.c`)
  - AutoPlay (`autoplay.c`)
  - Linux commands in "ファイル名を指定して実行" (Run) (`linuxrun.c`)
  - input suggestions for ReactOS (`roscomplete.c`)
  - network provider (`linuxnp.c`)
  - providers for sharing and accounts (`linuxshare.c`, `linuxaccounts.c`)
  - the entry point of "ユーザー アカウント" (User Accounts) (`linuxusers.c`)
- `resources/`: the project's own icons (the .iso icon and so on).
- `package/`: builds what goes into the Yesterdesk package (`build.sh`). See [README.md](../README.md).
- `localres/`, `.local/`: ISOs, extracted files, prefixes, builds, logs and screenshots. **Git does not track these folders.**

## Checks before a commit

```sh
.local/bin/w4w check-staged   # run in this folder
```

The check rejects files in `localres/` and `.local/`, PE (Portable Executable) files, registry hives, fonts, and binaries that contain NUL. The check also rejects such files added with `git add -f`. The only exception is the icons (.ico) in `resources/`.

## Development environment in a chroot

The host needs git, sudo and debootstrap, and at least 15 GB of free space. The chroot is created in `.local/debian`. Inside the chroot, `/work` is this folder.

```sh
scripts/debian.sh init
scripts/debian.sh run /bin/bash
```

Build as follows inside the chroot.

```sh
cd /work
./wine/build.sh > .local/wine-build.log 2>&1    # fetch Wine, apply patches, build
# to watch progress: .local/bin/w4w progress .local/wine-build.log Wine -- ./wine/build.sh
./bridge-wm/build.sh                            # .local/bridge (proxy.exe, linux-launch.exe, etc.)
./tests/build.sh                                # probes
./w4w/build.sh                                  # .local/bin/w4w (the Go tool)
.local/bin/w4w extract localres/WindowsXPSP3.iso .local/assets
Xvfb :95 -screen 0 1280x800x24 -nolisten tcp > .local/xvfb.log 2>&1 &
export DISPLAY=:95 WINE=/work/.local/wine-install/bin/wine
.local/bin/w4w create .local/assets .local/prefix-dev --home /home/builder --wine "$WINE"
```

- You can change the locations and the parallel job count of `wine/build.sh` with `WINE_SOURCE`, `WINE_BUILD`, `WINE_INSTALL` and `JOBS`.
- Wine is built with the new WoW64 (Windows 32-bit on Windows 64-bit) mode (`--enable-archs=i386,x86_64`), so i386 libraries are not needed.
- After you change a patch, **build and verify from configure with a new source directory and a new build directory**. A reused build directory keeps old objects, so you will not notice omissions (such as a header registration).
- After you change `w4w/`, check that it also compiles for 386 and arm64, which the releases distribute (`cd w4w && GOARCH=386 go vet ./...`, and also with `GOARCH=arm64`). Also run `gofmt -l .` and `go test ./...`.
- `w4w extract` and `w4w create` stop if the output destination already exists. To redo a step, create the output under another name.

## Patches

```sh
.local/bin/w4w patch-state SOURCE wine/patches --apply   # do all patches apply to unmodified Wine 11.0?
```

[patches.md](patches.md) has the list of patches, the folder organization, the format, how to add a patch, and how opt-in is determined. Do not ship direct changes to `.local/wine-upstream` as a deliverable; always turn the changes into patches.

## Manual installation

To install without `setup.sh`, create Wine, the bridge, the extracted files and the prefix as above, and write `~/.config/yesterdesk-nt/session.json` (the keys are in [setup.md](setup.md#configuration-files)).

```sh
./session/install.sh                         # /usr/local/bin/xp-shell-session and the xsessions registration
./greeter/install.sh /absolute/path/assets   # optional: Welcome screen
```

The startup script that `session/install.sh` installs points to this checkout. If you move the checkout, run `session/install.sh` again.

## Updating an existing installation

1. Stop the session and make sure that wineserver has exited.
2. Replace the Wine install.
3. Run `.local/bin/w4w stage --wine "$WINE" "$WINEPREFIX"`.
   - `w4w stage` detects a wine.inf update and then runs wineboot, re-registers XP's COM (Component Object Model) classes, applies the registry profile and places the XP DLLs.
   - `w4w stage` also runs automatically at session startup.
   - The prefix update by wineboot happens only once. During the update, `.update-timestamp` contains `disable:w4w-update`, so Wine does not start an update by itself. After the update finishes, the wine.inf timestamp is written there.
   - If an update stops partway, the next stage redoes it (`UpdateWine` in `w4w/internal/shellprefix`).
4. Rebuild the bridge with `bridge-wm/build.sh` and restart the session.

To change the appearance and DPI, stop the session and then run `.local/bin/w4w display --theme luna|classic --menu xp|classic --dpi N`.

- `--theme` also changes the wallpaper, as XP themes do. `classic` has no wallpaper; `luna` has Bliss.
- N is the same as on XP: 96 (normal), 120 (large size), or a custom value from 19 to 480.
- The session passes the same DPI to Linux applications (`Xft.dpi`, fontconfig, cursor size, and GTK's `GDK_SCALE` at 192 or more; `session/dpi.c`).
- The DPI of the Welcome screen is set by `"dpi"` in `/etc/yesterdesk-nt/greeter.json`. It is a machine-wide setting, as on XP.

## Importing from existing XP hives

`w4w hive-to-reg` reads hives read-only and converts them; it does not use hivex. It handles only namespace CLSIDs and a limited set of NLS (National Language Support) values. It does not migrate services, drivers, logon settings or product information.

```sh
.local/bin/w4w hive-to-reg --software .../SOFTWARE --system .../SYSTEM --output .local/shell-hive.reg
```
