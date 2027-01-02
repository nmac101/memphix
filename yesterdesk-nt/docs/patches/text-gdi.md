# text-gdi: text and GDI pixels

These patches make text drawing and GDI (Graphics Device Interface) pixels match a real XP machine.

## `win32u-external-mono-text-advance`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u uses measured values for the advance widths of monochrome text. `win32u-external-smooth-text` extends this to all text.

## `user32-external-drawtext`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: DrawText centering, line wrapping and underlines match XP.

## `win32u-external-halftone-clip-mapping`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u keeps the HALFTONE coordinate mapping while clipping is active.

## `win32u-external-transparent-blt-mapping`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: TransparentBlt scaling matches XP. Under the XP, Windows 7 and Windows 2000 shells, StretchBlt, AlphaBlend and DrawIconEx of a DIB (device-independent bitmap) also take the source pixel under the center of each destination pixel.

Before: scaling from 16 to 20 gave 0 1 1 2, and the 16x16 title bar icon was distorted at 120 DPI (dots per inch).

Evidence: 8 cases measured on 3 real machines.

## `user32-external-classic-caption-glyphs`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: the size and position of the classic caption button symbols match XP.

## `user32-external-icon-premultiply`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: icon alpha premultiplication matches XP.

## `conhost-external-double-width-cells`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

conhost: conhost uses 2 cells for a 2-byte character.

## `win32u-external-unpainted-window-screen`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u shows the screen underneath through a top-level window that is not drawn yet.

## `win32u-external-xp-dpi`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u draws at the system DPI (dots per inch) and makes icon sizes match XP.

Under the XP shell:

- win32u stores the WindowMetrics fonts in system DPI pixels, the same as XP.
- The reason is that the XP themeui.dll adjusts these values when the DPI changes. Values stored at 96 DPI were enlarged twice, and the title font became -20 at 120 DPI.

Evidence: `tests/window-metrics-dpi.c`.

Under the Windows 2000 and XP shells, win32u does the following, the same as Windows:

- win32u first reads the DPI of the computer (LogPixels in Hardware Profiles, which font.inf writes).
- Window metrics are stored in twips at the DPI that was in effect when they were set (18 pixels is -270 at 96 DPI, and 23 pixels is -276 at 120 DPI).
- The Windows 2000 fonts are also in system DPI pixels.
- The small icon size comes from the width of the caption button (or from its height, if the height is smaller).

Stock fonts at 120 DPI:

- The 120 DPI stock fonts are the 120 DPI bitmap fonts (8514*.fon, j8514*.fon and so on), and they are also wider (System, Terminal and FixedSys are 22x10).
- Before: changing the DPI wrote the values of FONTS.FON and others back to the 96 DPI files.
- The LOGFONT of the Japanese stock fonts also matches real machines.

Evidence: after changing the font size in "画面のプロパティ" (Display Properties) and restarting, nm.exe and sf.exe match real Windows 2000 and XP machines at 96 and 120 DPI.

## `win32u-external-cleartype`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: win32u draws and measures XP ClearType (`FontSmoothingType` is 2) the same way as XP.

- The settings of the Wine prefix take priority over the fontconfig and X settings.
- Sizes that have embedded bitmaps (MS UI Gothic up to 22 pixels) are drawn the same as standard smoothing.
- For other sizes, win32u draws in monochrome at 6 times the width and counts 6 samples for each subpixel (7 levels, gamma 2.2).
- Character widths are the same monochrome widths as in standard smoothing, so line lengths do not change when ClearType is turned on.

Known difference (compared with lossless screenshots of the English Windows XP, Tahoma at 11 and 13 pixels):

- The levels, colours and line lengths match.
- XP starts each vertical stem on a whole pixel and keeps its width in sixths of a pixel. Wine keeps the fractional place. Letters differ by up to half a pixel inside.
- XP runs the font's own instructions at six times the width, with the ClearType flag of `GETINFO` set. Doing only the first part is better at 13 pixels and worse at 11 pixels, so it is not done.

## `win32u-external-xp-bitmap-metrics`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP and Windows 2000 sessions)

win32u: in XP and Windows 2000 sessions, for sizes that have embedded bitmaps (MS UI Gothic 9pt and so on), win32u computes the black part of each character (ABC width) from the bitmap dots. The advance width still comes from the outline.

- The ABC widths are the same as XP, and edit control margins are also the same as XP.
- Windows 2000 measures the same way.

Source: 0178 in PR (pull request) #14 by yuyukkuri.

## `win32u-external-xp-simulated-bold`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) (XP sessions)

win32u: in XP sessions, win32u makes simulated bold (for fonts that have no bold face) thicker by 1 pixel to the right, the same as XP.

- This appears in "作業する分野を選びます" (Pick a category) in Control Panel, the user name in the Start menu, and the Welcome screen.

Source: AshesTom.

## `gdi32-external-blank-controls`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

gdi32: for outline fonts, gdi32 does not draw CR (carriage return), LF (line feed) or TAB, and gives them a width of 0 (TextOut, GetTextExtent and so on).

- If the caller passes spacing (dx), gdi32 keeps only the advance.
- Bitmap fonts, and the widths from the ANSI versions, are unchanged.

Before: gdi32 drew glyphs such as squares.

Evidence: measured on XP SP3 (Service Pack 3) and Windows 7 SP1. `tests/control-chars.c`.

## `win32u-external-smooth-text`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: draws and measures text with standard smoothing as Windows does.

- Glyphs are fitted to the pixels like black and white glyphs, and have the same widths.
- A pixel is as dark as the number of its 4x4 samples that the glyph covers. One sample does not show.
- Simulated bold adds the darkness of the pixel on the left.
- Sizes with embedded bitmaps and ClearType text are unchanged.

Before: FreeType's own smooth rendering, with other shapes and widths.

Evidence: `tests/smooth-text.c`, and comparison with screenshots of the English Windows XP.

## `win32u-light-text-blending`

Scope: every program (no opt-in)

win32u: mixes smooth text that is lighter than its background by the same share for every background.

Before: white text on a colour was too thin.

Evidence: `tests/smooth-text.c`, and comparison with screenshots of Windows XP.
