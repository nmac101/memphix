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

Black text on white has the values 0, 114, 155, 186, 212, 234 and 255 in Windows XP and in Windows 7.
Where the strokes stand is the work of `win32u-cleartype-hinting`.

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

## `win32u-cleartype-hinting`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`) with ClearType

Before: FreeType fitted letters to the pixels only from top to bottom. Strokes stood at the fractional place of the outline.

Windows: the font's own instructions also place the strokes from left to right. These rules were found by comparing letters with a real Windows 7 SP1:

- Across, rounding is to 1/16 of a pixel. The minimum distance is half of what the instructions say. The cut-in is a sixteenth of what they say. The setup program of the font still rounds to whole pixels.
- Across, `DELTAP` and `SHPIX` do nothing, except in functions that first ask whether ClearType is on (their code starts with `PUSHB[0] 2`, `RS`, `EQ`, `IF`). They do move the left and right end of a letter.
- A letter is laid out twice: first at its natural width, then at its black and white width. The second time, each black stroke of a `MIRP` stands at its first place, stretched in proportion. A serif gives way to a main stroke that shares a point with it.
- A distance measured from a point that no instruction has placed yet counts from that point's stretched place (Tahoma's "H").
- `GETINFO` says rasterizer version 38 with ClearType and compatible widths.
- Simulated bold is laid out a pixel wider and gets a pixel more ink.
- The thin Courier New gets 1/6 of a pixel more ink on either side.
- Embedded bitmaps are used for East Asian fonts only.

How: `wine/build.sh` builds FreeType with `wine/freetype.patch` as `libfreetype-yesterdesk.so` beside `win32u.so`. It has one more function, `FT_Load_Glyph_ClearType`. The rules are in its `src/truetype/ttcleartype.h` and `ttinterp.c`. Linux programs keep the system's FreeType.

Test: `tests/cleartype-hinting.c`.

Evidence: 62 letters in 16 sizes (9 to 32 pixels), the share of ink that differs from Windows 7 SP1, in the Windows 7 session:

| Font | Difference |
|---|---|
| Tahoma, Segoe UI, Calibri, Trebuchet MS, Verdana, Georgia, Microsoft Sans Serif | 1 to 3 % |
| Consolas, Arial | 5 % |
| Courier New, Times New Roman | 5 to 9 % |
| Simulated bold of Microsoft Sans Serif | 8 % |
| Lucida Console | 22 % (strokes stand slightly to one side; cause unknown) |

Not compared with Windows: letters with accents.
Some letters still have another width than in Windows, most of them in Arial at 9 and 27 pixels in bold and Consolas at 10 pixels.

## `win32u-simulated-styles`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`); the bold, `YESTERDESK_NT_SHELL=win7`

Before: simulated italic leaned by 0.25 of the height. In the Windows 7 session, simulated bold grew with the size.

Windows: simulated italic leans by 20 degrees: each row moves by 0.342 of its height. Simulated bold is one pixel wider at every size.

Evidence: Tahoma in italic differs from Windows 7 SP1 by 3 % of its ink (53 % before). The lean was measured with ClearType; standard text uses the same one.

## `win32u-win7-text-advance`

Scope: `YESTERDESK_NT_SHELL=win7`

win32u: the width of a letter is rounded as on Windows 7: to 1/64 pixel, and then to pixels. Fonts whose header says that instructions never alter a width (Consolas) are rounded once.

Before: every font was rounded once, as on XP (`win32u-external-mono-text-advance`).

Evidence: 62 letters of 12 fonts in 16 sizes. With ClearType, 32 widths differ from Windows 7 SP1, 523 before.
