#!/usr/bin/env python3
"""Check My Network Places without Wine, Avahi or a network: what is made of
announcements, hostile ones included, and which files are touched.
session/network-shortcuts.c (.local/bridge/network-shortcuts, or
$YESTERDESK_NT_NETWORK_SHORTCUTS) through its --check calls, with a stand-in for
Wine; session/network-places.c (.local/bridge/network-places, bridge-wm/build.sh,
or $YESTERDESK_NT_NETWORK_PLACES) with a stand-in for Avahi on a private bus (needs dbus-daemon and python3-gi).

  tests/network_places.py
"""
import pwd
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
SHORTCUTS = os.environ.get('YESTERDESK_NT_NETWORK_SHORTCUTS', str(ROOT / '.local/bridge/network-shortcuts'))


class Shortcuts:
    """network-shortcuts' functions, called through its --check."""
    MAX_COMPUTERS = 200
    process = None

    def call(self, f, *args, env=None):
        if env is not None:   # a run of its own (one that may be killed)
            result = subprocess.run([SHORTCUTS, '--check'], input=json.dumps({'f': f, 'a': list(args)}) + '\n',
                                    capture_output=True, text=True, env=env)
            return json.loads(result.stdout) if result.stdout.strip() else None
        if not self.process:
            self.process = subprocess.Popen([SHORTCUTS, '--check'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                            text=True, encoding='utf-8', errors='surrogateescape')
        self.process.stdin.write(json.dumps({'f': f, 'a': list(args)}) + '\n')
        self.process.stdin.flush()
        return json.loads(self.process.stdout.readline())

    def clean(self, text):
        return self.call('clean', text)

    def address(self, text):
        return self.call('address', text)

    def service(self, line):
        return self.call('service', line)

    def shortcuts(self, services, limit=30):
        return self.call('shortcuts', services, limit)

    def computers(self, services):
        return [tuple(c) for c in self.call('computers', services)]

    def options(self, text):
        result = self.call('options', text)
        if isinstance(result, dict):
            raise SystemExit(result['error'])
        return result


np = Shortcuts()

WATCH = os.environ.get('YESTERDESK_NT_NETWORK_PLACES', str(ROOT / '.local/bridge/network-places'))


def smb(name, host, ip):
    return np.service(json.dumps({'name': name, 'host': host, 'ip': ip}))


def check_names():
    assert np.clean('  FRITZ!Box 7590 / "Cable"  ') == 'FRITZ!Box 7590 Cable'
    assert np.clean('..\\..\\evil\t\n\0name.') == 'evil name'
    assert np.clean('a‮gnp.exe b\ud800') == 'agnp.exe b'
    assert np.clean('CON') == '_CON' and np.clean('nul.local') == '_nul.local' and np.clean('Contoso') == 'Contoso'
    assert np.clean(' . ') == '' and len(np.clean('x' * 500)) == 60


def check_addresses():
    # No announced address out on the internet, or none of a single device.
    for ip in ('8.8.8.8', '224.0.0.251', '0.0.0.0', '255.255.255.255', '127.0.0.1', 'evil.example', 'fe80::1'):
        assert np.address(ip) is None, ip
    assert np.address('169.254.3.4') and np.address('172.16.0.1')


def check_computers():
    services = [
        smb("Visitor's laptop", 'laptop.local', '10.0.0.2'),
        smb('MEDIA', 'media.local.', '10.0.0.3'),
        # Its second interface: one computer.
        smb('MEDIA', 'media.local.', '10.0.1.3'),
        # Names that cannot be part of \\NAME give the address.
        smb('evil\n\\x\tname', 'a\\b\n.local', '10.0.0.4'),
        smb('', '-oops.local', '10.0.0.5'),
        smb('me', 'localhost', '10.0.0.6'),
        smb('long', 'x' * 64, '10.0.0.7'),
    ]
    assert np.computers(services) == [
        ('10.0.0.4', 'evil x name'), ('10.0.0.5', ''), ('10.0.0.6', 'me'), ('10.0.0.7', 'long'),
        ('laptop', "Visitor's laptop"), ('media', '')], np.computers(services)
    entries = np.shortcuts([services[2], services[1], services[0]])
    assert entries == [dict(name='laptop', target='\\\\laptop', description='10.0.0.2'),
                       dict(name='media', target='\\\\media', description='10.0.0.3')], entries
    assert len(np.shortcuts(services, limit=2)) == 2
    many = [smb(f'c{n}', f'c{n}.local', f'10.1.{n // 250}.{n % 250 + 1}') for n in range(np.MAX_COMPUTERS + 5)]
    assert len(np.computers(many)) == np.MAX_COMPUTERS


# linux-links.exe's stand-in, run as "wine WRITER": writes each line's file
# unless it is in FAIL, and answers as linux-links.exe does; with KILL, it kills
# network-shortcuts as a timeout would end it, after it listed the files.
FAKE_WINE = r"""#!/usr/bin/env python3
import os, signal, sys
here = os.path.dirname(os.path.abspath(sys.argv[0]))
if os.path.exists(os.path.join(here, 'KILL')):
    os.kill(os.getppid(), signal.SIGKILL)
    sys.exit(1)
fail = open(os.path.join(here, 'FAIL')).read().split('\n') if os.path.exists(os.path.join(here, 'FAIL')) else []
lines = sys.stdin.read().splitlines()
with open(os.path.join(here, 'runs'), 'a') as runs:
    runs.write(str(len(lines)) + ' ' + os.environ['WINEPREFIX'] + ' ' + os.path.basename(sys.argv[1]) + ' ' +
               os.environ['WINEDLLOVERRIDES'] + '\n')
links = os.environ['LINKS']
for line in lines:
    fields = line.split('\t')
    assert len(fields) == 6, fields
    name = fields[0].rsplit('\\', 1)[1]
    if name not in fail:
        open(os.path.join(links, name), 'w').write(line)
    print(('fail 0x1 ' if name in fail else 'ok ') + fields[0])
sys.exit(1 if fail else 0)
"""


def check_folder(base):
    prefix = base / 'prefix'
    (prefix / 'drive_c').mkdir(parents=True)
    links = prefix / 'drive_c/users' / pwd.getpwuid(os.getuid()).pw_name / 'AppData/Roaming/Microsoft/Windows/Network Shortcuts'
    state_dir = prefix / 'drive_c/xp/network-places'
    state_file, computers_file = state_dir / 'state.json', state_dir / 'computers.txt'
    links.mkdir(parents=True)
    state_dir.mkdir(parents=True)
    for old in ('linux-launch.exe', 'iexplore.exe'):   # of the web pages and SSH of earlier versions
        (state_dir / old).write_bytes(b'old')
    mine = links / 'web page on NAS.lnk'
    mine.write_text('the user\'s own\n')
    tools = base / 'tools'
    (tools / 'bridge').mkdir(parents=True)
    (tools / 'bridge/linux-links.exe').write_bytes(b'links')
    wine = tools / 'wine'
    wine.write_text(FAKE_WINE)
    wine.chmod(0o755)
    env = dict(os.environ, YESTERDESK_NT_BRIDGE=str(tools / 'bridge'), LINKS=str(links))
    env.pop('WINEDLLOVERRIDES', None)

    def folder(*args):
        return np.call('folder', args[0], str(prefix), str(wine), *args[1:], env=env)

    def sync(entries):
        return tuple(folder('sync', entries))

    def runs():
        path = tools / 'runs'
        return path.read_text().splitlines() if path.exists() else []

    def load():
        return json.loads(state_file.read_text())['links']

    def entry(name, target):
        return dict(name=name, target=target, description='d \tx')

    one, two = entry('Web page on nas', '\\\\nas'), entry('Two', '\\\\two')
    folder('write_computers', [['laptop', "Visitor's laptop"], ['media', '']])
    assert computers_file.read_text() == "laptop\tVisitor's laptop\nmedia\t\n"
    assert sync([one, two]) == (2, 0)
    assert list(load()) == ['Web page on nas (2).lnk', 'Two.lnk'], load()
    assert runs() == [f'2 {prefix} network-links.exe winemenubuilder.exe=d'], runs()
    assert (state_dir / 'network-links.exe').read_bytes() == b'links'
    assert not (state_dir / 'linux-launch.exe').exists() and not (state_dir / 'iexplore.exe').exists()
    line = (links / 'Two.lnk').read_text()
    assert line == ('C:\\users\\' + pwd.getpwuid(os.getuid()).pw_name + '\\AppData\\Roaming\\Microsoft\\Windows\\Network Shortcuts'
                    '\\Two.lnk\t\\\\two\t\t\t'
                    'C:\\windows\\system32\\shell32.dll|15\td x'), line
    assert mine.read_text() == 'the user\'s own\n'
    assert sync([one, two]) == (0, 0) and len(runs()) == 1
    two = entry('Two', '\\\\zwei')
    assert sync([two]) == (1, 1) and runs()[-1].startswith('1 ')
    assert not (links / 'Web page on nas (2).lnk').exists() and mine.exists()
    # A failed write is tried again with the next change.
    (tools / 'FAIL').write_text('Three.lnk')
    three = entry('Three', '\\\\three')
    assert sync([two, three]) == (0, 0)
    assert load() == {'Two.lnk': load()['Two.lnk'], 'Three.lnk': ''}, load()
    (tools / 'FAIL').unlink()
    assert sync([two, three]) == (1, 0)
    (links / 'Two.lnk').unlink()
    assert sync([two, three]) == (1, 0)
    # An interrupted write: the file is listed already, and the next start removes it.
    (tools / 'KILL').write_text('')
    assert folder('sync', [two, three, entry('Four', '\\\\four')]) is None
    (tools / 'KILL').unlink()
    assert load()['Four.lnk'] == '', load()
    (links / 'Four.lnk').write_text('half\n')
    # A list that names a file elsewhere is not followed.
    state = json.loads(state_file.read_text())
    state['links']['../outside.lnk'] = ''
    state_file.write_text(json.dumps(state))
    outside = links.parent / 'outside.lnk'
    outside.write_text('kept\n')
    assert folder('remove_all') == 3
    assert not computers_file.exists()
    assert sorted(p.name for p in links.iterdir()) == ['web page on NAS.lnk'] and outside.exists()
    assert state_file.read_text() == '{\n "links": {}\n}\n', state_file.read_text()


def check_options():
    assert np.options(None) == 30
    # "show" of earlier versions is left out of account.
    assert np.options('{"show": ["web"], "limit": 5, "grace": 1.5}') == 5
    for bad in ('[]', 'null', '{"limit": -1}', '{"limit": 1.5}', '{"grace": "1"}'):
        try:
            np.options(bad)
        except SystemExit:
            continue
        raise AssertionError(bad)


def check_service():
    """network-places.c's lines into computers, and what is refused of them."""
    assert smb('Files', 'nas.local.', '10.0.0.5') == {'ip': '10.0.0.5', 'host': 'nas', 'name': 'Files'}
    for bad in ('', 'null', '[]', '{"name": "x", "host": "h"}', '{"name": "x", "host": "h", "ip": "8.8.8.8"}',
                '{"name": 1, "host": "h", "ip": "10.0.0.1"}'):
        assert np.service(bad) is None, bad


AVAHI_XML = """<node>
<interface name="org.freedesktop.Avahi.Server2"><method name="ServiceBrowserPrepare">
<arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="s" direction="in"/>
<arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="o" direction="out"/></method></interface>
<interface name="org.freedesktop.Avahi.Server"><method name="ResolveService">
<arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/>
<arg type="s" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="in"/>
<arg type="i" direction="out"/><arg type="i" direction="out"/><arg type="s" direction="out"/>
<arg type="s" direction="out"/><arg type="s" direction="out"/><arg type="s" direction="out"/>
<arg type="i" direction="out"/><arg type="s" direction="out"/><arg type="q" direction="out"/>
<arg type="aay" direction="out"/><arg type="u" direction="out"/></method></interface>
<interface name="org.freedesktop.Avahi.ServiceBrowser"><method name="Start"/></interface>
</node>"""

# network-shortcuts' stand-in: notes each run as N.MODE with what it got on stdin.
WRITER = r"""
import os, sys
directory = os.path.dirname(os.path.abspath(sys.argv[0]))
mode = sys.argv[-1].lstrip('-')
number = len([n for n in os.listdir(directory) if n.split('.')[-1] in ('write', 'remove')]) + 1
data = sys.stdin.read() if mode == 'write' else ''
open(os.path.join(directory, f'{number}.{mode}.new'), 'w').write(' '.join(sys.argv[1:-1]) + '\n' + data)
os.replace(os.path.join(directory, f'{number}.{mode}.new'), os.path.join(directory, f'{number}.{mode}'))
"""


def check_watch(base):
    """The services from Avahi into writes: resolved, settled, removed after the grace period."""
    from gi.repository import Gio, GLib
    (base / 'writer.py').write_text(WRITER)
    prefix = base / 'prefix'
    (prefix / 'drive_c/xp/bin').mkdir(parents=True)
    (prefix / 'drive_c/xp/bin/iexplore.exe').write_bytes(b'')
    daemon = subprocess.Popen(['dbus-daemon', '--session', '--nofork', '--print-address'], stdout=subprocess.PIPE,
                              text=True)
    loop = GLib.MainLoop()
    watch = None
    try:
        address = daemon.stdout.readline().strip()
        bus = Gio.DBusConnection.new_for_address_sync(
            address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION,
            None, None)
        browsers, resolved = {}, []
        info = {i.name: i for i in Gio.DBusNodeInfo.new_for_xml(AVAHI_XML).interfaces}

        def call(connection, sender, path, interface, method, parameters, invocation):
            if method == 'ServiceBrowserPrepare':
                kind_of = parameters.unpack()[2]
                path = f'/Client1/ServiceBrowser{len(browsers) + 1}'
                bus.register_object(path, info['org.freedesktop.Avahi.ServiceBrowser'], call, None, None)
                browsers[kind_of] = path
                invocation.return_value(GLib.Variant('(o)', (path,)))
            elif method == 'Start':
                invocation.return_value(None)
            else:
                index, protocol, name, kind_of, domain, _, _ = parameters.unpack()
                resolved.append(name)
                invocation.return_value(GLib.Variant('(iissssisqaayu)', (
                    index, protocol, name, kind_of, domain, 'nas.local', 0, '10.0.0.5', 8080,
                    [b'path=/admin', b'bad=\xff'], 0)))

        bus.register_object('/', info['org.freedesktop.Avahi.Server2'], call, None, None)
        bus.register_object('/', info['org.freedesktop.Avahi.Server'], call, None, None)
        bus.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'RequestName',
                      GLib.Variant('(su)', ('org.freedesktop.Avahi', 0)), None, Gio.DBusCallFlags.NONE, -1, None)
        threading.Thread(target=loop.run, daemon=True).start()

        def runs(mode):
            return sorted((p for p in base.glob(f'*.{mode}')), key=lambda p: int(p.name.split('.')[0]))

        def wait(condition, what, timeout=15):
            end = time.monotonic() + timeout
            while not condition():
                assert time.monotonic() < end, f'timed out waiting for {what}'
                time.sleep(0.05)

        def item(signal_name, name, flags=0):
            bus.emit_signal(None, browsers['_smb._tcp'], 'org.freedesktop.Avahi.ServiceBrowser', signal_name,
                            GLib.Variant('(iisssu)', (2, 0, name, '_smb._tcp', 'local', flags)))

        watch = subprocess.Popen([WATCH, str(prefix), '--wine', 'wine', '--options', '{"grace": 1}',
                                  '--writer', f'{sys.executable} {base / "writer.py"}'],
                                 env=dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=address))
        wait(lambda: len(runs('remove')) == 1, 'the first --remove')
        assert runs('remove')[0].read_text().splitlines()[0] == f'{prefix} --wine wine --options {{"grace": 1}}'
        wait(lambda: browsers, 'the browser')
        assert list(browsers) == ['_smb._tcp'], browsers
        item('ItemNew', 'Our own', flags=16)
        item('ItemNew', 'Admin')
        started = time.monotonic()
        wait(lambda: runs('write'), 'a write')
        assert time.monotonic() - started > 2.5, 'changes are collected for three seconds'
        assert resolved == ['Admin'], resolved
        line = runs('write')[0].read_text().splitlines()[1]
        assert json.loads(line) == {'name': 'Admin', 'host': 'nas.local', 'ip': '10.0.0.5'}, line
        item('ItemRemove', 'Admin')
        time.sleep(0.5)
        item('ItemNew', 'Admin')   # back within the grace period: no write
        time.sleep(4)
        assert len(runs('write')) == 1, runs('write')
        item('ItemRemove', 'Admin')
        wait(lambda: len(runs('write')) == 2, 'the write without it')
        assert runs('write')[1].read_text().splitlines()[1:] == []
        watch.send_signal(signal.SIGTERM)
        assert watch.wait(timeout=10) == 0
        assert len(runs('remove')) == 2, 'removed at the end'
    finally:
        if watch and watch.poll() is None:
            watch.kill()
        loop.quit()
        daemon.terminate()
        daemon.wait()
        daemon.stdout.close()
    print('network-places: Avahi into writes, settled, with the grace period; removed at the start and the end')


def main():
    if not os.access(SHORTCUTS, os.X_OK):
        sys.exit(f'{SHORTCUTS} is not built (bridge-wm/build.sh)')
    for check in (check_names, check_addresses, check_computers, check_options, check_service):
        check()
    with tempfile.TemporaryDirectory() as directory:
        check_folder(Path(directory))
    if not os.access(WATCH, os.X_OK):
        sys.exit(f'{WATCH} is not built (bridge-wm/build.sh)')
    with tempfile.TemporaryDirectory(dir=ROOT / '.local') as directory:
        check_watch(Path(directory))
    print('network-places: PASS')


if __name__ == '__main__':
    main()
