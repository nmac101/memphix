# console: the console

These patches make the appearance and properties of the console window (conhost) match the shell.

## `conhost-shortcut-title-and-icon`

Scope: always (searching syswow64 first for system32 icons in a 32bit shell applies to the external shell)

conhost, kernelbase, shell32: for a console opened from a shortcut, the title is the display name of the shortcut, and the icon is the icon that the shortcut specifies or the icon of the started program.

- For "Command Prompt.lnk" of Windows 7, the display name is "コマンド プロンプト" (Command Prompt) from desktop.ini.

Before: the title was the .lnk path, and every console had the same icon.

Evidence: measured on XP and Windows 7. `tests/console-link.c`.

## `conhost-external-classic-frame`

Scope: external shell (the classic frame and icon position are for XP)

conhost, uxtheme, win32u: the console window looks the same as on a real machine of each Windows version.

- Under the XP shell, the frame, buttons and scroll bar are drawn in the classic style, even with the Luna theme. The frame of the Properties window stays Luna.
- The position of the icon and text on a tall title bar also matches XP.
- Windows 7 keeps the themed frame, as before.
- Under every shell, the text area gets a sunken edge, and the text color changes from white to gray.
- A white that Wine saved earlier as the default value is read as gray.

Evidence: `tests/console-frame.c`.

## `conhost-external-menus-and-size`

Scope: external shell (the arrow is for XP)

conhost, user32: the console menus, keys and maximum size match a real Windows machine.

- Alt+Space opens the system menu. Alt+F4 does not close the window.
- The system menu has Edit, Defaults and Properties below "閉じる" (Close).
- Right-click opens the edit menu. Japanese and English use the Windows wording and keys.
- The window does not become larger than the screen buffer.
- A maximized window is placed at the top left, with the buffer width (80 columns) and as many lines as fit in the work area.
- The default buffer is 300 lines.
- The system menus of other windows also no longer have "Wine について" (About Wine).
- The 17-pixel XP up arrow is moved down 1 pixel.

Evidence: `tests/console-frame.c`.

## `conhost-external-paste-scroll-find`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

conhost: the edit menu works as observed on Windows 7.

- A multi-line paste runs one line at a time.
- Copied line breaks are CR+LF (carriage return and line feed).
- "すべて選択" (Select All) selects up to the last line that has text.
- The "スクロール" (Scroll) mode and the "検索" (Find) dialog work. In Scroll mode, the arrows, PageUp/PageDown and Home/End scroll, and Enter or Esc ends the mode.
- The title gets the prefix "範囲指定" (Mark), "選択" (Select) or "スクロール" (Scroll).
- Alt+Enter does nothing. There is no XP full-screen mode.

Before: Alt+Enter typed `^M`.

Evidence: `tests/console-clipboard.c`, `tests/console-find-scroll.c`.

## `conhost-rundll32-windows-property-sheet`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

conhost, rundll32: the console "プロパティ" (Properties) and "既定値" (Defaults) show the console.dll dialog of each Windows version.

How it works:

- conhost starts rundll32 as a helper process (64-bit for Windows 7, 32-bit for the others).
- conhost applies the returned font, colors, size, position, history and so on to the window.
- The console keeps running while the dialog is open.
- The settings are saved in the same registry values as Windows.
- `YesterDeskNtFontPixels` marks that the font size was written in pixels.
- Settings of a window opened from a shortcut are also saved to the registry, not to the .lnk file.
- In a Wine prefix without console.dll, the Wine dialog is used as before.

Before: Wine showed its own, different dialog.

## `gdi32-win32u-console-font-list`

Scope: external shell (`SetFontEnumeration` is always present)

gdi32, win32u: gdi32 and win32u provide what the font list in the dialog of `conhost-rundll32-windows-property-sheet` needs.

- The patch adds `SetFontEnumeration`.
- The patch adds NTM_NONNEGATIVE_AC to raster font enumeration. Without NTM_NONNEGATIVE_AC, the size list is empty.
- The Japanese OEM_FIXED_FONT is Terminal also under the Windows 7 shell.

Before: under the Windows 7 shell, OEM_FIXED_FONT fell back to MS Gothic, and only one size appeared.

## `win32u-external-oem-raster-fonts`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when a program specifies the character set OEM_CHARSET (255), win32u first picks a raster font of that character set, by height and then width. win32u also answers 255 as the character set of the picked font.

- Fonts with the same height and different widths stay separate fonts.

Before:

- Wine used a Japanese font of the same height with only the width changed, and answered 128. So the raster fonts in console Properties had extra 7x8 and 10x18 entries.
- Wine kept only the first of the same-height fonts, so the English list lacked 16x8, 5x12 and 7x12.

Evidence: measured on XP SP3 (Service Pack 3). `tests/raster-charset.c`.

## `kernelbase-windows-codepage-names`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

kernelbase: `GetCPInfoEx` writes code page names the Windows way ("932   (ANSI/OEM - 日本語 Shift-JIS)" (Japanese Shift-JIS)).

- Code pages 437, 932 and 1252 appear in Japanese. The others appear in English.

## `conhost-external-shortcut-settings`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

conhost, rundll32: a console opened from a shortcut uses the console settings in the .lnk file (font, colors, layout and so on).

- Changes made in Properties are also saved to the .lnk file, the same as real Windows (XP and 2000 ask for confirmation; Windows 7 does not).
- The ReactOS settings dialog does not handle shortcuts, so settings saved in the registry take priority there.

## `conhost-external-raster-font-width`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

conhost: conhost uses the width of the raster font that the user selected in console Properties.

- The Japanese version draws with MS Gothic, as before.

Before: conhost looked only at the height. On the English version, selecting 5x12, 7x12 or 16x8 left another font of the same height in use.

## `conhost-scroll-beyond-buffer`

Scope: every program (no opt-in)

conhost: when the range or destination of `ScrollConsoleScreenBuffer` extends past the screen buffer, conhost clips it as the documentation describes.

Before: the call failed, and `cls` in the XP Command Prompt did not clear the text.

Evidence: verified with `tests/console-scroll.c`.

Source: LunaticOS L0055.
