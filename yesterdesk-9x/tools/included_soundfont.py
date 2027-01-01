#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The free SoundFont of Machine > MIDI instruments > Included SoundFont.

    python3 tools/included_soundfont.py         build/soundfonts/TimGM6mb.sf2, for the host of this checkout

TimGM6mb by Tim Brechbill (GPL version 2, LICENSES/TimGM6mb.txt) comes from the
source archive of its Debian package, or from a mirror of that. The packages
carry it as a file of its own (install); the host finds it with
HostSoundFont::Included (tools/host_soundfont.cpp).
"""
import hashlib
import http.client
import os
from pathlib import Path
import shutil
import sys
import tarfile
import time
import urllib.request

ROOT = Path(__file__).resolve().parents[1]

NAME = 'TimGM6mb.sf2'
PIN = {
    'url': 'https://deb.debian.org/debian/pool/main/t/timgm6mb-soundfont/timgm6mb-soundfont_1.3.orig.tar.gz',
    'sha256': 'af8f3a00e416dfb262bcaa904a1c84df04a51b72bbc1313aed012bc754bdf99b',
    'member': 'timgm6mb-soundfont_1.3/' + NAME,
    'file_sha256': 'c5378b62028c920cb11e4803327983fee2f2cdff5dc89c708e39da417e51c854',
}
# Where the same archive is when that server does not answer.
MIRRORS = {'https://deb.debian.org/debian/pool/main/': (
    'https://archive.ubuntu.com/ubuntu/pool/universe/',
    'https://snapshot.debian.org/archive/debian/20240101T000000Z/pool/main/')}
OUT = ROOT / 'build/soundfonts' / NAME


def sources(url):
    """The address of an archive and those of its mirrors."""
    return [url] + [mirror + url[len(own):] for own, mirrors in MIRRORS.items() if url.startswith(own)
                    for mirror in mirrors]


def download(url, path, rounds=3, pause=10):
    """One archive from its own server or a mirror; a server that is down for a moment gets another try."""
    for attempt in range(rounds):
        for source in sources(url):
            try:
                with urllib.request.urlopen(source, timeout=60) as response, path.open('wb') as out:
                    shutil.copyfileobj(response, out)
                    size = response.headers.get('Content-Length')
                    if size and out.tell() != int(size):
                        raise OSError(f'{out.tell()} of {size} bytes')
                return source
            except (OSError, http.client.HTTPException) as error:
                print(f'{source}: {error}', flush=True)
        if attempt + 1 < rounds:
            time.sleep(pause)
    raise RuntimeError(f'{url} cannot be downloaded, nor from a mirror')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def fetch(out=OUT):
    """The pinned file, downloaded once and checked every time."""
    if out.is_file() and digest(out.read_bytes()) == PIN['file_sha256']:
        return out
    out.parent.mkdir(parents=True, exist_ok=True)
    archive = out.with_name(f'{out.name}.{os.getpid()}.tar.gz')
    try:
        print(f'Downloading {NAME}', flush=True)
        download(PIN['url'], archive)
        if digest(archive.read_bytes()) != PIN['sha256']:
            raise RuntimeError(f'{NAME}: the archive does not match its pin')
        with tarfile.open(archive) as stream:
            data = stream.extractfile(PIN['member']).read()
    finally:
        archive.unlink(missing_ok=True)
    if digest(data) != PIN['file_sha256']:
        raise RuntimeError(f'{NAME}: the file does not match its pin')
    temporary = out.with_name(f'{out.name}.{os.getpid()}')
    temporary.write_bytes(data)
    temporary.replace(out)
    return out


def install(folder):
    """Copy it into `folder`/soundfonts of a package. Without a network a package of one's own leaves the menu item out."""
    try:
        source = fetch()
    except (OSError, RuntimeError) as error:
        print(f'warning: no included SoundFont: {error}', file=sys.stderr)
        return
    target = Path(folder) / 'soundfonts' / NAME
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(source.read_bytes())


if __name__ == '__main__':
    print(fetch())
