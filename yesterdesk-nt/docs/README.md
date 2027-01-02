# Documents of yesterdesk-nt

yesterdesk-nt runs the real shells of Windows XP, 2000 and 7, and ReactOS's, on Linux and X11. It is a part of Yesterdesk: [README](../README.md) describes the package, [WINDOWS-VERSIONS.md](WINDOWS-VERSIONS.md) says how to use it, and [AGENTS.md](../AGENTS.md) has the rules for changing it.

## Where to start

1. [architecture.md](architecture.md): the parts, and how a session comes up from an installation disc
2. [design.md](design.md): which parts are Windows' own, and the decisions with their reasons
3. [development.md](development.md): building, and updating an environment that exists

## All documents

| Document | Read it for |
|---|---|
| [setup.md](setup.md) | what setup changes on the computer, settings files, Japanese and English XP, ARM64 |
| [architecture.md](architecture.md) | how it works; its parts are in `architecture/`: windows, tray and notifications, session, Linux programs, Windows' settings for Linux |
| [design.md](design.md) | what must stay as it is, and why |
| [patches.md](patches.md) | the patches for Wine: when they take effect, their format, how to add one; one heading for each patch in `patches/` |
| [development.md](development.md) | building in a chroot, installing by hand, updating |
| [testing.md](testing.md) | every test and how to run it |
| [windows7.md](windows7.md) | the Windows 7 session; its files, its prefix and its session in `windows7/` |
| [win2k.md](win2k.md) | the Windows 2000 session: what works and what is missing |
| [reactos.md](reactos.md) | the ReactOS session, which needs no Windows disc |
| [original-features.md](original-features.md) | what XP does not have |

## Words used in these documents

- **Shell**: the desktop program of a Windows version (`explorer.exe`) with its DLLs. An **external shell** is one that is not Wine's own.
- **Prefix**: the folder that is drive C: and the registry of a Wine installation. All versions share one; the shell's part of it is exchanged.
- **WM**: the X11 window manager, `bridge-wm/wm.c`. **Proxy**: `proxy.exe`, the Win32 program that gives Linux windows a Windows frame and taskbar button.
- **Supervisor**: `session/supervisor.c`, which starts the parts of a session and restarts those that end.
- **Opt-in**: a change in Wine that takes effect only where `YESTERDESK_NT_EXTERNAL_SHELL` is set, so that ordinary Wine programs stay as they are.
- **Reference machine**, **real machine**: a real Windows on which a behavior was measured.
- **LunaticOS**: an earlier project whose parts were taken over. A number beside it is the number a patch had there.
