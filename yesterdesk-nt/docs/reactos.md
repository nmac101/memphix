# The ReactOS shell

The ReactOS shell session runs the `explorer.exe` of [ReactOS](https://reactos.org/), and the DLLs around it, in place of the XP shell, so that users can try the project without an XP ISO. The look is ReactOS "Classic" (the "Windows Standard" color scheme of Windows 2000). The session runs on the same Wine, the same bridge (WM (window manager), proxy windows, tray) and the same supervisor as the XP shell.

```sh
scripts/setup.sh --shell reactos --lang ja    # for English, --lang en
```

The user selects the session "**ReactOS Shell (Wine, X11)**" on the login screen. If the XP shell is also installed, both sessions are listed together.

## ReactOS files used

`w4w extract-reactos` downloads the official ReactOS release (`ReactOS-0.4.16-i386.zip` of `0.4.16-release` on GitHub), verifies its SHA-256, and extracts only the following from the ISO into `.local/assets-reactos`. The downloaded zip stays in `.local/dl`. `--zip` lets the user supply a local zip.

| Files | Use |
|---|---|
| `explorer.exe` | The shell, placed as `C:\ros\ros-explorer.exe` |
| `shell32`, `browseui`, `shdocvw`, `shlwapi`, `comctl32` (5 and 6), `zipfldr` | DLLs that only ros-explorer.exe uses |
| `msgina` | The "シャットダウン" (Shut Down) and "ログオフ" (Log Off) dialogs |
| `tahoma`, `tahomabd`, `Marlett`, `DroidSansFallback` | ReactOS's free fonts (see the note on DroidSansFallback below) |
| `user32.dll` | Read only for the cursors; the project builds the X cursor theme `yesterdesk-nt-reactos` from it |
| `Nebula.bmp` | ReactOS's default wallpaper |
| `.msstyles` of `lautus`, `lunar`, `mizu` | Optional themes (the default is Classic) |
| `calc`, `charmap`, `mspaint`, `wordpad`, `sndrec32`, `magnify`, `osk`, `sol`, `spider`, `winmine`, `cards.dll`, `inf/shortcuts.inf` | ReactOS's own accessories and games (see below) |

- DroidSansFallback provides the Japanese glyphs. .NET's WPF does not search this font, so Japanese text in WPF programs shows as □.
- The session places ReactOS's own accessories and games in `C:\reactos\apps`. They are kept separate because Wine's WordPad is in the system directory.
- The session creates their Start menu items once only, under the names in `shortcuts.inf`, as ReactOS Setup does. The folders are the same as for Linux applications ("アクセサリ" (Accessories) and "ゲーム" (Games)).

The project uses the 32-bit (i386) version. The 32-bit version runs on the same WoW64 32-bit path as the XP shell, and 64-bit ReactOS exists only as nightly builds.

### License

- ReactOS as a whole is GPL-2.0-or-later.
- Most of the sources of the DLLs used are LGPL-2.1-or-later (including those derived from Wine), and some files are GPL-2.0.
- The fonts have their own licenses (Bitstream Vera family, GPL with the font exception, Apache-2.0).
- yesterdesk-nt does not bundle ReactOS files. It only obtains them from the official release and uses them.
- Anyone who distributes the extracted files must follow the GPL and LGPL and point to the corresponding source (`source` in `manifest.json`, the `0.4.16-release` tag of ReactOS).

## Wine prefix (`w4w reactos`)

`.local/prefix-reactos` is a WoW64 Wine prefix (Wine configuration directory), built on the same approach as the XP prefix.

- DLL placement:
  - The ReactOS DLLs go in `syswow64` (shell32 and others are KnownDlls, so the directory next to the exe is not searched).
  - The prefix as a whole stays on Wine's DLLs (`builtin` in DllOverrides). Only `ros-explorer.exe` uses `native`, through AppDefaults.
  - Common Controls 6 goes in `C:\ros\comctl32.dll`, and only ros-explorer.exe uses it (Wine patch `ntdll-external-reactos-comctl32`; the same mechanism as `ntdll-external-win7-comctl32` for Windows 7).
  - The Wine assembly in `winsxs` stays as it is, and other programs use Wine's Common Controls 6. An earlier version replaced the Wine files, so other 32-bit applications did not create their buttons and edit controls.
- ReactOS's explorer becomes the shell only when `Shell` under `HKLM\...\Winlogon` holds its own file name. The prefix sets `Shell` to `ros-explorer.exe`.
- The `DllRegisterServer` of ReactOS's own shell32, browseui and shdocvw writes the COM (Component Object Model) registrations and similar data (32-bit view).
- The folder "開く" (Open) and "エクスプローラ" (Explore) verbs open with ros-explorer.exe (the same form as ReactOS's hivecls.inf).
- File type names:
  - Names that ReactOS's shell32 has are read from shell32.
  - Names that belong to programs not put in the prefix (ReactOS's Notepad, image viewer, registry editor) are written directly to the registry.
  - If a name cannot be read, the file list reopens that file every time it draws 1 row.
- Japanese UI (user interface) fonts:
  - In Japanese, the prefix links DroidSansFallback by FontLink to UI fonts such as Tahoma.
  - Wine rebuilds FontLink when started under a different locale. The prefix is therefore created in that locale, and `stage` re-adds the links before each session.
  - For places that FontLink does not reach (such as the address bar of folder windows) and for Linux applications, `setup.sh` also installs `fonts-noto-cjk` when the language is Japanese.
- In Japanese, the prefix gives the Start menu folders "スタートアップ" (Startup) and "管理ツール" (Administrative Tools) the same Japanese names as ReactOS (Wine creates them with English names). Wine uses the locations in User Shell Folders, so it uses the renamed folders as they are.
- Folders where ReactOS's shell32 places desktop.ini (Music, Pictures, Favorites, Start menu and others) show the same icons as in ReactOS. ReactOS marks such folders read-only, but Wine does not keep that mark on folders, so the prefix sets the system attribute instead.
- Appearance (set only when the prefix is created):
  - The theme is turned off (Classic).
  - ReactOS's default color scheme (`win32ss/gdi/ntgdi/stockobj.c`), metrics and fonts (`boot/bootdata/hivedef.inf`).
  - The Nebula wallpaper (filled).
  - "ログオフ" (Log Off) in the Start menu.
  - The "Internet" and "/" items of Wine's namespace are not shown on the desktop.
  - "ヘルプとサポート" (Help and Support) is not shown, because Wine has no Help.
- The input suggestions of "ファイル名を指定して実行" (Run) and the address bar (`CLSID_ACListISF`, browseui) go through the project's own `C:\ros\roscomplete.dll` (`xp-explorer/helpers/roscomplete.c`):
  - ReactOS 0.4.16 rebuilds the list while the thread that reads the suggestions is still running, so the shell could crash while the user was typing.
  - `roscomplete.dll` passes the calls to the browseui object through one at a time.
- The prefix fixes 1 byte of ReactOS 0.4.16's shell32.dll (`fixes` of `w4w reactos`; only when the SHA-256 matches the release file):
  - `CChangeNotifyServer::ShouldNotify` sends "a drive was added" (`SHCNE_DRIVEADD`) to every window.
  - `CDefView::OnChangeNotify` adds the drive as one of its own items. An "E:\" item therefore appeared in open folder windows when a drive was added.
  - The fix removes this bit from the mask `SHCNE_GLOBALEVENTS`, so that the notification reaches only My Computer windows and the folder tree.
  - The extracted file (from `w4w extract-reactos`) stays unchanged. The fix is applied to the copy in `C:\ros\native` in the prefix.
- File types:
  - The prefix registers extensions that Wine does not register, such as `.txt`, `.bat`, `.reg`, `.bmp`, `.png` and `.dll`, from ReactOS's `registry.inf`. It does not change extensions already in the prefix.
  - Images open in Paint (ReactOS's image viewer shimgvw.dll is not extracted).
  - The folder "開く" (Open) verb has only a command, as in ReactOS. The prefix deletes the `ddeexec` from Wine's `wine.inf`, because a folder put in "Run" did not open.
- `w4w reactos stage` runs before every session and restores the DLLs and registrations that a Wine update overwrote.

## Session

With `"shell": "reactos"` in session.json (`~/.config/yesterdesk-nt/reactos-session.json`), the supervisor behaves as follows.

- The supervisor starts `C:\ros\ros-explorer.exe` and uses `w4w reactos stage`. It does not show the XP welcome screen.
- The supervisor sets `YESTERDESK_NT_FOLDER_SHELL`:
  - The ReactOS shell opens Control Panel, Search, Win+E and a shortcut's "リンク先を開く" (Open target location) by launching `explorer.exe`.
  - The explorer.exe of this prefix is Wine's desktop manager.
  - With the patch `explorer-external-folder-shell`, Wine's explorer passes such launches to ros-explorer.exe.
- The supervisor sets `YESTERDESK_NT_SWITCHER=reactos`, and the proxy draws the Alt+Tab window in the ReactOS style (`appswitch.c`).

The bridge and the patches made for XP also apply to the ReactOS shell as they are (taskbar buttons, frames of Linux windows, Alt+Tab, the Windows key and Ctrl+Esc, notification area, logoff and shutdown).

The user shows Quick Launch by right-clicking the taskbar → "Toolbars" → "Quick Launch". The prefix creates the Quick Launch folder (`%APPDATA%\Microsoft\Internet Explorer\Quick Launch`); without the folder, ReactOS shows "Cannot create toolbar.". ReactOS 0.4.16's explorer does not save the toolbar layout (a limitation of ReactOS itself; it does not save toolbar folders either), so the user has to show Quick Launch again in each session.

## Themes (optional)

The default is Classic, but the user can also select ReactOS's 3 themes: `scripts/setup.sh --shell reactos --theme lautus` (`lunar`, `mizu`), or `.local/bin/w4w reactos theme PREFIX lautus`. Wine's uxtheme draws the themes (applied with `msstyles` of `prefix/theme-settings.c`). The Start button of the ReactOS themes has negative margins, so the Wine patch `uxtheme-negative-theme-margins` makes negative margin values readable.

## Login screen (optional)

`scripts/setup.sh --shell reactos --greeter` changes the LightDM login screen to the ReactOS one (`greeter/reactos-greeter.c`). The greeter draws the dialogs of ReactOS's msgina.dll ("Ctrl-Alt-Delete キーを押してください" (Press Ctrl-Alt-Delete) → "ログオン" (Log On), and "シャットダウン" (Shut Down)) over the ReactOS wallpaper with the Classic look (`greeter/rosdialog.c`). The greeter keeps the templates' layout and wording (Japanese and English) and the banner image. LightDM and PAM perform authentication.

- On "ようこそ" (Welcome), Ctrl+Alt+Delete advances to "ログオン" (Log On). With `"ctrl_alt_del": false` in `/etc/yesterdesk-nt/reactos-greeter.json`, the greeter shows "ログオン" from the start.
- The user name on "ログオン" is the user who last logged on from this screen (the same as Windows; when switching users in LightDM, the user being switched to). The logon target is the name of this machine.
- "シャットダウン" (Shut Down) offers shutdown and restart (and sleep if possible).
- The layout matches the positions measured on ReactOS 0.4.16 at 1024×768 (`tests/reactos_greeter.py`).
- Long user names and passwords scroll left inside the input field. On the lock screen ("コンピュータはロック中です" (Computer is locked) and "コンピュータをアンロックする" (Unlock computer), drawn by the same `greeter/rosdialog.c`), the computer name and user name wrap inside the dialog, and text that does not fit the field is cut with "...".
- After logon and at exit, the "お待ちください..." (Please wait...) dialog, with a moving band, shows "個人の設定を適用しています..." (Applying your personal settings...), "Logging off...", "設定を保存しています..." (Saving your settings...) and "シャットダウン中..." (Shutting down...) (`greeter/ros-splash.c`). The text comes from winlogon.exe, and the band moves the same way as in msgina. These screens appear even without `--greeter` (`welcome_screen` in session.json turns them off).

## Differences from the XP shell and limitations

- The look is close to ReactOS but is not matched pixel by pixel, as the XP shell is. Text differs in particular: ReactOS synthesizes bold from regular Tahoma, while Wine uses `tahomabd.ttf`, so the widths of bold text differ.
- "ヘルプとサポート" (Help and Support) and printer settings cannot be used, because Wine lacks those components. ReactOS's network connections connect to the Linux interfaces and NetworkManager ([architecture/linux-settings.md](architecture/linux-settings.md)).
- Control Panel's "フォルダ オプション" (Folder Options):
  - The item launches `rundll32.exe shell32.dll,Options_RunDLL 0`. Wine's shell32 has no such entry point.
  - Wine's `rundll32-shell32-entry-points` therefore reruns the command with `C:\ros\ros-rundll32.exe` (a copy of Wine's 32-bit rundll32, placed by `w4w reactos stage`, that uses the ReactOS shell DLLs), and the ReactOS dialog opens.
  - For the "詳細設定" (Advanced settings) list on the "表示" (View) tab, `w4w reactos stage` puts into the prefix the entries that ReactOS Setup writes (the ISO's `registry.inf`).
- Among the XP and Windows 7 components, those taken from Microsoft media (Jet 4.0 and DAO, the MIDI sound set `gm.dls`, the Internet Explorer 6 wizards, Windows Media Player) are not included, because ReactOS has no equivalent. Fixes on the Wine side (wizard titles, RichEdit, MSXML, UNC (Universal Naming Convention) zones and others) also apply to the ReactOS shell.
- There is no AutoPlay and no CD AutoRun (the XP and Windows 2000 shells have them). Adding them after checking ReactOS's own behavior is a future candidate.
- The "フォルダ" (Folders) list in folder windows also shows Wine's Unix root (`/`) (the desktop does not show it).
- A Linux application whose `.desktop` file has no working directory (`Path`) starts in the prefix's `C:\windows` (the same as the XP shell).
- With 2 or more monitors, the desktop covers only the primary monitor, and the other monitors stay black. The reason is that ReactOS's explorer does not support multiple monitors (`MULTIMONITOR_SUPPORT` in `CDesktopBrowser.cpp` is disabled).

The test is `tests/reactos_session.py` ([testing.md](testing.md)).
