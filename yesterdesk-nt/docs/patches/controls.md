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
