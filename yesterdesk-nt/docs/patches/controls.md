# controls: controls

These patches cover the Start button and themed controls in external-shell sessions.

## `user32-classic-button-ideal-size`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: measures the ideal size of a classic push button.

## `comctl32-external-start-button`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32, comctl32: draws and sizes the Start button the same way Windows XP does.

The patch also stops the themed button background of the notification area's chevron button (the arrow button) from being filled with the `WM_CTLCOLORBTN` brush.

Before: a gray square appeared around the round Luna image.

Source: LunaticOS (the chevron part).

## `comctl32-external-themed-shell-controls`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32, comctl32: creates the controls of the XP shell with Wine's themed implementation.

## `comctl32-external-label-offsets`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

comctl32: matches the text position of themed check boxes and group boxes to Windows XP.

## `comctl32-property-sheet-gap-and-title`

Scope: every program (no opt-in)

comctl32: the title of a property sheet is "Mouse Properties", and its buttons have Windows' place.

Before: "Properties for Mouse", and the button row was some pixels lower.

Evidence: the same dialog on Windows 7 SP1.

## `comctl32-link-color`

Scope: every program (no opt-in)

comctl32: SysLink draws links in `COLOR_HOTLIGHT`.

Before: in `COLOR_HIGHLIGHT`, the color of a selection.

Evidence: Windows 7's own comctl32.dll with other system colors. XP's could not be tested, but Microsoft documents the color for links.
