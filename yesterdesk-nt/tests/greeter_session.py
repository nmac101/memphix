#!/usr/bin/env python3
"""The session the logon screens start (greeter/ldm.c ldm_login_session): the
screen's own shell. Asked of
.local/bridge/xp-greeter (bridge-wm/build.sh), or $YESTERDESK_NT_XP_GREETER."""
import os
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
GREETER = os.environ.get('YESTERDESK_NT_XP_GREETER', str(ROOT / '.local/bridge/xp-greeter'))
INSTALLED = ['xp-shell', 'windows7-shell', 'reactos-shell', 'lightdm-xsession']


class LoginSession(unittest.TestCase):
    def session(self, saved, default):
        done = subprocess.run([GREETER, '--login-session', saved or '', default or '', *INSTALLED],
                              capture_output=True, text=True, check=True)
        return done.stdout.rstrip('\n') or None

    def test_same_shell(self):
        self.assertEqual(self.session('windows7-shell', 'windows7-shell'), 'windows7-shell')

    def test_other_shell(self):
        # XP and Windows 7 both installed: the Windows 7 logon screen starts Windows 7
        self.assertEqual(self.session('xp-shell', 'windows7-shell'), 'windows7-shell')
        self.assertEqual(self.session('windows7-shell', 'xp-shell'), 'xp-shell')
        self.assertEqual(self.session('xp-shell', 'reactos-shell'), 'reactos-shell')

    def test_not_kept(self):
        self.assertEqual(self.session(None, 'windows7-shell'), 'windows7-shell')
        self.assertEqual(self.session('lightdm-xsession', 'xp-shell'), 'xp-shell')
        self.assertEqual(self.session('default', 'xp-shell'), 'xp-shell')
        self.assertEqual(self.session('win2k-shell', 'reactos-shell'), 'reactos-shell')

    def test_no_default(self):
        self.assertEqual(self.session('xp-shell', None), 'xp-shell')
        self.assertIsNone(self.session(None, None))
        self.assertIsNone(self.session('gone-shell', None))


if __name__ == '__main__':
    if not os.access(GREETER, os.X_OK):
        sys.exit(f'{GREETER} is not built (bridge-wm/build.sh)')
    unittest.main()
