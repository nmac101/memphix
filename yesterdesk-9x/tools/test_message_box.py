#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/yesterdesk/message-box: what becomes a message box of Windows, what the
answer means to the caller, and what is left to the real program."""
import os
import subprocess
import tempfile
from pathlib import Path

BOX = Path(__file__).resolve().parent / 'yesterdesk/message-box'
with tempfile.TemporaryDirectory() as folder:
    links, tools = Path(folder, 'links'), Path(folder, 'tools')
    links.mkdir(), tools.mkdir()
    for name in ('zenity', 'kdialog', 'xmessage'):
        (links / name).symlink_to(BOX)
        (tools / name).write_text('#!/bin/sh\necho "real $*"\nexit 42\n')
        (tools / name).chmod(0o755)
    (tools / 'gdbus').write_text('#!/bin/sh\nshift 10\nprintf "%s|" "$@" > "$ASKED"\n[ "$ANSWER" ] || exit 1\necho "(uint32 $ANSWER,)"\n')
    (tools / 'gdbus').chmod(0o755)
    asked = Path(folder, 'asked')

    def run(answer, *command):
        asked.write_text('')
        done = subprocess.run([links / command[0], *command[1:]], capture_output=True, text=True, env={
            'PATH': f'{links}:{tools}:/usr/bin:/bin', 'ASKED': str(asked), 'ANSWER': answer})
        return done.returncode, asked.read_text(), done.stdout

    code, box, _ = run('6', 'zenity', '--question', '--title=Save', '--text', r'<b>Keep</b> A &amp; "B"?\nNow', '--width=300')
    assert (code, box) == (0, r'"Save"|"Keep A & \"B\"?\nNow"|36|0|'), (code, box)
    assert run('7', 'zenity', '--question', '--text=x')[0] == 1
    assert run('1', 'zenity', '--error', '--no-markup', '--text=a <b>')[:2] == (0, '"Error"|"a <b>"|16|0|')
    assert run('2', 'kdialog', '--title', 'T', '--yesnocancel', 'é?', '--attach', '0x10')[:2] == (2, '"T"|"é?"|35|16|')
    assert run('1', 'xmessage', '-center', 'two', 'words')[:2] == (0, '"xmessage"|"two words"|0|0|')
    # Not a plain question, letters Windows lacks, or Windows does not answer.
    for command in (('zenity', '--list'), ('zenity', '--question', '--text=x', '--ok-label=Go'), ('zenity', '--info'),
                    ('zenity', '--text'), ('kdialog', '--menu', 'x'), ('xmessage', '-buttons', 'a', 'x'), ('kdialog', '--msgbox', '日本'), ('zenity', '--info', '--text=' + 'x' * 1001)):
        code, box, out = run('1', *command)
        assert (code, box) == (42, '') and out == f'real {" ".join(command[1:])}\n', (command, code, box, out)
    assert run('', 'zenity', '--info', '--text=x')[0] == 42
    assert run('0', 'zenity', '--info', '--text=x')[0] == 42
    (tools / 'zenity').unlink()
    if not any(os.access(f'{place}/zenity', os.X_OK) for place in ('/usr/bin', '/bin')):
        assert run('1', 'zenity', '--list')[0] == 127
print('MESSAGE BOX: PASS')
