# theme: themes (uxtheme)

This file lists the patches for drawing frames and title bars with XP themes (uxtheme), and for the Windows Vista and 7 themes. The Vista and 7 theme patches read msstyles format 4 and draw the parts of version 4 styles. Behavior with XP and ReactOS themes (format 3) does not change.

## `uxtheme-external-window-frames`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme, user32: draw themed window frames.

## `uxtheme-external-region-returns`

Scope: every program (no opt-in)

uxtheme: re-applies the rounded corners of the themed title bar after a program removes a window region that the program set itself.

Before: Windows Media Player 9 hides the title bar; when it showed the title bar temporarily, the corners stayed square.

## `uxtheme-external-caption-region`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: sets the window shape from the shape of the caption.

## `uxtheme-external-partial-frame-repaint`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme, user32: repaint only the necessary parts of the Luna frame.

## `uxtheme-external-caption-help-button`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32, uxtheme: show and track the help button in the caption.

## `win32u-user32-external-classic-caption-help-button`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, user32: also draw the "?" button on dialogs with the Classic look and make the button pressable.

## `uxtheme-external-image-resize`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: matches XP in the scaling, placement and selection of theme images.

- For scaling, uxtheme copies the part to 32 bpp (bits per pixel) once and picks pixels.
- In XP sessions, when a part whose source image has no rows between the margins is drawn larger than the margins, uxtheme widens the margins proportionally, as XP does.
- When shrinking, a pixel that falls on a boundary takes the right column (for rows, the upper row), as in XP.

