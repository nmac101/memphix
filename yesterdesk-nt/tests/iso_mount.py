#!/usr/bin/env python3
"""iso-mount (session/iso-mount.c) with a stand-in for udisksctl and made-up
/sys/block and /proc/self/mounts, and the real disc-data beside it. No Wine, no UDisks2, no loop devices. Build
first: bridge-wm/build.sh.

    tests/iso_mount.py
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ISO_MOUNT = ROOT / '.local/bridge/iso-mount'

# udisksctl: notes its arguments and answers as the file COMMAND.ctl says
# ("STATUS" on the first line, then the text), else with success. A mount adds
# /dev/loop3 to the file "mounts", of the type in "type"; a loop device is in
# "sys" while it is there.
FAKE = r'''#!/usr/bin/env python3
import os, shutil, sys
d = os.path.dirname(os.path.abspath(sys.argv[0]))
command = sys.argv[1]
with open(d + '/calls', 'a') as f:
    f.write(' '.join(sys.argv[1:]) + ' LC_ALL=' + os.environ.get('LC_ALL', '') + '\n')
if os.path.exists(f'{d}/{command}.ctl'):
    status, _, text = open(f'{d}/{command}.ctl').read().partition('\n')
    print(text, end='', file=sys.stderr if int(status) else sys.stdout)
    sys.exit(int(status))
if command == 'loop-setup':
    os.makedirs(d + '/sys/loop3/loop')
    with open(d + '/sys/loop3/loop/backing_file', 'w') as f:
        f.write(sys.argv[-1] + '\n')
    with open(sys.argv[-1], 'rb') as f, open(d + '/attached', 'wb') as out:
        out.write(f.read())
    print(f'Mapped file {sys.argv[-1]} as /dev/loop3.')
if command == 'loop-delete':
    shutil.rmtree(d + '/sys/loop3', ignore_errors=True)
if command == 'unmount':
    lines = [line for line in open(d + '/mounts') if not line.startswith(sys.argv[-1] + ' ')]
    open(d + '/mounts', 'w').writelines(lines)
if command == 'mount':
    kind = open(d + '/type').read() if os.path.exists(d + '/type') else 'vfat' if '-t' in sys.argv else 'iso9660'
    with open(d + '/mounts', 'a') as f:
        f.write(f'/dev/loop3 /media/me/OFFICE\\04010 {kind} ro 0 0\n')
'''

# A CD with the mark of its volume descriptor in the 17th sector.
DISC = b''.join((b'\1CD001' if i == 16 else bytes([i])).ljust(2048, bytes([i])) for i in range(20))


class Mount(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        (self.root / 'udisksctl').write_text(FAKE)
        (self.root / 'udisksctl').chmod(0o755)
        (self.root / 'mounts').write_text('/dev/sda3 / ext4 rw 0 0\n')
        # A name with what a shell would read.
        self.image = self.root / 'Office "XP" $(x).iso'
        self.image.write_bytes(DISC)
        old_path = os.environ['PATH']
        old_runtime = os.environ.get('XDG_RUNTIME_DIR')
        os.environ['PATH'] = f'{self.root}:{old_path}'
        os.environ['XDG_RUNTIME_DIR'] = str(self.root)
        self.addCleanup(os.environ.__setitem__, 'PATH', old_path)
        if old_runtime is not None:
            self.addCleanup(os.environ.__setitem__, 'XDG_RUNTIME_DIR', old_runtime)
        self.env = dict(os.environ, YESTERDESK_NT_SYS_BLOCK=str(self.root / 'sys'), YESTERDESK_NT_MOUNTS=str(self.root / 'mounts'),
                        XDG_CACHE_HOME=str(self.root / 'cache'))

    def calls(self):
        path = self.root / 'calls'
        return [line.split()[0] for line in path.read_text().splitlines()] if path.exists() else []

    def result(self, image=None):
        self.env['PATH'] = os.environ['PATH']
        subprocess.run([str(ISO_MOUNT), str(image or self.image), str(self.root / 'result')], env=self.env,
                       check=True, stderr=subprocess.DEVNULL)
        return (self.root / 'result').read_text().split('\n')

    def answer(self, command, status, text):
        (self.root / f'{command}.ctl').write_text(f'{status}\n{text}')

    def loop(self, number, backing):
        directory = self.root / f'sys/loop{number}/loop'
        directory.mkdir(parents=True)
        (directory / 'backing_file').write_text(f'{backing}\n')

    def test_mount(self):
        self.assertEqual(self.result(), ['ok', '/dev/loop3', '/media/me/OFFICE 10', 'new', 'cd', ''])
        self.assertEqual(self.calls(), ['loop-setup', 'mount'])
        first = (self.root / 'calls').read_text().splitlines()[0]
        self.assertEqual(first, f'loop-setup --no-user-interaction -r --no-partition-scan -o 0 -s {len(DISC)} -f {self.image} '
                                'LC_ALL=C.UTF-8')

    def raw(self, mode=1):
        """DISC in sectors of 2352 bytes, as a CUE sheet has them, and a track of music."""
        header = 24 if mode == 2 else 16
        data = b''.join((bytes(15) + bytes([mode])).ljust(header, b'h') + DISC[i:i + 2048] + bytes(2352 - 2048 - header)
                        for i in range(0, len(DISC), 2048))
        (self.root / 'game.bin').write_bytes(data + b'music' * 2352)
        sheet = self.root / 'game.cue'
        sheet.write_text(f'FILE "game.bin" BINARY\n  TRACK 01 MODE{mode}/2352\n    INDEX 01 00:00:00\n'
                         '  TRACK 02 AUDIO\n    INDEX 01 00:00:20\n')
        return sheet

    def test_raw_sectors(self):
        for mode in 1, 2:
            self.assertEqual(self.result(self.raw(mode)), ['ok', '/dev/loop3', '/media/me/OFFICE 10', 'new', 'cd', ''])
            self.assertEqual((self.root / 'attached').read_bytes(), DISC)
            # The loop device has the copy, and nobody else.
            self.assertEqual(list((self.root / 'cache/yesterdesk-nt').iterdir()), [])
            self.assertEqual(self.result(self.root / 'game.cue')[3], 'old')
            self.result_of('--eject', 'cd')

    def result_of(self, option, kind):
        subprocess.run([str(ISO_MOUNT), option, str(self.root / 'result'), kind], env=self.env, check=True, stderr=subprocess.DEVNULL)
        return (self.root / 'result').read_text().split('\n')

    def test_floppy(self):
        floppy = self.root / 'boot.img'
        floppy.write_bytes(bytes(1474560))
        self.assertEqual(self.result(floppy), ['ok', '/dev/loop3', '/media/me/OFFICE 10', 'new', 'floppy', ''])
        calls = (self.root / 'calls').read_text().splitlines()
        self.assertIn(f'loop-setup --no-user-interaction --no-partition-scan -f {floppy} ', calls[0])
        self.assertIn('mount --no-user-interaction -b /dev/loop3 -t vfat ', calls[1])
        self.assertEqual(self.result_of('--eject', 'floppy'), ['ok', ''])
        self.assertEqual(self.calls()[2:], ['unmount', 'loop-delete'])
        # By what is in it: the same name with a CD.
        floppy.write_bytes(DISC)
        self.assertEqual(self.result(floppy)[4], 'cd')
        floppy = self.root / 'no.img'
        floppy.write_bytes(bytes(1000))
        self.assertEqual(self.result(floppy), ['error', 'This is not the image of a CD or a floppy.', ''])

    def test_new_takes_the_place_of_the_last(self):
        self.result()
        other = self.root / 'other.iso'
        other.write_bytes(DISC)
        self.assertEqual(self.result(other)[3], 'new')
        self.assertEqual(self.calls(), ['loop-setup', 'mount', 'unmount', 'loop-delete', 'loop-setup', 'mount'])
        # One that is no disc does not.
        other = self.root / 'other.cue'
        other.write_text('nothing')
        self.assertEqual(self.result(other), ['error', 'the CUE sheet has no track.', ''])
        self.answer('unmount', 1, 'target is busy\n')
        self.assertEqual(self.result(), ['error', 'A program is still using the disk in the drive.', ''])

    def test_symlink(self):
        link = self.root / 'link.iso'
        link.symlink_to(self.image)
        self.loop(3, self.image)
        (self.root / 'mounts').write_text('/dev/loop3 /media/me/DISC iso9660 ro 0 0\n')
        self.assertEqual(self.result(link), ['ok', '/dev/loop3', '/media/me/DISC', 'old', 'cd', ''])
        self.assertEqual(self.calls(), [])

    def test_attached_but_not_mounted(self):
        self.loop(10, '/somewhere/else.iso')
        self.loop(3, self.image)
        self.assertEqual(self.result(), ['ok', '/dev/loop3', '/media/me/OFFICE 10', 'new', 'cd', ''])
        self.assertEqual(self.calls(), ['mount'])

    def test_not_a_disc(self):
        self.answer('mount', 1, 'Error mounting /dev/loop3: GDBus.Error:org.freedesktop.UDisks2.Error.Failed: '
                                'Object /org/freedesktop/UDisks2/block_devices/loop3 is not a mountable filesystem.\n')
        self.assertEqual(self.result(), ['error', 'It is not a disc image (ISO 9660 or UDF).', ''])
        self.assertEqual(self.calls(), ['loop-setup'] + ['mount'] * 5 + ['loop-delete'])

    def test_another_file_system(self):
        (self.root / 'type').write_text('ext4')
        self.assertEqual(self.result(), ['error', 'It is not a disc image (ISO 9660 or UDF).', ''])
        self.assertEqual(self.calls(), ['loop-setup', 'mount', 'unmount', 'loop-delete'])

    def test_refused(self):
        self.answer('loop-setup', 1, 'Error setting up loop device for x: GDBus.Error:'
                                     'org.freedesktop.UDisks2.Error.NotAuthorizedCanObtain: Not authorized\n')
        self.assertEqual(self.result(), ['error', 'Error setting up loop device for x: Not authorized', ''])
        self.assertEqual(self.calls(), ['loop-setup'])

    def test_mount_fails(self):
        self.answer('mount', 1, 'wrong fs type\n')
        self.assertEqual(self.result(), ['error', 'wrong fs type', ''])
        self.assertEqual(self.calls(), ['loop-setup', 'mount', 'loop-delete'])

    def test_missing(self):
        self.assertEqual(self.result(self.root / 'gone.iso'), ['error', 'No such file or directory.', ''])
        self.assertEqual(self.result(self.root), ['error', 'It is not a file.', ''])
        self.assertEqual(self.calls(), [])

    def test_no_udisks(self):
        os.environ['PATH'] = str(self.root / 'empty')
        self.assertEqual(self.result()[1], 'UDisks2 is not installed (the Debian package udisks2).')


if __name__ == '__main__':
    unittest.main()
