#!/usr/bin/env python3
"""disc-data and disc-audio (yesterdesk-shared/disc) with made-up CDs: the tracks, playing,
the position, the sound itself, and the .cda files of a CD with music. Mountmgr's end of the
socket is this test, and the sound server a library that writes the sound to a file at the
speed of a real one. No Wine, no loop devices. Build first: bridge-wm/build.sh.

    tests/disc_audio.py
"""
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
BRIDGE = ROOT / '.local/bridge'
RAW = 2352
TOC, SEEK, STOP, PAUSE, RESUME, GET_VOLUME, PLAY, SET_VOLUME, READ_Q, RAW_READ, GEOMETRY = \
    0x24000, 0x24004, 0x24008, 0x2400c, 0x24010, 0x24014, 0x24018, 0x24028, 0x2402c, 0x2403e, 0x2404c
PLAYING, PAUSED, COMPLETE, IDLE = 0x11, 0x12, 0x13, 0x15
REFUSED = 0xc0000010   # STATUS_INVALID_DEVICE_REQUEST

# The part of libpulse-simple that is used: a server with room for 20 sectors.
SERVER = r'''
#include <pulse/simple.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
struct pa_simple { FILE *file; double start, sent; };
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
pa_simple *pa_simple_new(const char *a, const char *b, pa_stream_direction_t c, const char *d, const char *e,
                         const pa_sample_spec *f, const pa_channel_map *g, const pa_buffer_attr *h, int *i)
{
    pa_simple *s = calloc(1, sizeof(*s));
    s->file = fopen(getenv("SOUND"), "ab");
    s->start = now();
    return s;
}
int pa_simple_write(pa_simple *s, const void *data, size_t size, int *e)
{
    double wait;
    fwrite(data, 1, size, s->file); fflush(s->file);
    s->sent += size / 176400.0;
    if ((wait = s->start + s->sent - 20 / 75.0 - now()) > 0)
        nanosleep(&(struct timespec){ 0, (long)(wait * 1e9) }, NULL);
    return 0;
}
pa_usec_t pa_simple_get_latency(pa_simple *s, int *e)
{
    double left = s->start + s->sent - now();
    return left > 0 ? (pa_usec_t)(left * 1e6) : 0;
}
int pa_simple_flush(pa_simple *s, int *e) { return 0; }
void pa_simple_free(pa_simple *s) { fclose(s->file); free(s); }
'''


def music(track, sectors):
    """Sound that tells the track and the place in it."""
    return b''.join(struct.pack('<hh', track * 1000, i % 30000) for i in range(sectors * 588))


DATA = b''.join((b'\1CD001' if i == 16 else bytes([i])).ljust(2048, bytes([i])) for i in range(40))


