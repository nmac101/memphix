# SPDX-License-Identifier: GPL-2.0-or-later
"""What the clipboard and seamless tests share: a guest program and readers of what the host wrote."""
import struct
import subprocess
import sys
import unicodedata
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402
from native_app import ROOT  # noqa: E402

IMPORTS = {
    'KERNEL32': {'ExitProcess': 4, 'GetModuleFileNameA': 12, 'CreateFileA': 28, 'ReadFile': 20, 'WriteFile': 20,
                 'CloseHandle': 4, 'GlobalAlloc': 8, 'GlobalLock': 4, 'GlobalUnlock': 4, 'GlobalSize': 4,
                 'GetModuleHandleA': 4},
    'USER32': {'OpenClipboard': 4, 'CloseClipboard': 0, 'EmptyClipboard': 0, 'GetClipboardData': 4,
               'SetClipboardData': 8, 'EnumClipboardFormats': 4, 'RegisterClipboardFormatA': 4, 'RegisterClassA': 4,
               'CreateWindowExA': 48, 'GetMessageA': 16, 'DispatchMessageA': 4, 'DefWindowProcA': 16, 'SetTimer': 16,
               'PostQuitMessage': 4},
}


def png(width, height, pixels):
    """A PNG file of 8-bit RGB; `pixels` are (r, g, b) from the top left."""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = b''.join(b'\0' + b''.join(bytes(p) for p in pixels[y * width:(y + 1) * width]) for y in range(height))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
            + chunk(b'sRGB', b'\0') + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def dump_image(path):
    """The picture pbdump= wrote: (width, height, [(r, g, b),...]) or None."""
    if path.is_file():
        for line in path.read_text().splitlines():
            parts = line.split()
            if parts and parts[0] == 'image':
                return int(parts[1]), int(parts[2]), [tuple(bytes.fromhex(v)) for v in parts[3:]]
    return None


def build_fixture(out):
    """CLIPTEST.EXE from tools/host_clipboard_fixture.c, a Win32 GUI program
    without a C runtime."""
    environment = neo98.tool_environment()
    work = out / 'fixture'
    work.mkdir(exist_ok=True)
    libraries = []
    for dll, items in IMPORTS.items():
        definition = work / f'{dll}.def'
        definition.write_text(f'LIBRARY {dll}.DLL\nEXPORTS\n' + '\n'.join(f'{n}@{c}' for n, c in items.items()) + '\n')
        library = definition.with_suffix('.lib')
        subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', str(definition), '-l', str(library)],
                       env=environment, check=True)
        libraries.append(library)
    obj = work / 'fixture.obj'
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-stack-protector',
                    '-fno-builtin', '-c', str(ROOT / 'tools/host_clipboard_fixture.c'), '-o', str(obj)],
                   env=environment, check=True)
    exe = work / 'CLIPTEST.EXE'
    subprocess.run(['lld-link', '/machine:x86', '/entry:fixture_entry', '/subsystem:windows,4.0', '/nodefaultlib',
                    '/fixed', '/safeseh:no', '/timestamp:0', str(obj), *[str(x) for x in libraries],
                    '/out:' + str(exe)], env=environment, check=True)
    return exe


def dump(path):
    """What pbdump= wrote: the text and the files of the pasteboard."""
    text, files = None, []
    if path.is_file():
        for line in path.read_text().splitlines():
            kind, _, value = line.partition(' ')
            if kind == 'text':
                text = bytes.fromhex(value).decode('utf-8')
            elif kind == 'file':
                files.append(unicodedata.normalize('NFC', value))
    return text, files


def fixture_output(path):
    lines = {}
    if path.is_file():
        for line in path.read_bytes().decode('latin-1').splitlines():
            key, _, value = line.partition(' ')
            lines.setdefault(key, []).append(value)
    return lines


def image(path):
    """Width, height and a reader of a binary PPM (P6) or PGM (P5)."""
    magic, size, depth, body = Path(path).read_bytes().split(b'\n', 3)
    width, height = (int(v) for v in size.split())
    channels = 3 if magic == b'P6' else 1

    def at(x, y):
        i = (y * width + x) * channels
        return body[i:i + channels].hex()
    return width, height, at


def alpha(path):
    magic, size, depth, body = Path(path).read_bytes().split(b'\n', 3)
    width, height = (int(v) for v in size.split())
    return width, height, lambda x, y: body[y * width + x]
