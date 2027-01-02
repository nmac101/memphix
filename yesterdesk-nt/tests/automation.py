#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""yesterdesk-mcp in a running session: run it inside, on the session's display and
bus, with nobody else at the desktop. Notepad, a file dialog, a folder and a GTK
program are driven; a question is allowed, remembered
and refused, which holds for ten minutes: log on again before the next run.

  DISPLAY=:9 python3 tests/automation.py [PATH_OF_YESTERDESK_MCP]
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

MCP = sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'yesterdesk-shared/automation/yesterdesk-mcp'
GTK = '''
import gi; gi.require_version("Gtk", "3.0")
from gi.repository import Gtk
w = Gtk.Window(title="Test of GTK"); b = Gtk.Box(); w.add(b); e = Gtk.Entry(); b.add(e)
p = Gtk.Button(label="Press"); b.add(p); p.connect("clicked", lambda *_: p.set_label("Got " + e.get_text()))
w.show_all(); w.connect("destroy", Gtk.main_quit); Gtk.main()
'''


class Server:
    def __init__(self, **extra):
        self.program = subprocess.Popen([MCP], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=dict(os.environ, **extra))

    def call(self, name, /, fails=False, **arguments):
        self.program.stdin.write(json.dumps({'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call', 'params': {'name': name, 'arguments': arguments}}) + '\n')
        self.program.stdin.flush()
        result = json.loads(self.program.stdout.readline())['result']
        assert fails is None or bool(result.get('isError')) == fails, (name, arguments, result)
        return result['content'][0].get('text', 'picture')

    def stop(self):
        self.program.stdin.close()
        self.program.wait()


def x11(*what):
    return subprocess.run(['xdotool', *map(str, what)], stdout=subprocess.PIPE, text=True).stdout


def until(look, what, seconds=15):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        found = look()
        if found := re.search(what, found):
            return found.group()
        time.sleep(.3)
    raise AssertionError(f'never: {what}')


def question(server, x, answer):
    """Another computer asks; the button at X of the question's width answers."""
    x11('mousemove_relative', 3, 3)  # somebody is here; else nobody is asked
    got = []
    asked = threading.Thread(target=lambda: got.append(server.call('open_session', fails=None)))
    asked.start()
    window = until(lambda: x11('search', '--onlyvisible', '--name', '^Permission Request$'), r'\d+')
    time.sleep(.5)
    x11('key', 'Return')
    x11('key', 'space')
    time.sleep(1.2)
    assert asked.is_alive(), f'typing does not answer: {got}'
    size = dict(line.split('=') for line in x11('getwindowgeometry', '--shell', window).split())
    x11('mousemove', '--window', window, int(size['WIDTH']) // 2 + x, int(size['HEIGHT']) - 23, 'click', 1)
    asked.join(15)
    assert got and re.search(answer, got[0]), got


def main():
    far = {'SSH_CONNECTION': '192.0.2.9 50000 192.0.2.2 22'}
    other = Server(**far)
    assert 'open_session' in other.call('windows', fails=True)
    question(other, -40, '^ok')
    assert 'Progman' in other.call('windows')
    busy = Server()
    busy.call('open_session', fails=True)  # one at a time
    other.call('close_session')
    other.call('open_session')  # remembered
    other.call('close_session')
    other.stop()
    busy.stop()
    print('allowed, one at a time, remembered: ok')

    server = Server()
    call = server.call
    folder = Path(tempfile.mkdtemp(prefix='automation', dir=Path.home()))
    try:
        call('open_session')
        call('run', program='notepad')
        until(lambda: call('windows'), r'Notepad "')
        call('type_text', element='Notepad > Edit', text='café\nsecond')
        assert call('read_text', element='Notepad > Edit') == 'café\nsecond'
        menus = call('inspect', element='Notepad')
        file = re.search(r'menu "(.*?)"', menus)[1]
        save_as = re.findall(r'menu "(.*?)"', menus)[4]
        call('menu', window='Notepad', path=f'{file}|{save_as}')
        dialog = until(lambda: call('snapshot'), r'\[\w+\] #32770 (?s:.*?)\n\[')
        edit = re.search(r'\[(\w+)\] Edit ', dialog)[1]
        call('type_text', element=edit, text='H:\\' + folder.name + '\\saved.txt', enter=True)
        until(lambda: ' '.join(os.listdir(folder)), 'saved.txt')
        call('close', window='Notepad')
        print('Notepad, its menu and the file dialog: ok')

        call('run', program='H:\\' + folder.name)
        until(lambda: call('snapshot'), r'row 0 "saved')
        menu = call('icon', name=re.search(r'row 0 "(saved.*?)"', call('snapshot'))[1], window='CabinetWClass', action='menu')
        assert '#32768' in menu, menu
        call('key', keys='escape')
        call('close', window='CabinetWClass')
        print('a folder: ok')

        (folder / 'gtk.py').write_text(GTK)
        call('run', program=f'python3 {folder}/gtk.py', linux=True)
        gtk = until(lambda: call('windows'), r'L\d+(?=\] \w+ "Test of GTK")')
        frame = until(lambda: call('windows'), r'\w+(?=\] YesterdeskProxy "Test of GTK")')
        call('type_text', element=until(lambda: call('inspect', element=gtk), r'L\d+(?=\] text)'), text='hello')
        call('click', element='Test of GTK > Press')
        until(lambda: call('inspect', element=gtk), 'Got hello')
        call('close', window=frame)
        print('a GTK program: ok')

        assert call('screenshot') == 'picture'
        call('run', program='notepad')
        until(lambda: call('windows'), r'Notepad "')
        for refused in (('key', 'x'), ('click', 1), ('key', 'super+r')):
            x11(*refused)
        time.sleep(.5)
        assert call('read_text', element='Notepad > Edit') == '' and '#32770' not in call('windows')
        call('key', keys='escape')
        call('windows')  # its own Esc ends nothing
        time.sleep(2)
        x11('key', 'Escape')
        time.sleep(1)
        assert 'pressed Esc' in call('windows', fails=True)
        x11('key', 'x', 'alt+F4')  # the keyboard is the user's again
        time.sleep(1)
        x11('key', 'n')
        print('the lock, and Esc: ok')
    finally:
        server.stop()
        shutil.rmtree(folder)

    other = Server(**far)
    question(other, 40, 'did not allow')  # Esc took the permission back
    other.stop()
    print('refused: ok')
    print('automation: ok')


if __name__ == '__main__':
    main()
