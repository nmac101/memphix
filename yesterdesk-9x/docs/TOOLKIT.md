# Windows for your own programs

A Linux program in a Yesterdesk session can show windows made of the controls of
Windows 98 itself: no look-alike, but `BUTTON`, `EDIT`, `LISTBOX` and the rest,
created by `LINUX.EXE` inside Windows. They follow the colours and fonts of Display
Properties, have the keyboard of Windows (Tab, Alt and a letter, Enter, Escape) and
can be read by `yesterdesk-mcp` like any other window. The windows of Yesterdesk itself
are made this way: the frame rate limit, the settings, a COM port, the choice of
what to share and the question of a language model.

A window is a few lines of text. No library is needed, only the command
`yesterdesk-window` or a call over D-Bus.

```sh
cat > hello <<'END'
window "Greeting"
text "&Your name:"
edit name=who width=200
check "&Loudly" name=loud
row
button OK name=ok default
button Cancel name=cancel cancel
end
END
yesterdesk-window hello
```

It prints what the user does, one `NAME=VALUE` a line, and last the button:

```
who=A
who=An
loud=1
closed=ok
```

The exit status is 0 when a button closed it, 1 when it was closed without one, and
2 for an error.

## The description

One control a line, with the words and quotes of a shell; `#` starts a comment. The
first line is the window. Windows' own sizes and distances are used, so there are no
coordinates: controls go below each other, and beside each other in a `row`.

| Line | Control |
|---|---|
| `window "Title"` | the window; `quiet`: in front without taking the keyboard; `owner=ID`: belongs to the X11 window ID |
| `text "..."` | a text; it breaks at `width`, or at about 400 |
| `icon error` | `error`, `question`, `warning`, `information` or `windows` |
| `line` | a line across |
| `button "&Text"` | closes the window, or with `stays` only reports; `default`: Enter; `cancel`: Escape and the close button |
| `check "&Text"`, `radio "&Text"` | value `0` or `1`; the `radio`s of one `group`, `column` or `row` belong together |
| `edit` | `lines=N`, `password`, `readonly` |
| `list`, `combo` | with an `item "..."` line for each row after it; the value is the number of the row, from 0, or -1 |
| `slider`, `progress` | `min=` and `max=`, otherwise 0 to 100 |
| `row`, `column`, `group "Text"` ... `end` | put others beside or below each other, or in a frame |

All take `name=`, `value=`, `width=` and `disabled`; in a row also `wide` (takes the
room that is left), and a row takes `center`. `&` underlines the next letter, `&&` is
an `&`. The letter of a `text` goes to the control after it.

Only controls with a `name` report. Up to 200 controls, 4000 rows in a list and 1000
bytes in a text; characters that the ANSI letters of Windows lack become `?`.

## Changes while it is open

Lines on the standard input of `yesterdesk-window FILE`:

```
set bar value=40 text="Copying..." enabled=1
items files "one.txt" "two.txt"
close
```

`text` is the caption of a text, button or box, `value` what is in a field.

## D-Bus

On the session bus, name and interface `io.github.nmac101.Yesterdesk.Toolkit`, object
`/io/github/nmac101/Yesterdesk/Toolkit`:

- `Open(s description) -> (u window)`
- `Change(u window, s line)`, a `set` or `items` line
- `Close(u window)`
- signal `Event(u window, s name, s value, b closed)`, sent to the caller alone;
  with `closed` the name is the button or empty

The windows of a caller close when it leaves the bus. An error
(`io.github.nmac101.Yesterdesk.Toolkit.Error`) says which line is wrong.

## What cannot use it

Setup, which runs before there is any Windows, and the menu bar and file dialogs of
the plain window without the desktop session, where Windows does not see the files
of Linux. Those are GTK.
