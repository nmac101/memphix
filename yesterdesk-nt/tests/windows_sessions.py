#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""yesterdesk-nt: Setup comes once, and only then the desktop."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

with tempfile.TemporaryDirectory() as folder:
    top, home = Path(folder), Path(folder) / 'home'
    programs, config = top / 'bin', home / '.config/yesterdesk-nt'
    for path in (programs, config):
        path.mkdir(parents=True)
    for file in ('yesterdesk-nt/session/yesterdesk-nt', 'yesterdesk-9x/tools/yesterdesk/in-window'):
        shutil.copy(ROOT / file, programs)

    def program(path, text):
        path.write_text('#!/bin/sh\n' + text)
        path.chmod(0o755)

    def run(*words):
        environment = {'HOME': str(home), 'PATH': os.environ['PATH']}
        return subprocess.run([programs / 'yesterdesk-nt', *words], env=environment, capture_output=True, text=True, timeout=20)

    program(programs / 'setup-screen', 'echo "$1"\n')
    program(programs / 'yesterdesk-nt-session', 'echo desktop "$1"\n')
    done = run('xp')                                                                # Setup was left
    assert (done.returncode, done.stdout) == (1, 'Windows XP\n'), done
    program(programs / 'setup-screen', f'echo {{}} > {config}/session.json\n')
    done = run('xp')                                                                # Setup went well
    assert (done.returncode, done.stdout) == (0, 'desktop session.json\n'), done
    program(programs / 'setup-screen', 'echo asked again\n')
    assert run('xp').stdout == 'desktop session.json\n'
    # Another package brings its additions, once; one that fails does not keep the desktop away.
    (top / 'sources').mkdir()
    data = home / '.local/share/yesterdesk-nt/checkout/.local'
    data.mkdir(parents=True)
    for status, runs in ((3, 1), (0, 2), (0, 2)):
        program(programs / 'yesterdesk-nt-setup', f'echo "$*" >> {top}/updates; exit {status}\n')
        done = run('xp')
        assert (done.returncode, done.stdout, 'failed' in done.stderr) == (0, 'desktop session.json\n', status != 0), done
        assert (top / 'updates').read_text() == '--shell xp\n' * runs
    # In a window Shut Down leaves the computer on.
    if shutil.which('Xephyr') and os.environ.get('DISPLAY'):
        program(programs / 'yesterdesk-nt-session', f'echo "$DISPLAY"; cat {config}/"$1"\n')
        environment = {**os.environ, 'HOME': str(home)}
        for name in ('XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_STATE_HOME'):
            environment.pop(name, None)
        done = subprocess.run([programs / 'yesterdesk-nt', '--window=640x480', 'xp'], env=environment, capture_output=True, text=True, timeout=20)
        display, settings = done.stdout.split('\n', 1)
        assert display != os.environ['DISPLAY'] and json.loads(settings)['shutdown_command'] == ['true'], done
    # An installation that was stopped is taken away before the next; a finished one is not.
    made = home / '.local/share/yesterdesk-nt/checkout/.local/shells/win7'
    made.mkdir(parents=True)
    (made / 'half').touch()
    program(programs / 'yesterdesk-nt-setup', 'echo "=== $*"; exit 4\n')
    done = run('--install', 'win7', '/a b.iso')
    assert done.returncode == 4 and 'setup: --shell win7 --media /a b.iso\nsetup: ERROR: ' in done.stdout and not made.exists(), done
    made.mkdir()
    (made / 'win7-shell.json').touch()
    run('--install', 'win7', '/a b.iso')
    assert made.exists()
# What was installed as win4wine is found again under today's names.
with tempfile.TemporaryDirectory() as folder:
    programs, home = Path(folder) / 'bin', Path(folder) / 'home'
    old = home / '.local/share/win4wine/checkout/.local/shared'
    for path in (programs, home / '.config/win4wine', old / '.win4wine'):
        path.mkdir(parents=True)
    shutil.copy(ROOT / 'yesterdesk-nt/session/yesterdesk-nt', programs)
    (programs / 'yesterdesk-nt-session').write_text('#!/bin/sh\necho desktop "$1"\n')
    (programs / 'yesterdesk-nt-session').chmod(0o755)
    (home / '.config/win4wine/session.json').write_text(json.dumps({'prefix': str(old)}))
    (old / 'user.reg').write_bytes(b'[Software\\\\Win4Wine]\n"a"="\xe9 win4wine.isoimage"\n')
    (old / 'user.txt').write_text('win4wine')
    for _ in range(2):
        done = subprocess.run([programs / 'yesterdesk-nt', 'xp'], env={'HOME': str(home), 'PATH': os.environ['PATH']}, capture_output=True, text=True, timeout=20)
        assert (done.returncode, done.stdout) == (0, 'desktop session.json\n'), done
        prefix = Path(json.loads((home / '.config/yesterdesk-nt/session.json').read_text())['prefix'])
        assert prefix == home / '.local/share/yesterdesk-nt/checkout/.local/shared' and (prefix / '.yesterdesk-nt').is_dir()
        assert (prefix / 'user.reg').read_bytes() == b'[Software\\\\YesterDeskNt]\n"a"="\xe9 yesterdesk-nt.isoimage"\n'
        assert (prefix / 'user.txt').read_text() == 'win4wine' and old.samefile(prefix)  # only its own settings; the old path works
print('windows sessions: ok')
