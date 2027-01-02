#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""from-memphix: a user of Memphix finds everything under the new name."""
import os
from pathlib import Path
import subprocess
import tempfile

SCRIPT = Path(__file__).resolve().parent / 'yesterdesk/from-memphix'


def record(kind, *texts, value=None, form=1):
    out = bytes([kind]) + b''.join(len(text).to_bytes(2, 'little') + text for text in texts)
    return out if value is None else out + form.to_bytes(4, 'little') + len(value).to_bytes(4, 'little') + value


def journal(name, mixed, folder, control):
    return b'NEO98REG1' + b''.join((
        record(1, b'HKEY_LOCAL_MACHINE\\Software\\' + mixed + b'\\Start Menu'),
        record(3, b'HKEY_CLASSES_ROOT\\.txt', mixed, value=mixed + b'.text.plain\0'),
        record(3, b'K', b'icon', value=b'"C:\\WINDOWS\\' + folder + b'\\0220E4F7.ICO,0"\0'),
        record(3, b'K', b'list', value=b'\x07\0C:\\WINDOWS\\' + folder + b'\\Memphix\0', form=3),  # other lengths stay
        record(3, b'K', b'dll', value=b'C:\\WINDOWS\\SYSTEM\\' + control + b'\0'),
        record(4, b'K', name), record(2, b'HKEY_CURRENT_USER\\' + name)))


with tempfile.TemporaryDirectory() as folder:
    home = Path(folder)
    old, new, link = home / '.memphix', home / '.yesterdesk', 'Windows98/WINDOWS/Start Menu/a.LNK'
    (old / link).parent.mkdir(parents=True)
    (old / 'Windows98/WINDOWS/MEMPHIX').mkdir()
    (old / 'Windows98/WINDOWS/MEMPHIX/1.ICO').touch()
    (old / link).write_bytes(b'\x18\0memphix-terminal.desktop\x18\0C:\\WINDOWS\\MEMPHIX\\1.ICO')
    before = journal(b'memphix', b'Memphix', b'MEMPHIX', b'MEMPHIXU.DLL')
    (old / 'Windows98.registry').write_bytes(before)
    (home / '.config/memphix').mkdir(parents=True)
    (home / '.config/memphix/fonts.conf').write_text('<dir>/h/.memphix/Windows98/WINDOWS/FONTS</dir>')
    (home / '.config/neo98').mkdir()
    (home / '.config/neo98/machine-path').write_text('/h/.memphix/Windows98')
    environment = {'HOME': folder, 'PATH': os.environ['PATH']}

    (old / 'Windows98.registry').write_bytes(before[:-3])  # damaged: nothing moves
    done = subprocess.run([SCRIPT], env=environment, capture_output=True, text=True)
    assert done.returncode and 'Nothing is lost' in done.stderr and old.is_dir() and not new.exists(), done
    (old / 'Windows98.registry').write_bytes(before)
    (old / 'Windows98.registry.memphix').unlink()
    for _ in range(2):  # the second time there is nothing to do
        subprocess.run([SCRIPT], env=environment, check=True)
        assert (new / 'Windows98.registry').read_bytes() == journal(b'yesterdesk', b'Yesterdesk', b'YDESK98', b'YDESKU.DLL')
    assert (new / 'Windows98.registry.memphix').read_bytes() == before and not old.exists()
    assert (new / link).read_bytes() == b'\x1b\0yesterdesk-terminal.desktop\x18\0C:\\WINDOWS\\YDESK98\\1.ICO' and (new / 'Windows98/WINDOWS/YDESK98/1.ICO').exists()
    assert '/h/.yesterdesk/' in (home / '.config/yesterdesk/fonts.conf').read_text()
    assert (home / '.config/neo98/machine-path').read_text() == '/h/.yesterdesk/Windows98'

    # Versions up to 367 wrote the name in another way.
    pointers, spelled = home / '.icons/YesterDesk', lambda name: journal(b'yesterdesk', name, b'YDESK98', b'YDESKU.DLL')
    (new / 'Windows98.registry').write_bytes(spelled(b'YesterDesk'))
    (pointers / 'cursors').mkdir(parents=True)
    for _ in range(2):
        subprocess.run([SCRIPT], env=environment, check=True)
        assert (new / 'Windows98.registry').read_bytes() == spelled(b'Yesterdesk') and not pointers.exists()
    assert (new / 'Windows98.registry.367').read_bytes() == spelled(b'YesterDesk')
print('from Memphix: ok')
