#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Setup installs from an ISO without QEMU where the build has a neo98-cli, and in QEMU only otherwise or when asked."""
import contextlib
import io
import os
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

import direct_setup
import linux_setup
import setup_win98

RECORD = {'name': 'CD', 'size': 1, 'sha256': '0' * 64}
KEY = '-'.join(letter * 5 for letter in 'ABCDE')   # the form of a product key, and none


class DirectSetupTest(unittest.TestCase):
    def setup(self, temporary, installed=True, cli='/neo98-cli', **options):
        """setup_win98.setup on an image file, with the installation itself and QEMU's tools replaced."""
        iso = Path(temporary) / 'cd.iso'; iso.write_bytes(b'')
        with patch.object(setup_win98, 'check_iso', return_value=RECORD), patch.object(direct_setup, 'cli', return_value=cli), \
             patch.object(direct_setup, 'install', return_value=installed) as direct, patch.object(setup_win98, 'finish_folder') as finish, \
             patch.object(setup_win98, 'require_commands', side_effect=RuntimeError('QEMU setup')) as qemu, \
             contextlib.redirect_stdout(io.StringIO()):
            try:
                result = setup_win98.setup(iso, folder=Path(temporary) / 'c', work_root=Path(temporary) / 'w', product_key=KEY, user=True, **options)
            except RuntimeError as error:
                result = error
        return result, direct, finish, qemu

    def test_without_qemu_where_the_runner_is(self):
        with tempfile.TemporaryDirectory() as temporary:
            result, direct, finish, qemu = self.setup(temporary)
            self.assertEqual(result, 0)
            self.assertEqual(direct.call_args.args[3:], (KEY, RECORD))
            finish.assert_called_once(); qemu.assert_not_called()

    def test_qemu_when_asked_or_without_the_runner(self):
        for options in ({'qemu': True}, {'cli': None}):
            with tempfile.TemporaryDirectory() as temporary:
                result, direct, _, qemu = self.setup(temporary, **options)
                self.assertEqual(str(result), 'QEMU setup')
                direct.assert_not_called(); qemu.assert_called_once()

    def test_refused_key_is_exit_code_3_and_keeps_the_tree_before_the_key(self):
        with tempfile.TemporaryDirectory() as temporary:
            result, _, finish, _ = self.setup(temporary, installed=False)
            self.assertIsInstance(result, setup_win98.KeyRejected); finish.assert_not_called()
            # main(): the work folder of a refused key stays for the next run, an unfinished one of QEMU goes.
            work = Path(temporary) / 'w'; (work / 'direct-0/flat').mkdir(parents=True); (work / 'direct-0/seeded').touch(); (work / 'qemu-0').mkdir()
            iso = Path(temporary) / 'cd.iso'
            # main() changes PATH and the SIGTERM handler: neither may stay for the tests after this one.
            with patch.dict(os.environ), patch('signal.signal'), \
                 patch.object(setup_win98, 'setup', side_effect=setup_win98.KeyRejected('no')), patch.object(setup_win98.sys, 'stdin', io.StringIO(KEY + '\n')), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(setup_win98.main(['--user', '--iso', str(iso), '--target', temporary + '/c', '--work', str(work), '--key-stdin']), 3)
            self.assertTrue((work / 'direct-0/flat').is_dir()); self.assertFalse((work / 'qemu-0').exists())

    def test_linux_setup_passes_the_choice_on(self):
        with patch.object(setup_win98, 'main', return_value=0) as main:
            linux_setup.main(['iso', 'cd.iso', '--target', 'c']); self.assertNotIn('--qemu', main.call_args.args[0])
            linux_setup.main(['iso', 'cd.iso', '--target', 'c', '--qemu']); self.assertIn('--qemu', main.call_args.args[0])

    def test_times_of_the_cd_are_read_as_local_time(self):
        def record(name, lba, size, flags, date=(99, 4, 23, 22, 22, 0, 0)):
            body = struct.pack('<BIIII7BBBBHHB', 0, lba, 0, size, 0, *date, flags, 0, 0, 1, 0, len(name)) + name
            body += b'\0' * (len(name) % 2 == 0)
            return bytes([len(body) + 1]) + body
        with tempfile.TemporaryDirectory() as temporary:
            iso = Path(temporary) / 'cd.iso'
            image = bytearray(2048 * 21)
            image[16 * 2048] = 0; image[17 * 2048] = 1   # a boot record first, then the primary volume descriptor
            image[17 * 2048 + 156:17 * 2048 + 190] = record(b'\0', 18, 2048, 2)
            image[18 * 2048:18 * 2048 + 40] = record(b'WIN98', 19, 2048, 2).ljust(40, b'\0')
            folder = record(b'SUB', 20, 2048, 2) + record(b'SETUP.EXE;1', 20, 5, 0)
            image[19 * 2048:19 * 2048 + len(folder)] = folder
            iso.write_bytes(image)
            self.assertEqual(direct_setup.win98_times(iso), {'setup.exe': time.mktime((1999, 4, 23, 22, 22, 0, 0, 0, -1))})


    def test_runner_is_built_here_and_writes_a_hive(self):
        """neo98-cli on Linux x64 and on macOS; --write-hive needs no drive C:, so this runs without Windows."""
        import native_app
        if not (native_app.native_x64() or sys.platform == 'darwin'): self.skipTest('no neo98-cli on this platform')
        binary = native_app.ROOT / 'build/native-app/neo98-cli'
        if not binary.exists():
            (native_app.ROOT / 'build').mkdir(exist_ok=True)   # a checkout nothing was built in yet
            binary = native_app.build_fast('neo98_cli.cpp', 'neo98-cli')
        with tempfile.TemporaryDirectory() as temporary:
            hive = Path(temporary) / 'SYSTEM.DAT'
            subprocess.run([str(binary), '--write-hive', str(hive)], input='K 1 536f667477617265\nV 1 6e616d65 7800\n', text=True, capture_output=True, check=True)
            self.assertEqual(hive.read_bytes()[:4], b'CREG')
            self.assertIn(b'Software', hive.read_bytes())


if __name__ == '__main__':
    unittest.main()
