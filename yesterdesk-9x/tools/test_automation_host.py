#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/yesterdesk/yesterdesk-mcp in a session of its own: Notepad, a list box page
and a GTK program are driven; the pointer only shows where.

  python3 tools/test_automation_host.py FOLDER_WITH_WINDOWS98
"""
import base64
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

from png_reader import read_png

ROOT = Path(__file__).resolve().parents[1]
GTK = '''
import gi; gi.require_version("Gtk", "3.0")
from gi.repository import Gtk
w = Gtk.Window(title="Test of GTK"); b = Gtk.Box(); w.add(b); e = Gtk.Entry(); b.add(e)
p = Gtk.Button(label="Press"); b.add(p); p.connect("clicked", lambda *_: p.set_label("Got " + e.get_text()))
l = Gtk.ListBox(); b.add(l); [l.add(Gtk.Label(label=t)) for t in ("first", "second")]
l.connect("row-selected", lambda _, r: r and w.set_title("Test of GTK row %d" % r.get_index()))
c = Gtk.ComboBoxText(); b.add(c); [c.append_text(t) for t in ("one", "two", "three")]; c.connect("changed", lambda _: w.set_title("Test of GTK took " + c.get_active_text()))
m = Gtk.MenuBar(); f = Gtk.MenuItem(label="Tools"); m.add(f); s = Gtk.Menu(); f.set_submenu(s); i = Gtk.MenuItem(label="Do it"); s.add(i); b.add(m)
i.connect("activate", lambda _: w.set_title("Test of GTK did it"))
w.show_all(); w.connect("destroy", Gtk.main_quit); Gtk.main()
'''


def session_env(session, env):
    # The bus is that of the session, which starts its own.
    for each in Path('/proc').glob('[0-9]*'):
        try:
            if (each / 'comm').read_text() == 'neo98-host\n':
                own = dict(line.split('=', 1) for line in (each / 'environ').read_text(errors='replace').split('\0') if '=' in line)
                if own.get('DISPLAY') == env['DISPLAY']:
                    return dict(env, DBUS_SESSION_BUS_ADDRESS=own['DBUS_SESSION_BUS_ADDRESS'])
        except (OSError, KeyError):
            pass
    return env


def main(refuse):
    if len(sys.argv) != 2 or not all(map(shutil.which, ('Xvfb', 'dbus-run-session', 'xdotool'))):
        print('SKIP: needs a folder with Windows98, Xvfb, dbus-run-session and xdotool')
        return
    home = Path(tempfile.mkdtemp())
    (home / 'run').mkdir(mode=0o700)
    shutil.copytree(sys.argv[1], home / 'm', symlinks=True)
    (home / 'gtk.py').write_text(GTK)
    reader, writer = os.pipe()
    server = subprocess.Popen(['Xvfb', '-displayfd', str(writer), '-screen', '0', '1024x768x24'], pass_fds=[writer], stderr=subprocess.DEVNULL)
    env = dict(os.environ, HOME=str(home), XDG_RUNTIME_DIR=str(home / 'run'), DISPLAY=':' + os.read(reader, 9).decode().strip(),
               YESTERDESK_HOST=str(ROOT / 'build/native-app/neo98-host'), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
    env.pop('DBUS_SESSION_BUS_ADDRESS', None)
    session = subprocess.Popen([ROOT / 'tools/yesterdesk/yesterdesk-session', '--drive-c', home / 'm/Windows98'], env=env,
                               stdout=open(home / 'log', 'wb'), stderr=subprocess.STDOUT, start_new_session=True)
    mcp = None
    try:
        for _ in range(100):  # the server finds the session by its process
            if subprocess.run(['pgrep', '-x', 'neo98-host'], stdout=subprocess.DEVNULL).returncode == 0:
                break
            time.sleep(.2)
        env.pop('SSH_CONNECTION', None)
        far = dict(env, SSH_CONNECTION='192.0.2.1 50000 192.0.2.2 22')
        mcp = subprocess.Popen([ROOT / 'tools/yesterdesk/yesterdesk-mcp'], env=far, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

        def ask(method, **params):
            mcp.stdin.write(json.dumps({'jsonrpc': '2.0', 'id': 1, 'method': method, 'params': params}) + '\n')
            mcp.stdin.flush()
            return json.loads(mcp.stdout.readline())

        def call(name, /, fails=False, **arguments):
            result = ask('tools/call', name=name, arguments=arguments)['result']
            assert bool(result.get('isError')) == fails, (name, arguments, result)
            return next(value for key, value in result['content'][0].items() if key in ('text', 'data'))

        def until(what, look, seconds=20):
            end, last = time.monotonic() + seconds, None
            while time.monotonic() < end:
                last = look()
                if found := re.search(what, last):
                    return found.group(1) if found.groups() else found.group()
                time.sleep(.3)
            raise AssertionError(f'never: {what}\n{last}\n{last[-200:]!r}')

        def gone(element):
            until('no such window', lambda: ask('tools/call', name='inspect', arguments={'element': element})['result']['content'][0]['text'])

        assert ask('initialize', protocolVersion='2025-06-18')['result']['serverInfo']['name'] == 'yesterdesk'
        assert ask('nothing')['error']['code'] == -32601
        # A new screen counts as used just now, so the user is asked. Typing does not answer.
        got = []
        def first():
            for _ in range(200):  # until the host has its name on the bus, and Windows its agent
                got.append(ask('tools/call', name='open_session', arguments={})['result'])
                if not re.search('does not answer|still starting', got[-1]['content'][0]['text']):
                    break
                time.sleep(.3)
        asked = threading.Thread(target=first)
        asked.start()
        x11 = lambda *what: subprocess.run(['xdotool', *map(str, what)], env=env, stdout=subprocess.PIPE, text=True).stdout
        for _ in range(200):
            if prompt := x11('search', '--onlyvisible', '--name', '^Permission Request$').split():
                break
            time.sleep(.3)
        assert prompt, f'nobody was asked: {got}'
        time.sleep(6)  # Explorer, still starting, would leave the keys to the next program
        x11('key', 'Return', 'space', 'Escape')
        direct = subprocess.run(['gdbus', 'call', '--session', '--dest', 'io.github.nmac101.YesterDesk', '--object-path', '/io/github/nmac101/YesterDesk',
                                 '--method', 'io.github.nmac101.YesterDesk.Do', 'windows', '0', '0', '0', ''], env=session_env(session, env), stdout=subprocess.PIPE, text=True).stdout
        assert 'no session is open' in direct, f'nothing goes past the question: {direct!r}'
        assert asked.is_alive(), f'typing answered: {got}'
        x11('mousemove', '--window', prompt[0], 221 if refuse else 139, 137, 'click', 1)
        asked.join(20)
        assert not asked.is_alive(), 'the answer reached nobody'
        if refuse:
            assert 'did not allow' in got[-1]['content'][0]['text'], got
            assert 'did not allow' in call('open_session', fails=True), 'nor is it asked again at once'
            # From this computer it works at once, whatever was said to the other one.
            for here in (env, dict(env, SSH_CONNECTION='127.0.0.1 50000 127.0.0.1 22')):
                line = json.dumps({'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call', 'params': {'name': 'open_session', 'arguments': {}}}) + '\n'
                said = subprocess.run([ROOT / 'tools/yesterdesk/yesterdesk-mcp'], env=here, input=line, stdout=subprocess.PIPE, text=True, timeout=30).stdout
                assert not json.loads(said)['result'].get('isError'), said
            assert 'did not allow' in call('open_session', fails=True), 'the other computer is still refused'
            assert 'open_session first' in call('windows', fails=True)
            assert not x11('search', '--onlyvisible', '--name', '^Permission Request$')
            print('automation: refused, ok')
            return
        assert not got[-1].get('isError'), got
        until('Shell_TrayWnd', lambda: call('windows'), 40)
        place = lambda: subprocess.check_output(['xdotool', 'getmouselocation'], env=env).split()[:2]

        # Windows: a text, a menu, a question and its button.
        call('run', program='notepad')
        note = until(r'\[(\w+)\] Notepad "Untitled', lambda: call('windows'))
        edit = until(r'\[(\w+)\] Edit', lambda: call('inspect', element=note))
        assert 'menu "File"' in call('inspect', element=note)
        call('type_text', element=edit, text='caf\u00e9\nsecond')
        until('^caf\u00e9\nsecond$', lambda: call('read_text', element=edit))
        call('type_text', element=edit, text='!', append=True)
        until('second!$', lambda: call('read_text', element=edit))
        # Nobody else types or clicks meanwhile; each try gets a ding.
        refused = lambda: (home / 'log').read_text(errors='replace').count('a key or a button was refused')
        for tries, what in enumerate((('key', 'x'), ('click', 1), ('key', 'super+r')), 1):
            x11(*what)
            time.sleep(.3)
            assert refused() >= tries, what
        assert call('read_text', element=edit).endswith('second!') and '"Run"' not in call('windows')
        assert 'no menu item' in call('menu', fails=True, window=note, path='File|Nothing')
        assert '#32768' not in call('windows'), 'the menu it opened is closed again'
        call('menu', window=note, path='File|Exit')
        top = int(re.search(rf'\[{note}\] .* at \d+,(\d+) ', call('windows'))[1])
        assert int(place()[1][2:]) > top + 50, f'the item was clicked in the open menu: {place()}'
        asks = until(r'\[(\w+)\] #32770 "Notepad"', lambda: call('windows'))
        assert 'waits for an answer' in call('type_text', fails=True, element=edit, text='x')
        call('click', element=until(r'\[(\w+)\] Button "&No"', lambda: call('inspect', element=asks)))
        gone(note)

        # Windows: a page with tabs and lists.
        opened = call('run', program='control', argument='desk.cpl')
        assert re.search(r'^ok\n(.*\n)*\[\w+\] #32770 "Display Properties".* active\n +\[', opened), f'run answers with the window: {opened}'
        page = until(r'\[(\w+)\] #32770 "Display Properties"', lambda: call('windows'))
        until(r'SysListView32.*\n +row 0 "\(None\)".* selected\n +row 1 "', lambda: call('inspect', element=page))
        tabs = until(r'\[(\w+)\] SysTabControl32', lambda: call('inspect', element=page))
        # The box of "Wait:" still has its frame when its page comes back.
        for index, name in ((1, 'Screen Saver'), (0, 'Background'), (1, 'Screen Saver')):
            call('select', element=tabs, index=index)
            until(f'row {index} "{name}".* selected', lambda: call('inspect', element=tabs))
            time.sleep(1)
        x, y = re.search(r'\] Edit "\d+" at (\d+),(\d+)', call('inspect', element=page)).groups()
        corner = subprocess.run(['import', '-window', 'root', '-crop', f'12x12+{int(x) - 4}+{int(y) - 4}', '+repage', '-depth', '8', 'rgb:-'], env=env, stdout=subprocess.PIPE).stdout
        assert b'\0\0\0' in [corner[i:i + 3] for i in range(0, len(corner), 3)], 'the frame of the box is gone'
        call('select', element=tabs, index=2)
        until('row 2 "Appearance".* selected', lambda: call('inspect', element=tabs))
        scheme = until(r'\[(\w+)\] ComboBox "[^"]+"', lambda: call('inspect', element=page))
        x, y, wide, high = map(int, re.search(rf'\[{scheme}\] .* at (\d+),(\d+) size (\d+)x(\d+)', call('inspect', element=page)).groups())
        call('select', element=scheme, index=3)
        until(r'row 3 "[^"]+" selected', lambda: call('inspect', element=scheme))
        assert int(place()[1][2:]) > y + high, f'the row was clicked in the open list: {place()}'
        assert 'ComboLBox' not in call('windows') and 'no such row' in call('select', fails=True, element=scheme, index=999)
        call('select', element=scheme, index=0)
        until(r'row 0 "[^"]+" selected', lambda: call('inspect', element=scheme))
        assert 'no such row' in call('click', fails=True, element=scheme, row=9999)
        # A colour, by names alone: short answers, rows by their text, several steps in one call.
        said = call('snapshot')
        assert re.search(r'ComboBox "[^"]*" .* \(\d+ rows, row 0 "[^"]+" selected\) label "&Scheme:"', said) and len(re.findall(' row ', said)) < 20, said
        call('select', element='Item', row='Desktop')
        assert re.search('Button "" .* label "Co&lor:" colour #[0-9a-f]{6}', call('snapshot')), 'the colour of a button'
        picker = call('click', element='Color')
        x, y, wide, high = re.search(r'Static "" at (\d+),(\d+) size (\d+)x(\d+) focus', picker).groups()
        squares = subprocess.run(['import', '-window', 'root', '-crop', f'{wide}x{high}+{x}+{y}', '+repage', '-depth', '8', 'rgb:-'], env=env, stdout=subprocess.PIPE).stdout
        assert {b'\xff\0\0', b'\xff\xff\0', b'\0\xff\xff'} <= {squares[i:i + 3] for i in range(0, len(squares), 3)}, 'the squares of the colour picker'
        said = call('batch', steps=[{'tool': 'click', 'element': 'Other'},
                                    *({'tool': 'type_text', 'element': f'Color > {name}', 'text': value} for name, value in (('Red', '255'), ('Green', '102'), ('Blue', '0'))),
                                    {'tool': 'click', 'element': 'Color > OK'}])
        assert 'label "Co&lor:" colour #ff6600' in said and 'Sa&ve As' not in said, f'only what changed: {said}'
        said = call('batch', fails=True, steps=[{'tool': 'focus', 'element': 'x'}, {'tool': 'click', 'element': 'Cancel'}])
        assert 'step 1, focus, failed' in said and 'Display Properties' in call('windows'), said
        assert 'no element "Display Properties > Nowhere"' in call('click', fails=True, element='Display Properties > Nowhere')
        assert 'rows are "Nowhere"' in call('select', fails=True, element='Scheme', row='Nowhere')
        assert call('click', element='Display Properties > Cancel', **{'return': 'none'}) == 'ok'
        gone(page)
        call('set_colors', colors={'ActiveTitle': '#ff6600', 'background': '#102030'})
        said = call('get_colors')
        assert 'ActiveTitle #ff6600\n' in said and 'Background #102030\n' in said, said
        assert 'no colour "Nope"' in call('set_colors', fails=True, colors={'Nope': '#000000'})
        gone(page)

        # Calculator draws the names of its buttons itself.
        call('run', program='calc')
        square = until(r'\[(\w+)\] Button "" .* draws "sqrt" at', lambda: call('snapshot'))
        assert 'sqrt' not in call('inspect', element=square)
        assert '"Recycle Bin"' in call('snapshot', all=True), 'the desktop too'
        calc = until(r'\[(\w+)\] SciCalc', lambda: call('windows'))
        assert re.search(r'^\w+ C:.WINDOWS.CALC.EXE .*windows \w+ "Calculator"$', call('programs'), re.M | re.I), call('programs')
        assert re.search(r'^\w+ C:.WINDOWS.LINUX.EXE .*no window$', call('programs'), re.M), 'those in the background too'

        # A whole command line, with a space in the path and two arguments.
        (home / 'm/Windows98/My Tools').mkdir()
        shutil.copy(next((home / 'm/Windows98').glob('WINDOWS/[Nn][Oo][Tt][Ee][Pp][Aa][Dd].[Ee][Xx][Ee]')), home / 'm/Windows98/My Tools/My Pad.exe')
        (home / 'm/Windows98/My Tools/Two Words.txt').write_text('read')
        assert 'into the command line' in call('run', fails=True, program='calc', argument='x', command=True)
        call('run', program=r'"C:\My Tools\My Pad.exe" C:\My Tools\Two Words.txt', command=True)
        pad = until(r'(?i)\[(\w+)\] Notepad "Two Words', lambda: call('windows'))
        # One window alone, though another is in front.
        call('focus', window=pad)
        alone = call('snapshot', window=calc)
        assert 'draws "sqrt"' in alone and 'Notepad' not in alone and 'Shell_TrayWnd' not in alone, alone
        assert 'no element' in call('snapshot', fails=True, window='fffffff')
        call('close', window=pad)
        call('close', window=calc)

        # YesterDesk's own dialog, from the menu of its icon.
        tray = until(r'\[(\w+)\] TrayNotifyWnd', lambda: call('inspect', element=re.search(r'\[(\w+)\] Shell_TrayWnd', call('windows'))[1]))
        x, y = map(int, re.search(rf'\[{tray}\] .* at (\d+),(\d+) ', call('inspect', element=tray)).groups())
        call('click', element=tray, x=935 - x, y=756 - y, kind='right')
        call('menu', window=until(r'\[(\w+)\] #32768', lambda: call('windows')), path='View|Frame Rate Limit...')
        limit = until(r'\[(\w+)\] \S+ "Frame Rate Limit"', lambda: call('windows'))
        tick = until(r'\[(\w+)\] Button "&Use monitor limit', lambda: call('inspect', element=limit))
        slider = until(r'\[(\w+)\] msctls_trackbar32', lambda: call('inspect', element=limit))
        assert re.search(rf'\[{slider}\].*disabled', call('inspect', element=limit)), call('inspect', element=limit)
        call('click', element=tick)
        until(rf'^(?![\s\S]*\[{slider}\].*disabled)', lambda: call('inspect', element=limit))
        call('click', element=until(r'\[(\w+)\] Button "&Close"', lambda: call('inspect', element=limit)))
        until(r'^(?![\s\S]*Frame Rate Limit)', lambda: call('windows'))

        # A window of the toolkit, for a script (docs/TOOLKIT.md).
        (home / 'form').write_text('window "Caf\u00e9"  # a comment\ntext "&Name:"\nedit name=who value=old\ncheck "&Loud" name=loud\ngroup Size\nradio Small name=small value=1\nradio Big name=big\nend\n'
                                   'list name=pick\nitem one\nitem "two && more"\nprogress name=bar\nrow\nbutton &More name=more stays\nbutton OK name=ok default\nbutton No name=no cancel\nend\n')
        show = lambda *what: subprocess.Popen([ROOT / 'tools/yesterdesk/yesterdesk-window', *what], env=session_env(session, env), stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        form = show(home / 'form')
        cafe = until('\\[(\\w+)\\] \\S+ "Caf\u00e9"', lambda: call('windows'))
        part = lambda what: until(rf'\[(\w+)\] {what}', lambda: call('inspect', element=cafe))
        call('type_text', element=part('Edit'), text='An\u00e9')
        call('click', element=part('Button "&Loud"'))
        call('click', element=part('Button "Big"'))
        call('select', element=part('ListBox'), index=1)
        call('click', element=part('Button "&More"'))
        print('set more text=Less enabled=0\nset bar value=101\nitems pick three', file=form.stdin, flush=True)
        until(r'Button "Less".*disabled', lambda: call('inspect', element=cafe))
        until('row 0 "three"', lambda: call('inspect', element=part('ListBox')))
        call('click', element=part('Button "OK"'))
        said, wrong = form.communicate(timeout=20)
        assert said.split('\n')[-6:] == ['loud=1', 'big=1', 'pick=1', 'more=', 'closed=ok', ''] and 'who=An\u00e9\n' in said, said
        assert form.returncode == 0 and 'it cannot have value=101' in wrong, wrong
        bad = show('-')
        assert 'line 2: no such control: knob' in bad.communicate('window A\nknob\n', timeout=20)[1] and bad.returncode == 2
        left = show(home / 'form')  # its window goes with it
        again = until('\\[(\\w+)\\] \\S+ "Caf\u00e9"', lambda: call('windows'))
        left.kill()
        gone(again)

        # Explorer: a folder is opened from its list.
        call('run', program='C:\\')
        folder = until(r'\[(\w+)\] (?:Cabinet|Explore)WClass', lambda: call('windows'))
        row = until(r'(\[\w+\] SysListView32[^\[]*?row \d+ "Program Files")', lambda: call('inspect', element=folder))
        files, number = re.match(r'\[(\w+)\]', row)[1], int(re.findall(r'row (\d+) ', row)[-1])
        call('select', element=files, index=number)
        client = [int(v) for v in re.search(rf'\[{files}\] SysListView32 "[^"]*" at (-?\d+),(-?\d+)', call('inspect', element=folder)).groups()]
        inside = [int(v) for v in re.search(rf'row {number} "Program Files" inside at (-?\d+),(-?\d+) size (\d+)x(\d+)', call('inspect', element=files)).groups()]
        icon = place()
        for axis in (0, 1):  # and it stays there for the key below
            assert abs(int(icon[axis][2:]) - (client[axis] + inside[axis] + inside[axis + 2] // 2)) < 4, (icon, client, inside)
        call('key', element=files, keys='enter')
        assert place() == icon, (place(), icon)
        until(r'WClass "[^"]*Program Files"', lambda: call('windows'))
        call('close', window=until(r'\[(\w+)\] \w+WClass', lambda: call('windows')))

        # Linux, through AT-SPI.
        call('run', program=f'{sys.executable} {home}/gtk.py', linux=True)
        gtk = until(r'\[(L\d+)\] \w+ "Test of GTK"', lambda: call('windows'))
        proxy = until(r'\[(\w+)\] YesterDeskProxy "Test of GTK"', lambda: call('windows'))
        call('type_text', element=until(r'\[(L\d+)\] text', lambda: call('inspect', element=gtk)), text='it')
        call('click', element='Test of GTK > Press')
        until('"Got it"', lambda: call('inspect', element=gtk))
        before = place()
        call('select', element=until(r'\[(L\d+)\] list', lambda: call('inspect', element=gtk)), index=1)
        until('YesterDeskProxy "Test of GTK row 1"', lambda: call('windows'))
        assert place() != before, 'the pointer went to the row'
        tree = call('inspect', element=gtk)
        call('menu', window=gtk, path='Tools|Do it')
        until('YesterDeskProxy "Test of GTK did it"', lambda: call('windows'))
        call('select', element=re.search(r'\[(L\d+)\] combo', tree)[1], row='three')
        until('YesterDeskProxy "Test of GTK took three"', lambda: call('windows'))
        call('close', window=proxy)
        gone(proxy)

        # The real keyboard, for what no message reaches.
        call('key', keys='win+r')
        box = until(r'\[(\w+)\] #32770 "Run"', lambda: call('windows'))
        call('key', keys='escape')
        gone(box)

        assert 'tooltips_class32' not in call('windows'), 'the notice is no window to use'
        # The icon of YesterDesk is a robot now, and the pointer, with the robot, is where the last click was.
        def tray():
            (home / 'tray.png').write_bytes(base64.b64decode(call('screenshot', x=824, y=742, width=200, height=24)))
            pixels = read_png(home / 'tray.png')[2]
            return [tuple(pixels[i:i + 3]) for i in range(0, len(pixels), len(pixels) // (200 * 24))]
        assert (0, 255, 255) in tray(), 'the icon tells whoever sits there'
        # The dot on it flashes: about 30 red pixels, half a second on and half a second off.
        red, end = [], time.monotonic() + 4
        while time.monotonic() < end:
            red.append(tray().count((255, 0, 0)) > 20)
            time.sleep(.05)
        changes = sum(a != b for a, b in zip(red, red[1:]))
        assert 6 <= changes <= 9, (changes, red)
        robot = x11('search', '--onlyvisible', '--name', '^YesterDesk robot$').split()
        assert len(robot) == 1, robot
        call('click', element=until(r'\[(\w+)\] Shell_TrayWnd', lambda: call('windows')), x=500, y=14)
        spot = subprocess.check_output(['xwininfo', '-id', robot[0]], env=env, text=True)
        left, top = (int(re.search(rf'Absolute upper-left {axis}: +(-?\d+)', spot).group(1)) + 12 for axis in 'XY')
        assert abs(left - 500) < 6 and top > 740, (left, top)
        assert place() == [b'x:%d' % left, b'y:%d' % top], (place(), left, top)
        x11('mousemove_relative', '--', 60, -90, 'sleep', .3)
        assert place() == [b'x:%d' % left, b'y:%d' % top], f'nobody else moves the pointer: {place()}'
        assert base64.b64decode(call('screenshot', width=100, height=50))[16:24] == b'\0\0\0\x64\0\0\0\x32'
        # Icons by name, an address bar in one call, and the menu of a right click with a submenu that Explorer draws.
        folder = call('run', program='C:\\')
        folder = until(r'\[(\w+)\] CabinetWClass " \(C:\)"', lambda: call('windows'))
        opened = call('icon', name='Autoexec', action='menu', window=folder)
        call('menu', window=re.search(r'\[(\w+)\] #32768', opened)[1], path='Send To|My Documents')  # moves it, on the same drive
        until('yes', lambda: 'yes' if any(each.name.lower().startswith('autoexec') for each in (home / 'm/Windows98/My Documents').iterdir()) else '')
        until('yes', lambda: 'no' if '"Autoexec"' in call('inspect', element=folder) else 'yes')  # its going takes the selection along
        call('icon', name='Netlog', window=folder)
        both = call('icon', name='Command', window=folder, add=True, **{'return': 'full'})
        assert len(re.findall(r'"(?:Netlog|Command)"[^\n]* selected', both)) == 2, both
        call('icon', name='Netlog', action='rename', window=folder, new_name='Renamed')
        until('yes', lambda: 'yes' if any(each.name.lower() == 'renamed.txt' for each in (home / 'm/Windows98').iterdir()) else '')
        call('type_text', element=until(r'\[(\w+)\] ComboBoxEx32', lambda: call('inspect', element=folder)), text='C:\\My Documents', enter=True)
        until(rf'\[{folder}\] CabinetWClass "My Documents"', lambda: call('windows'))
        # A wrong address: the box says so.
        call('type_text', element=until(r'\[(\w+)\] ComboBoxEx32', lambda: call('inspect', element=folder)), text='C:\\Nowhere', enter=True)
        box = until(r'\[(\w+)\] #32770 "Address Bar"', lambda: call('windows'))
        assert "'C:\\Nowhere'" in call('snapshot', window=box), 'an error without its text'
        call('close', window=box)
        call('close', window=folder)
        call('icon', name='My Computer', action='open')
        call('close', window=until(r'\[(\w+)\] CabinetWClass "My Computer"', lambda: call('windows')))
        assert 'Recycle Bin' in call('icon', fails=True, name='Nothing')
        # One session at a time, and nothing without one.
        def other(name):
            line = json.dumps({'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call', 'params': {'name': name, 'arguments': {}}}) + '\n'
            return subprocess.run([ROOT / 'tools/yesterdesk/yesterdesk-mcp'], env=env, input=line, capture_output=True, text=True, timeout=30).stdout
        robot = lambda: x11('search', '--onlyvisible', '--name', '^YesterDesk robot$')
        told = lambda: x11('search', '--onlyvisible', '--name', 'has finished using this computer')
        sounds = lambda: (home / 'log').read_text(errors='replace').count('NOTIFY.WAV')
        assert 'only one can at a time' in other('open_session')
        assert 'open_session first' in other('close_session'), 'nobody closes the session of another'
        assert 'Shell_TrayWnd' in call('windows')
        assert not told() and not sounds()
        # Each end is told at once, by a balloon and a sound: when it is closed...
        assert call('close_session') == 'ok'
        until('no robot', lambda: robot() or 'no robot', 3)
        until(r'\d', told, 3)
        until('^1$', lambda: str(sounds()), 3)
        assert 'open_session first' in call('windows', fails=True)
        before = place()
        x11('mousemove_relative', '--', 60, -90, 'sleep', .3)
        assert place() != before, 'the pointer is free again'
        # The user is there again. Who was allowed once is not asked about, but another computer is.
        time.sleep(3.5)  # a movement just after the server's own would count as its
        x11('mousemove_relative', '--', 9, 9)
        time.sleep(1.5)
        line = json.dumps({'jsonrpc': '2.0', 'id': 1, 'method': 'tools/call', 'params': {'name': 'open_session', 'arguments': {}}}) + '\n'
        stranger = subprocess.Popen([ROOT / 'tools/yesterdesk/yesterdesk-mcp'], env=dict(env, SSH_CONNECTION='192.0.2.77 50000 192.0.2.1 22'), stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, text=True)
        stranger.stdin.write(line)
        stranger.stdin.flush()
        asked_about = lambda: x11('search', '--onlyvisible', '--name', '^Permission Request$')
        prompt = until(r'(\d+)', asked_about, 5)
        look = lambda: subprocess.check_output(['import', '-window', prompt, 'rgb:-'], env=env)
        time.sleep(.5)
        first = look()
        until('counts', lambda: 'counts' if look() != first else '', 3)
        stranger.kill()
        stranger.wait(10)
        until('nobody', lambda: asked_about() or 'nobody', 5)
        # ...when the user presses Esc, and then the user decides about another one...
        call('open_session')
        until(r'\d', robot, 3)
        call('key', keys='escape')
        assert 'Shell_TrayWnd' in call('windows'), 'its own Esc ends nothing'
        time.sleep(2)
        x11('key', 'Escape')
        assert 'pressed Esc' in call('windows', fails=True)
        assert not robot()
        until(r'\d', lambda: x11('search', '--onlyvisible', '--name', 'The large language model was stopped'), 3)
        until('^2$', lambda: str(sounds()), 3)
        again = threading.Thread(target=lambda: got.append(call('open_session')))
        again.start()
        prompt = until(r'(\d+)', lambda: x11('search', '--onlyvisible', '--name', '^Permission Request$'), 5)
        time.sleep(.5)
        x11('mousemove', '--window', prompt, 139, 137, 'click', 1)
        again.join(10)
        assert got[-1].startswith('ok'), got
        # ...and when the one who opened it goes without a word.
        until(r'\d', robot, 3)
        mcp.kill()
        mcp.wait(10)
        until('no robot', lambda: robot() or 'no robot', 3)
        until('^3$', lambda: str(sounds()), 3)
        assert 'Shell_TrayWnd' in other('open_session')
        print('automation: ok')
    finally:
        if mcp and mcp.poll() is None:
            mcp.stdin.close()
            mcp.wait(10)
        session.terminate()
        try:
            session.wait(20)
        except subprocess.TimeoutExpired:
            session.kill()
        server.terminate()
        shutil.rmtree(home, ignore_errors=True)


if __name__ == '__main__':
    main(True)
    main(False)