Before: at 120 DPI or with large fonts, the maximized title bar of Silver was see-through in a band (tslmy's PR (pull request) #46, #43). The 3 px frame of dialogs differed by 1 column.

## `uxtheme-external-premultiply`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: matches XP in the alpha multiplication of theme images.

## `uxtheme-external-set-window-theme-change`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: sends a per-window theme change number on SetWindowTheme.

## `uxtheme-external-font-profile`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: uses the font settings of Japanese XP's Luna (those in the Wine prefix).

## `uxtheme-external-localized-theme-values`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: uses the values in the string table of localized msstyles.

## `uxtheme-external-start-user-name-shadow`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: draws the continuous shadow of the user name in the Start menu. `uxtheme-external-soft-shadow-glyph-place` replaces its method.

## `uxtheme-external-taskbar-background`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: draws the themed background of the taskbar's child windows.

For descendants of the notification area, uxtheme also draws the taskbar background under the notification area background.

Before: the left 9 pixels of the notification area are transparent, and old pixels stayed there after the chevron was pressed.

Source: LunaticOS

## `uxtheme-external-clock`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: draws the notification area clock with the theme.

## `uxtheme-external-rebar-grippers`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: draws the grippers and the trailing margin of the taskbar's ReBar.

## `uxtheme-external-menu-bar-height`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme: starts the menu bar height, when a theme is applied, from 19 (at 96 DPI (dots per inch)), the same as XP.

Luna is 1 taller than Classic.

Before: with the Tahoma of the English version, the height stayed 18.

## `uxtheme-external-paint-speed`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme, user32: draw the Luna frame and theme parts with fewer transfers. The pixels do not change.

- uxtheme holds 8 bpp and 24 bpp theme images as 32 bpp.
- uxtheme draws a color-keyed part scaled by `uxtheme-external-image-resize` to a window DC (device context) with 1 AlphaBlend.
- The patch does not draw the frame twice when only the size changed.
- The patch does not draw the Classic caption under the Luna caption.

Before: resizing a window drew the frame about 2 times as often.

## `uxtheme-parent-background-origin`

Scope: every program (no opt-in)

uxtheme: DrawThemeParentBackground draws the parent's background at the position of the child window.

uxtheme uses the rectangle only for clipping, as XP does.

Before: when only the buttons whose state had changed were redrawn on the folder window toolbar, the background of the disabled "移動" (Move To) and "コピー" (Copy To) buttons became black.

## `uxtheme-classic-metrics-exports`

Scope: every program (no opt-in)

uxtheme: adds ClassicGetSystemMetrics, ClassicSystemParametersInfoA/W, ClassicAdjustWindowRectEx, GetThemeSysSize96 and GetThemeSysFont96.

The themeui.dll of XP's Display Properties uses these functions by ordinal.

Source: AshesTom

## `uxtheme-display-properties-styles`

Scope: every program (no opt-in)

uxtheme: adds OpenThemeDataFromFile (classes of a theme file that is not active), SetSystemVisualStyle, DrawNCPreview and GetThemeParseErrorInfo.

- DrawNCPreview draws the preview of Display Properties:
  - The positions and sizes are the same as in XP.
  - DrawNCPreview draws only the windows selected by the arguments (the "テーマ" (Themes) tab draws only the active window).
  - The frame and title use the metrics and fonts passed in.
  - The window has a scroll bar, and the body text and OK are 8 pt.
  - The text is in the language of the calling themeui.dll.
  - The title uses the style's title text color.
- The user can select, view and apply a style in XP's Display Properties.
- In XP sessions, the list does not show Wine's own Light style.

Source: AshesTom

## `uxtheme-external-theme-refresh`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

uxtheme, user32: in external shells, other processes also reload the theme when the theme changes.

- uxtheme watches the ThemeManager registry changes and redraws frames with WM_THEMECHANGED.
- A style applied in XP's Display Properties takes effect immediately on the taskbar and folder windows too.
- If a process read the new style after WM_THEMECHANGED, uxtheme sends the message to that process's windows once more (this concerns the width of the Start button after switching back from Classic).

Source: AshesTom

## `uxtheme-msstyles-format-4`

Scope: every program (no opt-in)

uxtheme: reads the Windows Vista and 7 themes (msstyles format 4: binary properties of VMAP, CMAP and VARIANT, MUI string tables, PNG images).

- uxtheme converts the values to the same text as the format 3 ini and puts them into the existing classes, parts and states (Windows 7 Basic's aero.msstyles).
- A class takes missing values from its base class in BCMAP (Tooltip takes them from TooltipStyle). Without this, DirectUI stopped creating folder windows.
- The colors of the (PNG) images are already multiplied by alpha, so uxtheme does not multiply them again.
- The way format 3 (XP, ReactOS) is read does not change.
- The patch creates the PNG decoder directly and does not read the registry list of image formats for each image. The time to draw all the main parts went from 120 to 55 ms (`tests/theme-parts.c`).

- The text of a property has room for the longest list of numbers. Before, the transition durations of check boxes were cut off, and GetThemeTransitionDuration failed for them (`tests/transition-durations.c`).

## `uxtheme-window-theme-attribute`

Scope: every program (no opt-in)

uxtheme: remembers WTNCA_NODRAWCAPTION and WTNCA_NODRAWICON of SetWindowThemeAttribute (WTA_NONCLIENT), and the themed frame of external shells (`uxtheme-external-window-frames`) omits the title text and icon.

Windows 7 folder windows show nothing in the title bar.

Before: SetWindowThemeAttribute was a stub.

## `uxtheme-drawthemeparentbackgroundex`

Scope: every program (no opt-in)

uxtheme: adds DrawThemeParentBackgroundEx.

Windows 7's comctl32 calls this function.

The flags follow the documentation since `dtpb-unhandled-parent`.

## `uxtheme-padded-border-caption-buttons`

Scope: Windows 7 style (when PaddedBorderWidth exists)

win32u, uxtheme: add the padded border (PaddedBorderWidth) to SM_CXFRAME, and give the caption width and buttons of version 4 styles the aspect ratio of the close button.

Windows: the Windows 7 frame is 8 px and the buttons are 31x17.

## `win32u-themed-menus`

Scope: Windows 7 style (when popup menu parts exist)

win32u, user32, uxtheme: add Windows 7 themed menus.

- With the Menu class of version 4 styles, the patch draws the menu bar background, the pressed item and the item under the mouse (only in enabled windows; the text of disabled windows is gray), and the popup frame, background, gutter, selected item, check marks, submenu arrows and separators.
- The user32 callback calls uxtheme's YesterdeskNtMenuTheme.
- The item height and the positions of text and shortcuts follow rules measured on a real Windows 7 SP1 machine.
- When keyboard cues are off, access key underlines appear only while the menu is used with the keyboard. The patch also implements DT_HIDEPREFIX of DrawText.

## `uxtheme-drawthemetextex-callback`

Scope: every program (no opt-in)

uxtheme: implements DTT_CALLBACK (draw with the caller's function), DTT_COMPOSITED (draw with antialiased alpha onto a surface with alpha) and DTT_COLORPROP (another color of the style) of DrawThemeTextEx.

- Black text on a cleared buffer is visible, and the edges of letters have alpha (`tests/composited-text.c`).
- What a callback draws has no known coverage. The pixels that it changed become opaque.

Before: "プログラムとファイルの検索" (Search programs and files) in the search box of the Windows 7 Start menu did not appear.

## `uxtheme-min-part-size`

Scope: only with v4 styles (Windows 7)

uxtheme: implements the Windows 7 minimum part size (TS_MIN = sum of the content margins).

Before: the address bar and search box of folder windows were too tall, at 47 px.

## `uxtheme-v4-class-before-base`

Scope: format 4 themes (Windows Vista and 7)

uxtheme: a theme class's own values, also those for the whole class, are used before the values of its base class.

Before: the Windows 7 Show desktop button (Aero Peek) had the picture of an ordinary push button. `ShowDesktop::Button` has its own picture for the whole class, and `Button` has one for part 1, which Wine found first.

Evidence: the properties in the `VARIANT` resource of `aero.msstyles`.

## `uxtheme-buffered-animations`

Scope: every program (no opt-in)

uxtheme: implements the buffered animations (BeginBufferedAnimation, BufferedPaintRenderAnimation, EndBufferedAnimation, BufferedPaintStopAllAnimations, BufferedPaintInit, BufferedPaintUnInit).

- An animation belongs to its window. A timer of 30 ms in the window makes one WM_PAINT for each frame.
- A WM_PAINT for another reason is left to the program. At the end the program paints the final state itself, and the timer and the buffers are freed.
- When animations are off (SPI_GETCLIENTAREAANIMATION or SPI_GETUIEFFECTS), the program is only asked for the final state.
- The curves of BPAS_CUBIC and BPAS_SINE are not documented. Both start and end slowly here.
- A fade that turns around half way starts from the full state.

Before: the functions were stubs, and nothing faded.

Evidence: `tests/buffered-animation.c`.

## `uxtheme-external-soft-shadow-glyph-place`

Scope: external-shell sessions for glyphs, every theme for continuous shadows

uxtheme: draws the soft text shadow (TST_CONTINUOUS) and places glyphs as XP does.

- The shadow is as strong as the number of inked pixels among 4x5 pixels around the place the offset points to, at most 16.
- The text is mixed linearly over the shadow.
- A glyph is centred in the content rectangle. Without content margins the sizing margins count (the arrow of a toolbar's drop-down button).
- The Start button's label and the user name in the Start menu use this shadow.

Before: a blurred shadow that was only similar, and arrows off centre.

Evidence: solved from screenshots of Windows XP. Of the 3000 pixels of the Start button, 2941 are within 2 levels.

## `comctl32-start-label-place`

Scope: buttons with the theme class of the Start button

comctl32_v6: puts XP's Start label one pixel further left.

Evidence: comparison with a screenshot of Windows XP.

## `win32u-popup-menu-place-and-width`

Scope: every program (no opt-in); the sizes in themed menus and the grayed bitmaps in the Windows 7 session

win32u: popup menus open where Windows opens them, and themed ones have its width.

- A menu that does not fit below its point opens above it, if it fits there.
- A menu that is opened on the taskbar may cover it. `TPM_WORKAREA` keeps it in the work area.
- An item with a bitmap asks for 14 pixels less width than the longest text until then. Its bitmap replaces the size of the check mark.
- The bitmap of a grayed item is gray, at 40 %.

Before: the menu slid up to fit and never covered the taskbar, `TPM_WORKAREA` ended the menu at once, the desktop's menu was 14 pixels too wide, and "Empty Recycle Bin" kept a colored icon when it was grayed.

Evidence: `tests/menu-place.c` (84 places) and `tests/menu-width.c` give the same lines on Windows 7 SP1.
