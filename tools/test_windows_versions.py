#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""memphix-versions: what it leaves in ~/.dmrc, and that no session keeps its user out."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent

with tempfile.TemporaryDirectory() as folder:
    top, home = Path(folder), Path(folder) / 'home'
    here, programs, config = top / 'usr/share/memphix', top / 'win4wine/bin', home / '.config/win4wine'
    for path in (here, programs, config):
        path.mkdir(parents=True)
    shutil.copy(ROOT / 'tools/memphix/memphix-versions', here)

    def program(path, text):
        path.write_text('#!/bin/sh\n' + text)
        path.chmod(0o755)

    def run(*words):
        environment = {'HOME': str(home), 'PATH': os.environ['PATH']}
        return subprocess.run([here / 'memphix-versions', *words], env=environment, capture_output=True, text=True, timeout=20)

    program(here / 'memphix-session', 'echo Windows 98 "$@" $MEMPHIX_OFFER\n')
    dmrc = home / '.dmrc'
    dmrc.write_text('[Desktop]\nLanguage=de_DE.utf8\nSession=xfce\n')
    assert run('--use', 'xp').returncode and 'Session=xfce' in dmrc.read_text()      # not installed
    assert run('--session', 'xp').stdout == 'Windows 98 --login xp\n'
    (config / 'session.json').write_text('{}')
    assert not run('--use', 'xp').returncode
    assert dmrc.read_text().split() == ['[Desktop]', 'Language=de_DE.utf8', 'Session=memphix-xp']
    program(programs / 'win4wine-session', 'echo "$1"\n')                             # logged off
    done = run('--session', 'xp')
    assert (done.returncode, done.stdout) == (0, 'session.json\n') and 'memphix-xp' in dmrc.read_text()
    program(programs / 'win4wine-session', 'exit 3\n')                                # cannot start
    assert run('--session', 'xp').returncode == 3 and 'Session=memphix\n' in dmrc.read_text()
    # An installation that was stopped is taken away before the next; a finished one is not.
    made = home / '.local/share/win4wine/checkout/.local/shells/win7'
    made.mkdir(parents=True)
    (made / 'half').touch()
    program(programs / 'win4wine-setup', 'echo "$@"; exit 4\n')
    done = run('--install', 'win7', '/a b.iso')
    assert (done.returncode, done.stdout) == (4, '--shell win7 --media /a b.iso\n') and not made.exists(), done
    made.mkdir()
    (made / 'win7-shell.json').touch()
    run('--install', 'win7', '/a b.iso')
    assert made.exists()
print('windows versions: ok')
