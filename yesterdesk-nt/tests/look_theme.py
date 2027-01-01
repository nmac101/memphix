#!/usr/bin/env python3
"""Check session/look-theme.cpp and yesterdesk-shared/look: the themes of Linux
programs from a made-up look.txt and look.raw (of session/look.c).

python3 tests/look_theme.py

Needs g++ and the development files of gdk-pixbuf and xcb. With GTK 3's Python
bindings the sheet is also read by GTK, which must find no mistake in it.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LOOK = ROOT.parent / 'yesterdesk-shared/look'
COLORS = ''.join(f'color {i} {0x101010 + i:06x}\n' for i in range(31))
FONTS = 'flat 1\ndpi 96\nbar 25\nfont message 11 400 0 Tahoma\nfont menu 11 400 0 Tahoma\nfont caption 13 700 0 Trebuchet MS\n'


def part(name, width, height, edges='0 0 0 0', text=-1, dot=b'\x10\x20\x30\xff'):
    return f'part {name} {width} {height} {edges} 0 {text} -1\n', dot * (width * height)


class LookTheme(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        cls.program = Path(cls.folder.name, 'look-theme')
        flags = subprocess.run(['pkg-config', '--cflags', '--libs', 'gdk-pixbuf-2.0', 'xcb'], capture_output=True, text=True)
        if flags.returncode or not shutil.which('g++'):
            raise unittest.SkipTest('g++ and the development files of gdk-pixbuf and xcb are needed')
        subprocess.run(['g++', '-std=gnu++17', '-Wall', '-Wextra', '-Werror', '-o', cls.program, ROOT / 'session/look-theme.cpp', *flags.stdout.split()], check=True)
        for sheet in ('gtk.css', 'themed.css', 'themed.gtkrc'):
            shutil.copy(LOOK / sheet, cls.folder.name)

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def write(self, *parts, cut=0):
        """The theme's folder, or None when none was written."""
        home = Path(tempfile.mkdtemp(dir=self.folder.name))
        raw = b''.join(dots for _, dots in parts)
        (home / 'look.txt').write_text(COLORS + FONTS + ''.join(line for line, _ in parts))
        (home / 'look.raw').write_bytes(raw[:len(raw) - cut])
        # No display: there is no XSETTINGS manager to tell, which is its only complaint.
        env = {'PATH': os.environ['PATH'], 'HOME': str(home), 'YESTERDESK_NT_LOOK': str(home)}
        self.assertEqual(subprocess.run([self.program], env=env, capture_output=True).returncode, 1)
        name = home / 'name'
        return home / '.themes' / name.read_text() if name.exists() else None

    def test_classic(self):
        theme = self.write()
        css = (theme / 'gtk-3.0/gtk.css').read_text()
        self.assertIn('@define-color face #10101f;', css)
        self.assertNotIn('parts/', css)
        self.assertFalse((theme / 'parts').exists())
        self.assertNotIn('pixmap', (theme / 'gtk-2.0/gtkrc').read_text())

    def test_style(self):
        theme = self.write(part('BUTTON-1-1', 9, 9, '3 2 3 2', 0x123456), part('SCROLLBAR-3-1', 17, 11, '4 2 4 2'), part('SCROLLBAR-9-1', 8, 7),
                           part('WINDOW-7-1', 4, 9), part('WINDOW-8-1', 4, 9), part('WINDOW-9-1', 5, 4), part('WINDOW-7-2', 4, 9), part('WINDOW-8-2', 4, 9), part('WINDOW-9-2', 5, 4))
        css = (theme / 'gtk-3.0/gtk.css').read_text()
        self.assertRegex(css, r'\nbutton \{[^}]*BUTTON-1-1\.png"\) 3 2 3 2 / 3px 2px 3px 2px[^}]*color: #123456')
        self.assertIn('rgba(48,32,16,1.000)', css)  # the dots are BGRA
        self.assertNotIn('BUTTON-1-2', css)
        self.assertNotIn('@part(', css)
        self.assertNotIn('button.default, button:focus:not', css)  # the classic one gave way
        self.assertIn('padding: 4px', css)
        for picture in ('BUTTON-1-1', 'FRAME-2', 'SCROLLBAR-3-1-first', 'SCROLLBAR-9-1-wide'):
            self.assertEqual((theme / f'parts/{picture}.png').read_bytes()[:4], b'\x89PNG')
        self.assertIn('BUTTON-1-1=3 2 3 2 0 1193046\n', (theme / 'parts/parts.ini').read_text())
        rc = (theme / 'gtk-2.0/gtkrc').read_text()
        self.assertIn('file = "../parts/BUTTON-1-1.png" border = { 2, 2, 3, 3 }', rc)
        self.assertEqual(rc.count('{'), rc.count('}'))
        try:
            import gi
            gi.require_version('Gtk', '3.0')
            from gi.repository import Gtk
        except (ImportError, ValueError):
            return
        wrong = []
        provider = Gtk.CssProvider()
        provider.connect('parsing-error', lambda _, where, error: wrong.append((where.get_start_line(), error.message)))
        provider.load_from_path(str(theme / 'gtk-3.0/gtk.css'))
        self.assertEqual(wrong, [])

    def test_wrong(self):
        self.assertIsNone(self.write(part('BUTTON-1-1', 9, 9), cut=1))
        self.assertIsNone(self.write(('part BUTTON-1-1 5000 5000 0 0 0 0 0 -1 -1\n', b'')))


if __name__ == '__main__':
    unittest.main()
