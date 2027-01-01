#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""memphix-nt: Setup comes once, and only then the desktop."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent

with tempfile.TemporaryDirectory() as folder:
    top, home = Path(folder), Path(folder) / 'home'
    here, programs, config = top / 'usr/share/memphix', top / 'win4wine/bin', home / '.config/win4wine'
    bin_ = top / 'bin'
    for path in (here, programs, config, bin_):
        path.mkdir(parents=True)
    # Without an X display for its size.
    (here / 'memphix-nt').write_text((ROOT / 'tools/memphix/memphix-nt').read_text().replace(
        "if __name__ ==", "def screen(version):\n    subprocess.run(['xterm', version])\n\n\nif __name__ =="))
    (here / 'memphix-nt').chmod(0o755)

    def program(path, text):
        path.write_text('#!/bin/sh\n' + text)
        path.chmod(0o755)

    def run(*words):
        environment = {'HOME': str(home), 'PATH': f'{bin_}:{os.environ["PATH"]}'}
        return subprocess.run([here / 'memphix-nt', *words], env=environment, capture_output=True, text=True, timeout=20)

    program(bin_ / 'xterm', 'echo setup "$@" | sed "s/.* //"\n')
    program(programs / 'win4wine-session', 'echo desktop "$1"\n')
    done = run('xp')                                                                # Setup was left
    assert (done.returncode, done.stdout) == (1, 'xp\n'), done
    program(bin_ / 'xterm', f'echo {{}} > {config}/session.json\n')
    done = run('xp')                                                                # Setup went well
    assert (done.returncode, done.stdout) == (0, 'desktop session.json\n'), done
    program(bin_ / 'xterm', 'echo asked again\n')
    assert run('xp').stdout == 'desktop session.json\n'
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
print('windows sessions: ok')
