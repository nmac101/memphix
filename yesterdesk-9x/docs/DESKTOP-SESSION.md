# The desktop session

YesterDesk is Neo98 as the desktop of an X11 session. The desktop, the windows'
frames, the taskbar, the Start menu and the tray are those of Windows 98; Linux
programs run beside the Windows ones and appear in all of them. There is no
other window manager: Windows places, stacks, moves and sizes every window.

## Installing

Build the package (README.md). On Debian 13, Ubuntu 24.04 or later, as a .deb:

```sh
python3 tools/package.py 9x        # in the folder above yesterdesk-9x
sudo apt install ./build/yesterdesk-{9x,login}_*_amd64.deb
```

On other systems:

```sh
sudo build/Neo98.AppDir/usr/share/yesterdesk/install.sh            # to /opt/yesterdesk
sudo build/Neo98.AppDir/usr/share/yesterdesk/install.sh --remove   # and away again
```

Choose **Windows 98** as the session on the login screen, or use the one of
YesterDesk ([LOGIN-SCREEN.md](../../yesterdesk-shared/login/LOGIN-SCREEN.md)). Without a
drive C: Setup opens first and puts it in `~/.yesterdesk/Windows98`, unless you type
another folder. One that is already installed stays where it is, also the one of
Neo98 (`~/.local/share/neo98/Machines/Windows98`). Do not use it in Neo98 and YesterDesk at once.

Setup fills the screen in the text mode of DOS and is used by keyboard. Choose
the ISO of Windows 98 SE (also inside a ZIP or 7z), or a folder or ZIP with an
installed Windows 98, then type the product key and the folder for drive C:.
An ISO needs cabextract and nasm: Windows' own Setup engine installs it inside
YesterDesk, with a gauge and the files it copies. It has to be the CD that came with a
PC (OEM). The monitor is in 720x400, if it has this mode (else 640x480; the picture is never enlarged), and in its usual one again
afterwards. Keys that do nothing beep: from the PC speaker, which `install.sh` lets the
user at the computer sound, or else from the sound card. Sticks and disks have to be
mounted already. F3 leaves Setup and ends the session.

## In a window

**YesterDesk in a window** in the menu of another desktop, or

```sh
/opt/yesterdesk/usr/share/yesterdesk/yesterdesk-session --window            # 1024x768
/opt/yesterdesk/usr/share/yesterdesk/yesterdesk-session --window=1280x960
```

(from `build/Neo98.AppDir` without installing). It is the same session on a small
X server of its own, Xephyr (packages `xserver-xephyr` and `xauth`), so Linux
programs started in it stay in the window. Ctrl+Shift gives the window all keys,
also Alt+Tab and the Windows key, and takes them back. Shut Down or closing the
window ends only this session. A game in a smaller mode fills the window, smoothly
enlarged. The menu bar above the desktop is that of the tray icon below, with Edit,
Pause and Quit besides. Its settings are in `~/.config/yesterdesk-window`; drive C: is the one of the
login session, so use only one of them at a time. 3D is drawn by the processor.

## What works how

- **Start menu.** Linux programs are in **Programs**, among those of Windows and in
  the folders it has for each kind: **Games**, **Accessories** and there
  **Entertainment**, **Communications**, **Internet Tools** and **System Tools**;
  browsers, mail, office and programming are in Programs itself. Also
  `linux firefox` in the Run box starts one by the name of its entry. The
  list follows what is installed while the session runs. Shortcuts can be dragged,
  renamed, copied and deleted like any other: they stay where they were put, and a
  deleted one comes back only when its program is installed anew.
- **Windows.** A Linux window sits in a real window of Windows, with its title
  bar, system menu, borders and taskbar button. A click on the taskbar button of
  the active window minimizes it, the next one restores it. Cascade, Tile and Minimize All
  include it. Full screen covers everything, windows that are always on top too, until another window is in front. A terminal
  grows by whole letters. A dialog larger than
  the screen is made to fit, and stays in front of the window that waits for it. A program
  that no longer answers when it is closed gets "End Task" of Windows.
- **Tray.** Icons of the StatusNotifierItem kind (AppIndicator, KDE, Qt,
  Electron) appear beside the Windows ones, with their menus. Icons of
  the older XEmbed kind are there too; their menu is the program's own.