class DiscAudio(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.root = Path(cls.temporary.name)
        (cls.root / 'server.c').write_text(SERVER)
        (cls.root / 'versions').write_text('PULSE_0 { global: *; };')
        subprocess.run(['gcc', '-shared', '-fPIC', f'-Wl,--version-script={cls.root}/versions', '-o', cls.root / 'libpulse-simple.so.0', cls.root / 'server.c'], check=True)

    def setUp(self):
        self.sound = self.root / f'{self.id()}.pcm'
        (self.root / 'sys/loop3/loop').mkdir(parents=True, exist_ok=True)

    # The images: a track of data or not, then two of music, 100 and 60 sectors with a gap of 150 or 30 before each.

    def cue(self, data):
        raw = b''.join((bytes(15) + b'\1').ljust(16) + DATA[i:i + 2048] + bytes(288) for i in range(0, len(DATA), 2048)) if data else b''
        (self.root / 'disc.bin').write_bytes(raw + music(2, 100) + bytes(30 * RAW) + music(3, 60))
        at = len(raw) // RAW
        sheet, number = 'FILE "disc.bin" BINARY\n', 1
        if data:
            sheet, number = sheet + '  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n', 2
        sheet += f'  TRACK {number:02} AUDIO\n' + ('    PREGAP 00:02:00\n' if data else '') + f'    INDEX 01 00:00:{at:02}\n'
        first, second = at + 100, at + 130
        sheet += f'  TRACK {number + 1:02} AUDIO\n    INDEX 00 00:{first // 75:02}:{first % 75:02}\n' \
                 f'    INDEX 01 00:{second // 75:02}:{second % 75:02}\n'
        (self.root / 'disc.cue').write_text(sheet)
        return self.root / 'disc.cue', 30

    def nrg(self, data):
        """Track at once: Nero leaves out the gaps, of 150 sectors each."""
        parts = ([(0, DATA)] if data else []) + [(7, music(2, 100)), (7, music(3, 60))]
        body = table = b''
        for mode, part in parts:
            table += struct.pack('>IIIII', len(body), len(part), mode, 0, 0)
            body += part
        footer = b'NERO' + struct.pack('>I', len(body))
        (self.root / 'disc.nrg').write_bytes(body + b'ETNF' + struct.pack('>I', len(table)) + table + b'END!' + bytes(4) + footer)
        return self.root / 'disc.nrg', 150

    def start(self, image):
        backing = '/home/me/copy.data'
        (self.root / 'sys/loop3/loop/backing_file').write_text(backing + ' (deleted)\n')
        (self.root / 'yesterdesk-nt-cd').write_text(f'/dev/loop3\n{backing}\n{image}')
        self.socket, other = socket.socketpair()
        self.addCleanup(self.socket.close)
        env = dict(os.environ, LD_LIBRARY_PATH=str(self.root), XDG_RUNTIME_DIR=str(self.root), SOUND=str(self.sound),
                   YESTERDESK_NT_SYS_BLOCK=str(self.root / 'sys'))
        with other:
            subprocess.run([BRIDGE / 'disc-audio', '/dev/loop3'], stdin=other, env=env, check=True, timeout=10)

    def ask(self, code, data=b'', room=0):
        self.socket.sendall(struct.pack('III', code, len(data), room) + data)
        status, size = struct.unpack('II', self.socket.recv(8, socket.MSG_WAITALL))
        answer = self.socket.recv(size, socket.MSG_WAITALL) if size else b''
        return status, answer

    def order(self, code, data=b''):
        self.assertEqual(self.ask(code, data), (0, b''))

    def where(self):
        """State, track, sector of the disc and sector of the track."""
        status, q = self.ask(READ_Q, b'\1\0', 16)
        self.assertEqual(status, 0)
        lba = lambda msf: (msf[1] * 60 + msf[2]) * 75 + msf[3]
        return q[1], q[6], lba(q[8:12]) - 150, lba(q[12:16])

    def msf(self, *sectors):
        return b''.join(bytes(((s + 150) // 4500, (s + 150) // 75 % 60, (s + 150) % 75)) for s in sectors)

    def check(self, make, data):
        image, gap = make(data)
        self.start(image)
        first = 1 + data
        one = 40 + 150 if data else 0
        two = one + 100 + gap
        end = two + 60
        # The tracks
        status, toc = self.ask(TOC, room=804)
        self.assertEqual((status, toc[:4]), (0, bytes((0, len(toc) - 2, 1, first + 1))))
        entries = {toc[i + 2]: (toc[i + 1], toc[i + 5:i + 8]) for i in range(4, len(toc), 8)}
        expected = {first: (0x10, self.msf(one)), first + 1: (0x10, self.msf(two)), 0xaa: (0x10, self.msf(end))}
        if data:
            expected[1] = (0x14, self.msf(0))
        self.assertEqual(entries, expected)
        status, geometry = self.ask(GEOMETRY, room=24)
        self.assertEqual((status, struct.unpack('6I', geometry)[1:]), (0, (0, 11, 64, 32, 2048)))
        # Sectors of music
        self.assertEqual(self.ask(RAW_READ, struct.pack('QII', (one + 3) * 2048, 2, 2), 2 * RAW),
                         (0, music(2, 100)[3 * RAW:5 * RAW]))
        # From the middle of the first track of music to the 30th sector of the second
        self.assertEqual(self.where()[0], IDLE)
        self.order(PLAY, self.msf(one + 50, two + 30))
        time.sleep(0.4)
        state, track, at, inside = self.where()
        self.assertEqual((state, track, inside), (PLAYING, first, at - one))
        self.assertTrue(one + 70 <= at <= one + 85, at - one)
        # Pause, and on
        self.order(PAUSE)
        at = self.where()
        self.assertEqual(at[0], PAUSED)
        time.sleep(0.3)
        self.assertEqual(self.where(), at)
        before = self.sound.stat().st_size
        self.order(RESUME)
        time.sleep((two + 30 - at[2]) / 75 + 0.3)
        self.assertEqual(self.where(), (COMPLETE, first + 1, two + 30, 30))
        whole = music(2, 100) + bytes(gap * RAW) + music(3, 60)
        played = self.sound.read_bytes()
        self.assertEqual(played[:before], whole[50 * RAW:50 * RAW + before])
        self.assertEqual(played[before:], whole[(at[2] - one) * RAW:(two + 30 - one) * RAW])
        # Half as loud on the left, then seek and stop
        self.order(SET_VOLUME, bytes((51, 255, 255, 255)))
        self.assertEqual(self.ask(GET_VOLUME, room=4), (0, bytes((51, 255, 255, 255))))
        self.order(PLAY, self.msf(two, end))
        time.sleep(0.2)
        self.assertEqual(self.sound.read_bytes()[len(played):][:8], struct.pack('<hhhh', 600, 0, 600, 1))
        self.order(SEEK, self.msf(one + 7))
        self.assertEqual(self.where(), (IDLE, first, one + 7, 7))
        self.order(STOP)
        self.assertEqual(self.ask(RESUME)[0], REFUSED)
        self.assertEqual(self.ask(PLAY, self.msf(end, end + 10))[0], REFUSED)
        if data:
            self.assertEqual(self.ask(PLAY, self.msf(0, 10))[0], REFUSED)
        # An eject
        self.order(PLAY, self.msf(one, end))
        self.socket.close()
        time.sleep(0.3)
        size = self.sound.stat().st_size
        time.sleep(0.3)
        self.assertEqual(self.sound.stat().st_size, size)

    def test_cue(self):
        self.check(self.cue, True)

    def test_cue_music_only(self):
        self.check(self.cue, False)

    def test_nrg(self):
        self.check(self.nrg, True)

    def test_nrg_music_only(self):
        self.check(self.nrg, False)

    def test_files_of_a_cd_with_music(self):
        """As Linux reads them, with the names of Joliet."""
        copy = self.root / 'copy.iso'
        out = subprocess.run([BRIDGE / 'disc-data', self.cue(False)[0], copy], check=True, capture_output=True, text=True).stdout
        disc = copy.read_bytes()
        self.assertEqual(out, f'cd\n{copy}\n0\n{len(disc)}\n')
        second = disc[17 * 2048:18 * 2048]
        self.assertEqual((second[:7], second[40:72].decode('utf-16-be').strip(), second[88:91]), (b'\2CD001\1', 'Audio CD', b'%/E'))
        self.assertEqual(struct.unpack('<I', second[80:84])[0] * 2048, len(disc))
        at, size = struct.unpack('<I4xI', second[158:170])
        at *= 2048
        files, last = {}, at + size
        while at < last and disc[at]:
            record = disc[at:at + disc[at]]
            if record[32] > 1:
                place, length = struct.unpack('<I4xI', record[2:14])
                files[record[33:33 + record[32]].decode('utf-16-be')] = disc[place * 2048:place * 2048 + length]
            at += disc[at]
        self.assertEqual(list(files), ['Track01.cda;1', 'Track02.cda;1'])
        for number, start, length in (1, 0, 100), (2, 130, 60):
            file = files[f'Track{number:02}.cda;1']
            self.assertEqual(file[:24], b'RIFF\x24\0\0\0CDDAfmt \x18\0\0\0\1\0' + bytes((number, 0)))
            self.assertEqual(struct.unpack('<II', file[28:36]), (start, length))
            self.assertEqual(file[36:40], self.msf(start)[::-1] + b'\0')
            self.assertEqual(len(file), 44)

    def test_no_image(self):
        (self.root / 'yesterdesk-nt-cd').unlink(missing_ok=True)
        (self.root / 'sys/loop3/loop/backing_file').write_text('/nowhere.iso\n')
        env = dict(os.environ, LD_LIBRARY_PATH=str(self.root), XDG_RUNTIME_DIR=str(self.root), YESTERDESK_NT_SYS_BLOCK=str(self.root / 'sys'))
        self.assertEqual(subprocess.run([BRIDGE / 'disc-audio', '/dev/loop3'], env=env, stderr=subprocess.DEVNULL).returncode, 1)


if __name__ == '__main__':
    unittest.main()
