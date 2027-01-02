# Documents of yesterdesk-9x

How the source is laid out is in [../ARCHITECTURE.md](../ARCHITECTURE.md). Words used in all of these documents:

- **Neo98** is the engine: the part that runs Windows 98 programs. **Yesterdesk** is the desktop built on it.
- The **host** is Linux, and `neo98-host` the program that runs there. The **guest** is the Windows side.
- **KERNEL, USER and GDI** are Windows' three core modules. Neo98 implements them itself; almost every other DLL is the original one.
- "Measured" means tried on a real Windows 98 or 95, with the program that is named.
- "Before" tells what an older version did, and why the code is as it is. It is not how things are now.

## Start here

- [DESKTOP-SESSION.md](DESKTOP-SESSION.md): The desktop session (how Windows 98 is the desktop and window manager of X11; what works, how to try it in a window)
- [BUILDING.md](BUILDING.md): Building Yesterdesk (building, packaging and running the tests)
- [KNOWN-GAPS.md](KNOWN-GAPS.md): Known gaps (what Windows 98 does and this does not, one line each)
- [LOGIN-SCREEN.md](../../yesterdesk-shared/login/LOGIN-SCREEN.md): Login screen (Yesterdesk as the computer's display manager)
- [TOOLKIT.md](TOOLKIT.md): Windows for your own programs (Linux programs that show windows made of Windows 98's own controls)
- [PERFORMANCE.md](PERFORMANCE.md): Performance where a user waits (what was slow, why, and how it is measured)

## Setup, starting and stopping Windows

- [FIRST-START.md](FIRST-START.md): The first start after setup
- [LOCALES.md](LOCALES.md): Locales (languages of Windows and how one is chosen)
- [RESTART.md](RESTART.md): Restarting Windows
- [SAFE-MODE.md](SAFE-MODE.md): The safe mode
- [ENVIRONMENT.md](ENVIRONMENT.md): The environment of a program
- [PROGRAM-START-ERRORS.md](PROGRAM-START-ERRORS.md): When a program does not start
- [DR-WATSON.md](DR-WATSON.md): Dr. Watson (the program that records crashes)

## Desktop, settings and files

- [START-MENU.md](START-MENU.md): The Start menu and the taskbar
- [CONTROL-PANEL.md](CONTROL-PANEL.md): The Control Panel of Windows 98
- [ACCESSIBILITY.md](ACCESSIBILITY.md): The accessibility settings and High Contrast
- [REGIONAL-SETTINGS.md](REGIONAL-SETTINGS.md): Regional Settings: what is stored, and typed text
- [FONT-SIZE.md](FONT-SIZE.md): The font size of the display
- [EVENT-SOUNDS.md](EVENT-SOUNDS.md): The sounds of events
- [NETWORK-AND-FILES.md](NETWORK-AND-FILES.md): The network, and getting files into Windows
- [NETWORK-APPLET.md](NETWORK-APPLET.md): OK in the Network applet
- [HOST-DRIVES.md](HOST-DRIVES.md): Drives that are folders of the host
- [FILE-SEARCH.md](FILE-SEARCH.md): Search patterns of FindFirstFile
- [DRAG-AND-DROP.md](DRAG-AND-DROP.md): Drag and drop of files
- [WINDOWS-HELP.md](WINDOWS-HELP.md): Windows Help

## Windows, menus and input (USER)

- [WINDOW-CREATION.md](WINDOW-CREATION.md): What a hook sees when a window is made
- [WINDOW-ORDER.md](WINDOW-ORDER.md): The order of windows
- [ACTIVATION-QUEUES.md](ACTIVATION-QUEUES.md): Activation between queues
- [FRAME-PAINT.md](FRAME-PAINT.md): Who paints a window's frame
- [CONTROLS.md](CONTROLS.md): Controls
- [COMBO-BOX.md](COMBO-BOX.md): The combo box
- [PROPERTY-SHEET-KEYS.md](PROPERTY-SHEET-KEYS.md): The keys of a property sheet
- [POPUP-MENUS.md](POPUP-MENUS.md): Popup menus and the menu bar
- [MENU-LOOP.md](MENU-LOOP.md): The loop of a tracked menu
- [SYSTEM-MENU.md](SYSTEM-MENU.md): The system menu
- [HOOK-TYPES.md](HOOK-TYPES.md): Hook types
- [MOUSE-MESSAGES.md](MOUSE-MESSAGES.md): The messages of the mouse
- [KEYBOARD-MAP.md](KEYBOARD-MAP.md): The keyboard layout
- [USER-TIMERS.md](USER-TIMERS.md): USER timers

## Drawing and printing (GDI)

- [DISPLAY-MODE.md](DISPLAY-MODE.md): Changing the display mode
- [DIB-DEPTHS.md](DIB-DEPTHS.md): Bitmaps into DIBs of fewer colours
- [GDI-COMPARE.md](GDI-COMPARE.md): GDI against Windows 98, item by item
- [METAFILES.md](METAFILES.md): Bitmaps in a metafile
- [PRINTER-DRAWING.md](PRINTER-DRAWING.md): Printing
- [PRINT-TO-FILE.md](PRINT-TO-FILE.md): Printing to FILE

## 3D and video

- [DIRECTX-VERSIONS.md](DIRECTX-VERSIONS.md): The DirectX of the installed Windows
- [DIRECTSHOW.md](DIRECTSHOW.md): DirectShow: Windows Media Player and ActiveMovie
- [ATI-3DCIF.md](ATI-3DCIF.md): The ATI 3D C Interface (ATI Rage)
- [POWERVR-SGL.md](POWERVR-SGL.md): PowerVR SGL (PowerVR cards)
- [RREDLINE.md](RREDLINE.md): RRedline (Rendition Verite cards)
- [S3-METAL.md](S3-METAL.md): S3 MeTaL (S3 Savage cards)

## Sound and music

- [SOUND-MAPPER.md](SOUND-MAPPER.md): The wave mapper's devices and the mixer's levels
- [MIDI-SOUNDFONTS.md](MIDI-SOUNDFONTS.md): SoundFonts for MIDI music
- [DOS-MIDI.md](DOS-MIDI.md): SoundFonts, MT-32 and SC-55 in DOS programs

## Memory and processes (KERNEL)

- [HOST-MEMORY.md](HOST-MEMORY.md): What Windows programs cost the host in memory
- [FILE-MAPPINGS.md](FILE-MAPPINGS.md): Views of file mappings
- [SHARED-SECTIONS.md](SHARED-SECTIONS.md): Shared sections and the modules of a process
- [CRITICAL-SECTIONS.md](CRITICAL-SECTIONS.md): Critical sections shared between processes
- [FORMAT-MESSAGE.md](FORMAT-MESSAGE.md): FormatMessage
- [DOTNET.md](DOTNET.md): .NET programs

## 16-bit Windows programs

- [WIN16-ENTRIES.md](WIN16-ENTRIES.md): Entries of the 16-bit system modules
- [WIN16-WINDOWS.md](WIN16-WINDOWS.md): Window classes and procedures of 16-bit programs
- [WIN16-INTERRUPTS.md](WIN16-INTERRUPTS.md): Interrupts of 16-bit Windows programs
- [WIN16-MMSYSTEM.md](WIN16-MMSYSTEM.md): The 16-bit MMSYSTEM
- [WIN16-STRINGS.md](WIN16-STRINGS.md): The string functions of 16-bit programs
- [WIN16-ATOMS.md](WIN16-ATOMS.md): The local atoms of 16-bit programs
- [WIN16-TOOLHELP.md](WIN16-TOOLHELP.md): TOOLHELP for 16-bit programs

## DOS programs

- [DOS-WINDOW-START.md](DOS-WINDOW-START.md): How the window of a DOS program starts
- [DOS-WINDOW-CONSOLE.md](DOS-WINDOW-CONSOLE.md): Console programs of Windows in an MS-DOS window
- [DOS-WINDOW-MEMORY.md](DOS-WINDOW-MEMORY.md): The memory of a DOS program in an MS-DOS window
- [DOS-WINDOW-MENU.md](DOS-WINDOW-MENU.md): The system menu of the MS-DOS window
- [DOS-WINDOW-MOUSE.md](DOS-WINDOW-MOUSE.md): The mouse of a DOS window
- [DOS-WINDOW-PASTE.md](DOS-WINDOW-PASTE.md): Paste into the MS-DOS window
- [DOS-WINDOW-CLIPBOARD.md](DOS-WINDOW-CLIPBOARD.md): The clipboard for DOS programs
- [DOS-WINDOW-HOOKS.md](DOS-WINDOW-HOOKS.md): Hooks of the session in the MS-DOS window
- [DOS-NETWORK.md](DOS-NETWORK.md): The internet in a DOS program