- **YesterDesk icon.** The window with a penguin in the tray has the menu of YesterDesk: open a program
  or a disc image, DOS settings, restart Windows (also in safe mode), MIDI, the
  frame rate limit of games, serial ports, network. Seamless mode of the plain host has the same icon, in the tray of the
  desktop around it, if that shows StatusNotifierItem icons.
- **File dialogs.** A Linux program that asks its desktop for one (the portal
  FileChooser: GTK 3 and 4, Firefox, Flatpak) gets Open, Save As or Browse for
  Folder of Windows (`yesterdesk-shared/portal/dialogs.h`; `LINUX.EXE` shows it). This needs
  `xdg-desktop-portal`. Programs of GTK 3 and 2 that make their dialog themselves
  (Mousepad, L3afpad, Xarchiver) get it too, through a module of GTK
  (`yesterdesk-shared/portal/gtk_module.c`): the lists and check boxes they add
  are below "Files of type". What else they add, a preview or a button, has
  no place there, so those dialogs stay GTK's (Geany), and so do those that a
  program of GTK 4 makes itself. Z: is read-only there, so saving works in H:. Qt programs
  keep the dialog of Qt in the Windows style: its portal theme has no colours of
  its own.
- **Screen sharing.** A Linux program that asks its desktop to share the screen
  (the portal ScreenCast: browsers, programs for calls, Flatpak) gets a window of
  Windows that lists the entire screen and the open windows of both systems. The
  picture goes through PipeWire (the package `pipewire`; no session manager is
  needed, and the sound stays with PulseAudio), from a `yesterdesk-cast` of its own
  for each share, at most 30 times a second and only when something changed. A
  shared Linux window is whole also below others; of a Windows window the covered
  parts stay as they were last seen. A minimized window is not in the list. Sound
  of other programs is not shared. `tools/test_screen_sharing_host.py` is the test.
- **Message boxes.** A plain message or question that a program or script asks
  with `zenity`, `kdialog` or `xmessage` is a message box of Windows, with the
  answer going back as usual (`yesterdesk-shared/portal/message-box`). Lists, forms, own
  buttons, texts over 1000 letters and letters that Windows lacks stay with the real program, and so do
  the message boxes that a program draws itself.
- **Extra keys.** `tools/host_media_keys_linux.h`. The My Documents, My Pictures,
  My Music, Messenger and Log Off keys of the Microsoft MultiMedia Keyboard on PS/2
  get their codes from `tools/yesterdesk/59-yesterdesk-keyboard.hwdb`. Messenger opens
  that of Windows if it is installed, else a Linux program of the category
  InstantMessaging.
- **Close Program.** Ctrl+Alt+Delete opens it over any window; each window of a
  Linux program is a row there, and End Task closes that window.
- **Terminal.** Ctrl+Alt+T and "Linux Prompt" beside the MS-DOS Prompt in the
  Start menu open `tools/yesterdesk/bin/x-terminal-emulator`: xterm with the text
  font of MS-DOS (from `EGA.CPI` of drive C:, `tools/host_dos_font_linux.h`), 80 by
  25 and the colours of a VGA, with the shell of the user. Linux programs of this
  session find it before any other terminal; other desktops keep theirs.
  Ctrl+Shift+C copies and Ctrl+Shift+V pastes.
- **MIDI**: music plays with the instruments of Windows 98 itself
  (`WINDOWS\SYSTEM32\DRIVERS\GM.DLS`, `src/sound_dls.h`), as "Microsoft GS
  Wavetable SW Synth". Every MIDI port Linux knows (the synthesizer of a sound
  card, a USB device, FluidSynth) is a device of Windows too
  (`tools/host_midi_linux.h`), chosen under Multimedia > MIDI > Single
  instrument for Windows and DOS programs. The synthesizer of a sound card may
  need its own sounds loaded in Linux first.
- **Start sound**: Windows' saved levels and the volume of Linux are set before
  it begins, so its loudness does not change while it plays.
- **Special keys** (XF86 keysyms, `tools/host_media_keys_linux.h`). Volume and
  mute set the volume of Windows and Linux; mute of the microphone and the
  brightness of a laptop's screen (logind) are those of Linux. Play, stop,
  previous and next go to the Linux player that plays (MPRIS), then to an open
  Windows Media Player or CD Player, then to any Linux player. Web and mail
  start the default program of Linux; calculator, explorer and media player
  those of Windows. Back, forward, refresh, cut, copy and paste reach Windows
  programs as Alt+Left, Alt+Right, F5, Ctrl+X, Ctrl+C and Ctrl+V. Sleep and power
  stay with logind.
