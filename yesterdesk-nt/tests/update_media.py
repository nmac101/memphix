#!/usr/bin/env python3
"""scripts/setup.sh stops before it changes anything when a version wants more
files from an ISO that is not there any more. On a made-up checkout; sudo always fails.

    tests/update_media.py"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class UpdateMedia(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.top = Path(temporary.name)
        self.checkout, self.home = self.top / 'checkout', self.top / 'home'
        for name in ('win7', 'win2k'):
            self.put(self.home / f'.config/yesterdesk-nt/{name}-session.json', '{}')
            path = f'w4w/internal/extract{name}/extract{name}.go'
            self.put(self.checkout / path, (ROOT / path).read_text())
        self.version = int(re.search(r'^const ExtractVersion = (\d+)$',
                                     (ROOT / 'w4w/internal/extractwin7/extractwin7.go').read_text(), re.M)[1])
        self.put(self.top / 'bin/sudo', '#!/bin/sh\necho "sudo $*"\nexit 1\n').chmod(0o755)
        self.env = {'HOME': str(self.home), 'PATH': f"{self.top}/bin:{os.environ['PATH']}", 'LANG': 'C.UTF-8',
                    'GIT_CONFIG_GLOBAL': '/dev/null', 'GIT_AUTHOR_NAME': 'a', 'GIT_AUTHOR_EMAIL': 'a@b',
                    'GIT_COMMITTER_NAME': 'a', 'GIT_COMMITTER_EMAIL': 'a@b'}
        self.put(self.checkout / '.gitignore', '.local/\n')
        self.git('init', '-q', '-b', 'master')
        (self.checkout / 'scripts').mkdir()
        shutil.copy2(ROOT / 'scripts/setup.sh', self.checkout / 'scripts/setup.sh')
        self.new = self.commit('new')

    def put(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def git(self, *args):
        return subprocess.run(['git', *args], cwd=self.checkout, env=self.env, check=True, capture_output=True,
                              text=True).stdout.strip()

    def commit(self, message):
        self.git('add', '-A')
        self.git('commit', '-q', '-m', message)
        return self.git('rev-parse', 'HEAD')

    def extracted(self, shell, version, iso=None):
        self.put(self.checkout / f'.local/assets-{shell}/manifest.json', '{}')
        self.put(self.checkout / f'.local/assets-{shell}/media.json', json.dumps({'extract_version': version}))
        if iso:
            self.put(self.checkout / f'.local/media/{shell}', f'{iso}\n')

    def run_setup(self, shell):
        done = subprocess.run(['bash', str(self.checkout / 'scripts/setup.sh'), '--shell', shell], timeout=60,
                              env=self.env, stdin=subprocess.DEVNULL, capture_output=True, text=True)
        return done.returncode, (done.stdout + done.stderr).strip()

    def test_terminal(self):
        self.extracted('win7', self.version - 1, self.top / 'gone.iso')
        code, said = self.run_setup('win7')
        self.assertEqual((code, said), (2, f'This version needs more files from the ISO (it was {self.top}/gone.iso): '
                                        'give it with --media. Nothing was changed.'))
        self.assertEqual(self.git('rev-parse', 'HEAD'), self.new)

    def test_goes_on(self):
        iso = self.put(self.top / 'here.iso', '')
        for shell, version, path in (('win7', self.version, None), ('win7', self.version - 1, iso), ('win2k', 49, None)):
            with self.subTest(shell=shell, version=version):
                shutil.rmtree(self.checkout / '.local/assets-win7', ignore_errors=True)
                self.extracted(shell, version, path)
                said = self.run_setup(shell)[1]
                self.assertNotIn('ISO', said)
                self.assertIn('=== Packages', said)
                self.assertEqual(self.git('rev-parse', 'HEAD'), self.new)


if __name__ == '__main__':
    unittest.main()
