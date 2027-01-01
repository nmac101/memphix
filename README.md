# YesterDesk

A desktop environment for X11 in which Windows 98 is the desktop and the window
manager: its frames, Start menu, taskbar and tray hold Windows and Linux
programs alike. No virtual PC: Windows programs run directly on the processor,
and Explorer, the dialogs and the system programs are the real ones from your own
Windows 98 CD.

How it works, how to try it in a window and what it cannot do is in
[docs/DESKTOP-SESSION.md](docs/DESKTOP-SESSION.md). How an AI model or a script drives it is in
[docs/AUTOMATION.md](docs/AUTOMATION.md). Linux programs can show windows of Windows 98 too:
[docs/TOOLKIT.md](docs/TOOLKIT.md). Windows 2000, XP, 7 and ReactOS can be desktops beside it:
[docs/WINDOWS-VERSIONS.md](docs/WINDOWS-VERSIONS.md).

## What you need

- A 64-bit x86 PC with Linux 5.11 or newer and X11: Debian 13, Ubuntu 24.04 or
  later for the package. 3D needs OpenGL 2.1 or Vulkan.
- An image of the Windows 98 Second Edition CD that came with a PC (OEM), in
  English, German or Spanish, and its product key; or the drive C: of an
  installed Windows 98, as a folder or ZIP.
- About 2 GB of free disk space.

YesterDesk contains no Microsoft software. Setup takes it from your CD.

## Building and installing

On Debian or Ubuntu:

```sh
sudo apt install git make clang-18 llvm-18 lld-18 libsdl2-dev libgtk-3-dev \
    cmake ninja-build python3-venv pkg-config zlib1g-dev patchelf \
    libvulkan-dev libshaderc-dev glslang-tools \
    libpipewire-0.3-dev libxcomposite-dev libxdamage-dev curl xz-utils \
    gcc-mingw-w64 golang-1.24-go libxcb1-dev libxcb-{randr,composite,damage,render,shape,xfixes,xtest}0-dev \
    libxcb-present-dev libxcursor-dev libxkbcommon-dev libgdk-pixbuf-2.0-dev libpango1.0-dev
git clone https://github.com/nmac101/yesterdesk.git
cd yesterdesk
export NEO98_LLVM_BIN=/usr/lib/llvm-18/bin
python3 neo98.py app --target linux-x64
python3 tools/yesterdesk_deb.py
sudo apt install ./build/yesterdesk_*_amd64.deb
```

Then choose **Windows 98** on the login screen (or let YesterDesk be the login screen too:
[docs/LOGIN-SCREEN.md](docs/LOGIN-SCREEN.md)). The first time, Setup asks for the CD
image and the product key and installs Windows.

[docs/BUILDING.md](docs/BUILDING.md) has the details and the tests,
[ARCHITECTURE.md](ARCHITECTURE.md) explains how the inside works, and
[docs/KNOWN-GAPS.md](docs/KNOWN-GAPS.md) lists what Windows 98 does and YesterDesk does
not do yet.

## License

YesterDesk is a fork of [Neo98](https://github.com/horvath456/neo98), which does the
hard part, and like it free software under the GNU General Public License, version 2
or (at your option) any later version. See [COPYING](COPYING). The other projects it
builds on are in [THIRD_PARTY.md](THIRD_PARTY.md).

This license does not cover the original pages of Windows Update in
`tools/yesterdesk/windows-update/pages`: they are (c) Microsoft
Corporation, included for preservation.

YesterDesk is an independent project and isn't affiliated with Microsoft, which owns the
Windows trademark.