- **Keys.** The Windows key, Ctrl+Esc and Win+letter reach Windows from any
  window. Alt+Tab goes through all windows, Alt+F4 and Alt+Space are those of
  Windows. Other keys go to the Linux program in front. Global shortcuts of Linux
  programs work; with the Windows key, those that no program of Windows has.
- **Print Screen** puts the screen, Linux windows and all, on the clipboard, and
  Alt+Print Screen the window in use. A Linux program that takes the key gets it.
- **Windows Update** in the Start menu installs the updates of Linux, with pages
  you can replace ([WINDOWS-UPDATE.md](../../yesterdesk-shared/windows-update/WINDOWS-UPDATE.md)).
- **User name.** The user of Windows has the name of your Linux account.
- **Welcome to Windows 98** opens at every start until you clear its box.
- **Log Off** ends the session. **Shut Down** turns the computer off and
  **Restart** restarts it, if the session was started from the login screen; else
  Restart is one of Windows only. All of them close the Linux programs before the
  exit sound, after a question that keeps the screen dimmed. Programs of Windows are asked one by one
  too, and each question comes to the front, also that of a minimized program. When a
  program of Windows asks for a restart, as installers do, or Windows crashes,
  only Windows starts again, and the Linux programs stay open: after a restart
  they are off the screen until the new desktop is there. When only Explorer
  crashes, it alone starts again, and all other programs stay open.
- **MS-DOS mode** has the computer to itself: Linux programs are closed, after
  the question of Windows about unsaved work, and one that does not go within
  five seconds is ended. The monitor is in the mode of the program, 720x400 for
  text and 640x400 for pictures, if it has those, else 640x480
  (`../yesterdesk-shared/screen/monitor_mode.h`). Games
  and screen savers get the mode they ask for. Nothing is stretched: a picture
  smaller than the monitor's mode is shown in whole multiples, with black around it.

Settings are in `~/.config/yesterdesk/settings.ini`. The registry is written every ten
seconds when it changed, and when the X server goes away, so a crash or a power cut
loses little.
- **Title bars.** A program that draws its own (GNOME's, Firefox with its title
  bar hidden) or wants none says so in `_MOTIF_WM_HINTS`, and its window has no
  frame of Windows then. The taskbar, Alt+Tab and the system menu (Alt+Space)
  treat it as any other; its own title bar and edges move and size it. Firefox
  is told that it may (`MOZ_GTK_TITLEBAR_DECORATION`); "Title Bar" in its
  Customize Toolbar page brings the one of Windows back.
- **Files.** Explorer has the home folder as drive H: and all of Linux, to look
  at, as Z:. My Documents is the Documents folder of XDG (`user-dirs.dirs`), and
  Documents, Pictures, Music, Videos and Downloads are in the Favorites menu.
  Nothing is written there but what the user does: no index files, and
  permissions stay. What Windows keeps in a `desktop.ini` is an extended
  attribute of the folder (`user.yesterdesk.desktop.ini`). Files whose name begins with a dot are hidden. No
  folder is deleted through a link; files of 4 GB and more cannot be read;
  `/proc`, `/sys`, `/dev`, pipes and links that lead back up are not shown. DOS
  programs have H: and Z: too, with the same short names; the drive DOSBox
  has for its own files is Y: (`own_drive` in `tools/build_dosbox_pure.py`). Without the session, My Documents is
  `C:\My Documents` again. (`HostVolume::Drive::Shared`,
  `tools/test_linux_folder.py`)
- **Discs, sticks and floppies** (`tools/host_devices/linux.cpp`, needs
  udisks2). The CD drive is D: and the floppy drive A:, also when empty; a stick
  gets the next letter from E: when it is plugged in. AutoPlay runs the
  `AUTORUN.INF` of a CD and plays an audio CD, which has its tracks as `.cda`
  files. Eject in Explorer, CD Player or the tray opens the drive, and the tray
  lets a stick be removed safely. A floppy tells nobody that it was put in, so it
  is mounted when a program looks at A: and let go 3 seconds after the last use:
  wait for the light to go out. These disks get no `.neo98-index` and no Recycle
  Bin. DOS programs use them all, as they do every drive of Windows, and a drive
  is not ejected while one has a file open there. A CD that is changed for another
  shows in an MS-DOS Prompt opened afterwards. An empty A: reads as an empty disk
  in DOS, without "Not ready reading drive A".
