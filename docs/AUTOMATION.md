# Driving a session

`memphix-mcp` is an [MCP](https://modelcontextprotocol.io) server: with it an AI
model, or any MCP client, reads and uses the programs of a running Memphix
session. Programs of Windows and Linux work alike. It posts messages to the
controls instead of moving the mouse, so it also works while somebody else uses
the computer.

```sh
sudo apt install python3-gi gir1.2-atspi-2.0 at-spi2-core
claude mcp add memphix -- /opt/memphix/usr/share/memphix/memphix-mcp
# a session on another computer
claude mcp add memphix -- ssh COMPUTER /opt/memphix/usr/share/memphix/memphix-mcp
```

It finds the session by itself; with several, `DISPLAY` says which. Without the
last two packages it still drives the programs of Windows.

| Tool | Does |
|---|---|
| `windows` | lists the windows, with their ids |
| `inspect` | the menu, controls, texts and list rows inside one |
| `read_text`, `type_text` | the text of a control |
| `click` | a button, a row, or a place inside a control |
| `menu` | an item by its path, `File\|Save As` |
| `select` | a row of a list, tree, drop-down list or tab control |
| `key` | a key to a control, or a chord on the real keyboard |
| `focus`, `close`, `run` | windows and programs |
| `screenshot` | the screen, or a part of it |

## Limits

- What a program draws itself (games, pages in a browser window of Windows, lists
  it draws) has no texts: use `screenshot`, and `click` with a place.
- The menus of Explorer are a toolbar: `click` its row, then use `key`.
- A Linux program needs AT-SPI. GTK and Qt programs have it; one that was started
  before the server, such as Firefox, may have to be started again.
- `key` without a control goes where the focus is, like any typing.

## Inside

`tools/host_automation_linux.h` answers on the session bus, as
`io.github.nmac101.Memphix`, from what USER knows. Rows of lists are asked for by
`LINUX.EXE`, as only the program that has the control knows them. The bus
belongs to the user: whoever can use it can already type into the session through
X11. Nothing listens on a network.

`python3 tools/test_automation_host.py FOLDER_WITH_WINDOWS98` tests it.
