# Third-party software

Neo98 builds on a lot of open source work. Thank you to everyone behind these
projects.

The exact versions, download addresses and checksums are pinned in
`fex/dependencies.json` and `unicorn/dependencies.json`. The license texts are in [LICENSES](LICENSES), and
the package carries a copy of them.

## Inside the app

| Project | What Neo98 uses it for | License |
| --- | --- | --- |
| [FEX](https://github.com/FEX-Emu/FEX) | Translating x86 code to ARM64 (not in the x86-64 package) | MIT |
| [Unicorn](https://github.com/unicorn-engine/unicorn), based on [QEMU](https://www.qemu.org) | Running 16-bit code, and as a second CPU backend, on ARM64 (not in the x86-64 package) | GPL-2.0, with parts under LGPL-2.1, BSD and MIT |
| [DOSBox Pure](https://github.com/schellingb/dosbox-pure) | DOS programs; its TinySoundFont (MIT) plays SoundFonts | GPL-2.0-or-later |
| [SDL](https://www.libsdl.org) 2 | Window, input, sound and game controllers | zlib |
| [FreeDOS](https://github.com/FDOS/kernel) boot sector | Starting Windows Setup from CDs that can't boot on their own | GPL-2.0-or-later |
| [TimGM6mb](https://packages.debian.org/source/sid/timgm6mb-soundfont) by Tim Brechbill | The included SoundFont, a separate file with the instruments for MIDI music | GPL-2.0 |

FEX brings a few libraries of its own:
[fmt](https://github.com/fmtlib/fmt) (MIT),
[range-v3](https://github.com/ericniebler/range-v3) (BSL-1.0),
[unordered_dense](https://github.com/martinus/unordered_dense) (MIT),
[VIXL](https://github.com/FEX-Emu/vixl) (BSD-3-Clause),
[xxHash](https://github.com/Cyan4973/xxHash) (BSD-2-Clause),
[SoftFloat](https://www.jhauser.us/arithmetic/SoftFloat.html) (BSD-3-Clause),
[Cephes](https://www.netlib.org/cephes/) (BSD) and
[tiny-json](https://github.com/rafagafe/tiny-json) (MIT).

Neo98 uses patched builds of Unicorn and DOSBox Pure. The patches are part of
the Neo98 source code.

## Setup toolkit

To install Windows from your own ISO without installing anything, the Mac app
(`Contents/Resources/toolkit`) and the Linux package (`usr/lib/neo98/toolkit`)
carry a few separate programs. Neo98 starts them as programs; they are not
linked into Neo98 and keep their own licenses (copies in `toolkit/licenses`).
`tools/setup_toolkit.json` pins their versions and checksums.

| Project | What Neo98 uses it for | License |
| --- | --- | --- |
| [QEMU](https://www.qemu.org) `qemu-system-i386`, with [SeaBIOS](https://www.seabios.org) and the VGA BIOS | Running Windows 98 Setup once | GPL-2.0; BIOS images LGPL-3.0 and LGPL-2.1 |
| [mtools](https://www.gnu.org/software/mtools/) | Writing the FAT disk and boot floppy of Setup | GPL-3.0-or-later |
| [cabextract](https://www.cabextract.org.uk) with libmspack | Unpacking boot files from the CAB archives on your CD | GPL-3.0-or-later, libmspack LGPL-2.1 |
| [NASM](https://www.nasm.us) | Assembling the small Windows programs that call Windows' own Setup engine | BSD-2-Clause |
| [Tesseract](https://github.com/tesseract-ocr/tesseract) with [Leptonica](https://github.com/DanBloomberg/leptonica) and the English model | Reading Setup's dialogs to answer them | Apache-2.0, Leptonica BSD-2-Clause |
| [Python](https://www.python.org) ([python-build-standalone](https://github.com/astral-sh/python-build-standalone)) | Running the setup assistant | PSF-2.0 |

The libraries these programs need (GLib, pixman, and on Linux the libraries
of Tesseract) are copied from the build machine with their licenses.

## 3D graphics

| Project | What Neo98 uses it for | License |
| --- | --- | --- |
| [Vulkan loader](https://github.com/KhronosGroup/Vulkan-Loader) | Talking to the graphics driver (a system library) | Apache-2.0 |
| [shaderc](https://github.com/google/shaderc), with [glslang](https://github.com/KhronosGroup/glslang) and [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | Compiling shaders while a game runs | Apache-2.0, glslang also BSD and MIT |

Apache 2.0 works with the GPL version 3 but not with version 2. Since nothing
that is linked into Neo98 for Linux is limited to the GPL version 2, a Linux
package with shaderc is distributed under the GPL version 3
([LICENSES/GPL-3.0.txt](LICENSES/GPL-3.0.txt)). The programs of the setup
toolkit and the SoundFont are separate works in the same package and keep
their own licenses.

## Only for development and tests

Build and test scripts download these, but they never end up in the app:

- Tests from [Wine](https://www.winehq.org) and [ReactOS](https://reactos.org) (LGPL and GPL), to compare Neo98 with Windows
- The SDL test suite (LGPL)

## Microsoft software

Neo98 contains no Microsoft software. The files it needs from Windows, such
as system DLLs, fonts and icons, come from the user's own Windows 98 CD, and
Microsoft's license terms apply to them.