- **Disc images.** A double click on an `.iso` or `.img`, in Explorer or a Linux
  program, puts it into the drive it belongs to: a CD image into D:, one of the
  size of a floppy into A:. The next one takes its place, and Eject takes it out.
  udisks2 mounts them. CD images have the icon of a CD, whatever opens them.
- **Recycle Bin.** For H: it is the trash of Linux (`~/.local/share/Trash`):
  what one side deletes the other shows, restores and empties. Windows does not
  empty it by itself when it is full. Drive C: has its own bin.
  (`tools/host_trash_linux.h`)
- **Default programs** (`tools/host_types_linux.h`). File types and the links of
  the web, FTP and mail open in the same program on both sides. The side where a
  program was chosen last has it: "Open with" or an installer in Windows, or a
  default in Linux (`~/.config/mimeapps.list`). A Linux program chosen in "Open
  with" becomes the default of Linux for every desktop; that Linux opens a type in
  Windows is of this session only (`~/.config/yesterdesk-mimeapps.list`,
  `yesterdesk-windows.desktop`). Where nobody chose, Windows has text, bitmaps,
  sounds and help (below) and what Linux has no program for, and Linux the rest.
  Scripts, themes and the like always stay with Windows. The program that comes by
  name does not change: the Internet Explorer icon opens Internet Explorer.
- **Windows programs in Linux.** Linux programs open an `.exe` in the running
  Windows, folders in Explorer, text in Notepad, and RTF, bitmaps, WAV, MIDI and
  MP3, fonts and help files in the programs of Windows. Web pages and mail stay
  with Linux. These defaults hold in this session only, and the user's own come
  first. (`tools/yesterdesk/applications`, `--open-in`)
- **Volume.** The volume control of Windows, also the one in the tray, sets the
  main volume of Linux (`amixer`, from alsa-utils; through it PipeWire and
  PulseAudio as well), so Linux programs follow it. Windows takes the volume of
  Linux when it starts; a change made in Linux later shows at the next start.
- **Selected text.** As in Windows, selecting copies nothing: the middle button
  does not paste it in Linux programs (links, tabs and scrolling with it work), and
  Shift+Insert in xterm pastes the clipboard. Ctrl+C and Ctrl+V are not affected.
- **Dropped files.** What is dragged from a Linux program to Explorer, the
  desktop or a Windows program is dropped there by OLE, always as a copy.
- **Dragged pictures.** X11 shows no window through another without a compositor,
  so what is see-through in the picture that a Linux program drags is cut out, and
  what is half so becomes a pattern of dots (`tools/host_drag_picture_linux.h`).
  GTK 3 needs a module for it (`yesterdesk-shared/portal/gtk_module.c`). Chromium and older
  versions of Qt 6 fill the background themselves.
- **Picture.** The desktop is drawn by the processor straight into its X window,
  without OpenGL, which on older graphics cards held pictures back after a change
  of the monitor's mode. The monitor takes the mode Windows asks for: that of a
  full screen saver, game or MS-DOS program, and back. Before a window over
  the whole screen is made, the Linux windows are put into Windows' own picture of
  the screen, for savers that play with it (`Photograph`). A Linux program that
  has the whole screen may choose a mode too: Windows keeps its resolution
  behind it, and the program keeps the keyboard. While a window is dragged,
  the wallpaper and the windows below come from a kept copy of what was covered
  (`CoveredPicture` in `src/user_visible.inc`), and a window that is erased and
  painted again keeps its old picture on the monitor until it has painted, for a
  second at most (`veils`); Windows itself flickers there.
- **Pointers.** The pointers of Windows, those of the chosen scheme, are written
  to `~/.icons/YesterDesk` as an X cursor theme, and Linux programs get it through
  `XCURSOR_THEME`, and by the resource `Xcursor.theme` of the X server, the only
  one that Qt 6 reads. A scheme chosen in the Control Panel shows in open programs
  too, when the pointer next enters a window; animated ones move there, and pointer trails follow them.
  A drag shows the pointers of `OLE32.DLL`: move, copy, link and not here.
  While a window is dragged, the pointer stops at the taskbar, as in Windows.
