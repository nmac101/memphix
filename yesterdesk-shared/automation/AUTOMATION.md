# Driving a session

`yesterdesk-mcp` is an [MCP](https://modelcontextprotocol.io) server: with it an AI
model, or any MCP client, reads and uses the programs of a running Yesterdesk
session, of Windows 98 (yesterdesk-9x) or of Windows 2000, XP, 7 and ReactOS
(yesterdesk-nt). Programs of Windows and Linux work alike. It posts messages to the
controls instead of moving the mouse.

```sh
sudo apt install python3-gi gir1.2-atspi-2.0 at-spi2-core
claude mcp add yesterdesk -- /opt/yesterdesk/usr/share/yesterdesk/yesterdesk-mcp
# a session on another computer
claude mcp add yesterdesk -- ssh COMPUTER /opt/yesterdesk/usr/share/yesterdesk/yesterdesk-mcp
# the package yesterdesk-nt alone has the same file
claude mcp add yesterdesk -- /opt/yesterdesk-nt/bridge/yesterdesk-mcp
```

It finds the session by itself; with several, `DISPLAY` says which. Without the
last two packages it still drives the programs of Windows.

An element is given by its name or by its id. `OK` is looked for in the window in
use, `Save Scheme > OK` in that window, and `OK #2` is the second of that name. A
field also has the name of the label in front of it, as in `Save Scheme > Name`.

An action answers with what it changed on the screen. With `return`, it can answer
`none` (only `ok`) or `full` (the whole screen). A closed drop-down list is told in
one line, and of another list 40 rows; `inspect` of the list itself gives all.

| Tool | Does |
|---|---|
| `open_session`, `close_session` | the first and the last call; see below |
| `snapshot` | everything on the screen as text: the windows, and all that is in the one in use; `all`: in every window; `window`: in that one alone |
| `windows` | lists the windows, with their ids |
| `programs` | lists the running programs of Windows, also those without a window |
| `inspect` | the menu, controls, texts and list rows inside one |
| `read_text`, `type_text` | the text of a control; `type_text` clicks into it first, and with `enter` presses Enter, as for an address bar |
| `icon` | an icon of the desktop or of a folder's window by its name: `select`, `open`, `menu` (right click), `rename`, `delete` |
| `click` | a button, a row, or a place inside a control |
| `menu` | an item by its path, `File\|Save As`; also of an open menu. It opens, and the item is marked before it is clicked |
| `select` | a row of a list, tree, drop-down list or tab control, by its text or number; a drop-down list opens, and the row is marked before it is clicked |
| `batch` | several of these in order, with one answer; the first error stops it |
| `get_colors`, `set_colors` | the colours of Windows, such as `ActiveTitle` |
| `key` | a key to a control, or a chord on the real keyboard |
| `focus`, `close`, `run` | windows and programs; `run` with `command` takes a whole command line as it is |
| `screenshot` | the screen, or a part of it |

A picture is only needed for pictures.

## Sessions

The model opens a session with `open_session`, works, and closes it with
`close_session` when the whole task is done. Without an open session no other tool
works, not even a screenshot. Only one is open at a time: another model gets an
error until then. A session also ends when its client leaves, or makes no call for
ten minutes.

- At the start a balloon at the icon of Yesterdesk says for fifteen seconds that a
  language model uses the computer.
- At the end, whichever it is, another says that the computer is free, with
  the Notify sound of Windows.

When somebody is using the computer, `open_session` asks first, in a window: *A
large language model is requesting permission to use this computer*, with **Allow**
and **Disallow**. (The balloons of Windows have no buttons.) It opens without the
focus, so typing does not answer it.

- A server that runs on the computer itself is never asked about, even after a
  Disallow. One started over SSH from another computer is (`SSH_CONNECTION`).
- Somebody is using it if there was a key or a mouse movement in the last two
  minutes, other than the server's own. Otherwise nothing is asked.
- Allow holds for every later session from the same address, until the user logs
  off or presses Esc in one.
- Disallow, Escape and the close button hold for ten minutes, whoever is there.
- The window counts down from 60 seconds. At zero it goes, and the call fails.

While the robot is at the pointer, the mouse and the keyboard are locked: only the
model moves the pointer, and a key or a click of the user does nothing but ding. (A
menu of a Linux program that is open still hears them.) The **Esc** key takes the
computer back: the session ends at once, a click on its way is not made, and the
model's next call tells it to stop and to tell whoever gave it the task. For ten
minutes after that every new session is asked about, also from this computer, until one is allowed.

While it is used, the icon of Yesterdesk in the tray is a robot with a red dot that
flashes, and the mouse pointer has that robot at its corner. They rest when there
was no call for half a minute. When they rest, the pointer is the user's. It slides to each control that the server
clicks or types into, those of Linux programs too, and to the very row or icon; a
click there has three short lines and the click sound of Explorer. The
click itself goes to the control, not through the mouse, so it also works when
another window is in the way. The robot can be in a screenshot. None of these is in
the lists of windows, and no click hits the balloon.

## Limits

- Texts a program draws itself have no control: `snapshot` and `read_text` have the
  window painted once more and list what it writes, with the place for `click`
  (`[478] Button "" ... draws "MC"`).
  Games, and what a program copies from a picture it keeps, still need `screenshot`.
- The menus of Explorer are a toolbar: `click` its row, then use `key`.
- A Linux program needs AT-SPI. GTK and Qt programs have it; one that was started
  before the server, such as Firefox, may have to be started again.
- In yesterdesk-nt the folders of Windows 7 draw their files themselves: what they
  tell a screen reader is listed as texts, and there are no rows for `icon`.
- `key` without a control goes where the focus is, like any typing.

## Inside

`session.h` has the rules above for both desktops and answers on the session bus, as
`io.github.nmac101.Yesterdesk`. Its method `Open` asks the user, and `Do` refuses
until that said yes. `hold.h` locks the mouse and the keyboard, and `robot.h` moves
the robot. The bus belongs to the user: whoever can use it can already type into the
session through X11. Nothing listens on a network.

- yesterdesk-9x: `tools/host_automation_linux.h` asks USER in the emulator. Rows of
  lists are asked for by `LINUX.EXE`, as only the program that has the control knows
  them. `python3 tools/test_automation_host.py FOLDER_WITH_WINDOWS98` tests it.
- yesterdesk-nt: `session/automation.cpp` is the Linux side (`yd-automation`), and
  `session/automation.c` the one under Wine (`automation.exe`), which runs only while
  somebody has a session. `session/automation-hook.c` reads rows and menus inside the
  program that has them. `python3 tests/automation.py` in a session tests it.
