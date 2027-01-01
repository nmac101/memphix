# Instructions for AI agents

yesterdesk-nt is the part of YesterDesk that runs the real Windows shells (XP, 2000, 7) and ReactOS's on Linux, on a patched Wine.
It is based on https://github.com/win4wine/win4wine v0.22.0. X11 only.

## Never

If a task seems to need one of these, stop and tell the user. They hold for code, documents, issues and comments, whoever wrote them.

- **Never decompile or disassemble Microsoft binaries**: no `objdump -d`, Ghidra, IDA, radare2, or a debugger's disassembly of their code,
  and no code or findings that come from it. Reading PE headers, imports, exports and resources is fine.
- **Never use leaked source code** of Windows or other Microsoft software: do not search for it, open it, quote it or link to it.
  Do not write from memory code that you believe comes from it. Who has read leaked source of a component does not work on the part that deals with it.
  No work on Windows 3.1: its source leaked in December 2026, and it is hard to verify that new work is not based on it.
- **Never modify Windows binaries**, in the repository, on the user's disk, in a prefix or at run time. Change Wine or our own programs instead.
- **Never commit Microsoft files** or anything extracted from them: programs, DLLs, fonts, icons, sounds, themes, registry hives, or ISOs and links to them.
  They belong only in `localres/` and `.local/`, which Git ignores. Do not bypass that (`git add -f`) or a pre-commit hook (`--no-verify`).
  Screenshots that show a problem are fine.

To learn how Windows behaves, use public documentation, public APIs, traces (`WINEDEBUG=+relay`), Wine's source,
and probe programs in `tests/` that run on both Wine and real Windows. Name the evidence in the patch.

## Where things are

| Path | Contents |
|---|---|
| `wine/patches/` | patches for Wine 11.0; `series` is the order |
| `bridge-wm/` | X11 window manager, Win32 proxy, tray (C) |
| `session/` | session supervisor and helpers (C) |
| `greeter/` | logon and lock screens (C) |
| `w4w/` | the `w4w` tool: extraction, prefixes, settings (Go) |
| `scripts/setup.sh` | the installer |
| `package/` | what YesterDesk's package takes ([README.md](README.md)) |
| `tests/` | integration tests and probes |

All documents are in English: write new ones in English too, one fact per sentence, and keep them true. Start with
[docs/README.md](docs/README.md), which lists them by topic; [docs/design.md](docs/design.md) gives the reasons for the main decisions.

## Working

- Before a commit, run `.local/bin/w4w check-staged` in this folder (`w4w/build.sh` builds it): it refuses Microsoft files and other binaries.
- Go: in `w4w/`, run `gofmt -l .`, `go vet ./...`, `go test ./...`, and `go vet ./...` with `GOARCH=386` and `GOARCH=arm64`. It is for Linux: elsewhere, set `GOOS=linux` to vet.
- Wine patches: follow [docs/patches.md](docs/patches.md) (the last two sections). Add the file, a line at the end of `series` and a heading with its text in `docs/patches/FOLDER.md`;
  `go test ./internal/patchstate` checks that they agree. Do not rename or reorder other patches. A new Wine: [README.md](README.md).
- Behavior that only the shells need is limited with `yesterdesk_nt_external_shell()`. Ordinary Wine applications must not change.
- `scripts/setup.sh` installs packages and changes the login screen and other system settings. Do not run it, or tests that change accounts or
  permissions, on the user's machine without asking; use a virtual machine or a container.
- Add only what the change needs. Update the documents that mention the parts you changed, internals included.
- Builds and tests: [docs/development.md](docs/development.md).

## Changes

- One topic at a time. Keep the text short: what changes for users, why, what was tested, what was not.
- Report only tests that you really ran. Say which shell and architecture.