- **Controls, colours and fonts.** GTK 2, 3 and 4 get a theme made of the user's
  scheme (`~/.themes/YesterDesk-*`, named by XSETTINGS), Qt 5 and 6 their own
  "Windows" style with its colours (`kdeglobals`) and, in the package, the style
  YesterDesk over it (`yesterdesk-shared/look/qt_style.cpp`), which has the measures of
  Windows. The check boxes, radio buttons and sliders of both are drawn from the
  dots in `yesterdesk-shared/look/control_art.h`. Both have the fonts of drive C: (`fonts.conf`),
  never smoothed, because Windows 98 has no ClearType. The font of message boxes also serves programs that ask for
  `Sans`, `sans-serif`, `system-ui` or the font of another desktop (`system-font.conf`). They show no bitmap
  fonts, so MS Sans Serif, MS Serif, Small Fonts, Fixedsys, Terminal and System
  are TrueType fonts made of the dots of their `.FON` files
  (`tools/host_sans_font_linux.h`, `tools/test_sans_font.cpp`), with letters of
  Tahoma and the like for those they lack. Courier is called Courier VGA, or every
  web page and PDF that asks for a Courier would get the bitmaps. GTK cannot do all that Windows does: rows of lists are a
  little higher, trees have no lines, GTK 4 has no arrows on scroll bars and GTK 3
  has the buttons of a number side by side. None of it applies outside of the session. A scheme chosen in
  Display Properties shows in open GTK programs at once and in Qt programs when
  they next start. Programs made with libadwaita take no themes, one with
  a Qt of its own that is older than that of the package looks like Fusion, and a
  `~/.config/kdeglobals` of Plasma comes before the one of YesterDesk.
- **Icons.** Folders, files, drives, toolbars and messages of GTK and Qt
  programs, and plain tools such as a calculator or a terminal, have the icons
  in the user's own Windows (`~/.local/share/icons/YesterDesk-Icons`, written at
  every start). A logo Windows has none for is redrawn in its manner: hard
  edges, a dither of few colours, dark outline. What neither covers comes from
  the user's own icon theme.
- **Names** (`tools/host_names_linux.h`). The display adapter, monitor, sound,
  network and disk devices and the processor have the names Linux knows them by;
  what Linux cannot name keeps one Windows 98 knows. With several sound cards it is
  the first. Drive C: has no label, and System Properties has no page of the maker.
  Files and registry keys that programs look up still say `NEO98`.
- **Memory.** System Properties shows what the computer has, up to 4095 MB: the
  number has 32 bits. Programs are told of 1 GB at most, since many of that time
  fail with more.

### Control Panel

What a page changes also holds for Linux programs (`tools/host_control_linux.h`).

| Page | In Linux |
| --- | --- |
| Mouse | buttons for the left hand, double-click, speed (once it was set in Windows), pointers, trails |
| Keyboard | repeat and its delay, blinking of the cursor, layout (`setxkbmap`); the layout follows Linux too, at once, and every one with Latin letters has its keys in Windows as far as Windows-1252 has the characters |
| Accessibility | StickyKeys, FilterKeys and MouseKeys in Linux windows too |
| Display | resolution and refresh rate (`xrandr`; the rate under Advanced > Adapter, and Windows always runs at that of the monitor), colours, fonts, screen saver; input in Linux windows and films hold the saver back |
| Power Management | turns the monitor off (DPMS) |
| Date/Time | clock and time zone (`timedatectl`); a clock set by hand is no longer set over the network |
| Network | name of the computer (`hostnamectl`); addresses stay with Linux |
| Internet | proxy, for GNOME's setting and in the environment of programs started afterwards |
| Regional Settings | formats of programs started afterwards, when Linux has that locale |
| Sounds | the sounds of Windows in Linux programs: messages of GTK 3 programs and Firefox (a sound theme, played by `libcanberra-gtk3-module`), every beep of X11, "Open program" and "Close program". An event without a sound is silent |
| Add/Remove Programs | lists Linux programs and removes their package (apt, dnf, pacman, Flatpak, Snap) |
| Printers | a PostScript printer at LPT1 prints on the default printer of Linux (`lp`) |

Clock, time zone, name and removing a program concern the whole computer: a
terminal opens and asks for the password. Refused, Windows takes the value of
Linux back. At every login Windows has the clock, zone and name of Linux.

Not connected: Add New Hardware, Modems, Telephony, ODBC, Passwords and Users
(accounts are those of Linux).

### What comes from the Linux kernel

- **Stand By.** In **Start > Shut Down** and, after a time without input, in
  Power Management, when `systemd-logind` says that the computer can sleep. A
  film or call that holds the screen saver off holds this off too.
- **Serial ports.** COM1 and COM2 are `/dev/ttyS0` and `/dev/ttyS1` where the
  computer has them; the first free one is otherwise a USB adapter (`ttyUSB*`,
  `ttyACM*`), also one plugged in later. DOS programs use the same ports. The package
  gives whoever sits at the computer access to them (a udev rule). HyperTerminal offers
  COM1 only. `NEO98_COM1` and `NEO98_COM2` name another device.
- **System Monitor** (Add/Remove Programs > Windows Setup > System Tools) shows
  processor, threads, memory, swap file and disk traffic of the whole computer.

### Wi-Fi and Bluetooth

The tray shows `nm-applet` (package network-manager-gnome, or
network-manager-applet) and `blueman-applet` (blueman) when they are installed;
the latter only with a Bluetooth adapter. NetworkManager must manage the network.

## Limits

- Windows uses the first screen only, and nothing is scaled for HiDPI.
- There is no screen lock, notification service or setting for several screens; programs
  such as `xscreensaver`, `dunst` and `arandr` do that. Log-in autostart entries
  (`~/.config/autostart`) start with the session.
- A file deleted on another drive than H: cannot be restored from Windows, only
  from Linux. A file system without extended attributes keeps no folder settings.
- In "Open with" all Linux programs have the same icon.
- All programs of Windows share one process: `xkill` on one of their windows ends
  the session. `wmctrl -c` closes just the window.
- Updates of Neo98 are not offered in the session: they would lack it.

## Inside

| Part | Does |
|---|---|
| `tools/yesterdesk/yesterdesk-session` | starts the host, restarts the host after a crash |
| `../yesterdesk-shared/screen/stop-screen.cpp` | the blue screen, when Windows ended by itself three times |
| `tools/host_desktop_linux.h` | the Linux half: the X11 window manager, tray items over D-Bus, Start menu links, keys |
| `../yesterdesk-shared/wm/` | what Linux windows ask of a window manager and are told by it, the same code as in `yesterdesk-nt` |
| `tools/host_tray_linux.h` | the menu bar of the host as the menu of a tray icon |
| `tools/host_windows_linux.h` | the windows of Windows as X11 windows: their pictures, order and properties |
| `../yesterdesk-shared/screen/monitor_mode.h` | the monitor in the modes of DOS, for Setup, MS-DOS mode and the stop screen |
| `tools/host_cursors_linux.h` | the pointers of Windows as an X cursor theme |
| `tools/host_icons_linux.h` | the icons of Windows as an icon theme, and logos drawn like them |
| `../yesterdesk-shared/look`, `tools/host_look_linux.h`, `tools/host_sans_font_linux.h` | the controls, colours and fonts of Windows for GTK and Qt |
| `tools/host_trash_linux.h`, `tools/host_types_linux.h` | the trash of Linux as Recycle Bin, its programs as those of file types |
| `tools/host_control_linux.h`, `host_clock_linux.h`, `../yesterdesk-shared/session/proxy.h` | the Control Panel as the settings of Linux |
| `tools/host_counters_linux.h`, `host_sleep_linux.h`, `host_comm.h` | the counters of the kernel, Stand By, the serial ports |
| `tools/host_volume_linux.h` | the volume of Windows as the one of Linux |
| `tools/host_devices/desktop.c` | `LINUX.EXE`, the Windows half: a window around each Linux window, Alt+Tab, tray icons, menus |
| `tools/host_automation_linux.h`, `../yesterdesk-shared/automation` | the session for programs that drive it ([AUTOMATION.md](../../yesterdesk-shared/automation/AUTOMATION.md)) |
| `tools/host_setup_dos_linux.h` | Setup, when there is no Windows yet |
| `AH_IOCTL_DESKTOP` in `src/host_devices_abi.h` | the records the halves exchange |

Every top-level window of Windows is an X11 window with its own picture, name,
class and program, so `xprop`, `wmctrl`, `xdotool` and compositors such as
`picom` treat it like any other. A Linux window lies inside its window of
Windows. The desktop is the X11 window at the bottom; a game or screen saver
in another mode, and MS-DOS mode, get that one in front of all others. Windows
stays the window manager: place, size, order and focus are read from USER
every frame, and what an X11 tool asks for is asked of USER.

`python3 tools/test_desktop_session_host.py` tests all of it on a copy of an
installed drive C:, `python3 tools/test_dos_setup_host.py` tests Setup.
