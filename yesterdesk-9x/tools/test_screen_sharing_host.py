#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Screen sharing (tools/host_cast_linux.h, tools/yesterdesk/cast.c) as a Linux program asks for it:
    python3 tools/test_screen_sharing_host.py FOLDER_WITH_WINDOWS98 [FOLDER_WITH_YESTERDESK_CAST_AND_TAKER]
A session on an X server of its own, with the real xdg-desktop-portal and a PipeWire
without a session manager, as beside PulseAudio. The screen is shared, then a window that
another covers, which is resized and closed meanwhile, then Notepad; then the question is cancelled."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'build/native-app/neo98-host'
PORTAL = '/usr/libexec/xdg-desktop-portal'


def client(out, taker):
    """The program that shares: writes what it gets, one file a picture."""
    from gi.repository import Gio, GLib
    bus = Gio.bus_get_sync(Gio.BusType.SESSION)
    desktop = ('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.ScreenCast')
    loop = GLib.MainLoop()

    def call(method, arguments):
        """The answer of the Request behind a method."""
        answer = []
        token = f't{time.monotonic_ns()}'
        path = f"/org/freedesktop/portal/desktop/request/{bus.get_unique_name()[1:].replace('.', '_')}/{token}"
        heard = bus.signal_subscribe(None, 'org.freedesktop.portal.Request', 'Response', path, None, 0,
                                     lambda *a: (answer.append(a[5].unpack()), loop.quit()))
        bus.call_sync(*desktop, method, arguments(GLib.Variant('s', token)), None, 0, 30000)
        if not answer:
            loop.run()
        bus.signal_unsubscribe(heard)
        return answer[0]
    code, made = call('CreateSession', lambda t: GLib.Variant('(a{sv})', ({'handle_token': t, 'session_handle_token': GLib.Variant('s', 'test')},)))
    session = made['session_handle']
    call('SelectSources', lambda t: GLib.Variant('(oa{sv})', (session, {'handle_token': t, 'types': GLib.Variant('u', 3), 'cursor_mode': GLib.Variant('u', 2)})))
    code, started = call('Start', lambda t: GLib.Variant('(osa{sv})', (session, '', {'handle_token': t})))
    print('answer', code, flush=True)
    if code:
        return
    bus.signal_subscribe(None, 'org.freedesktop.portal.Session', 'Closed', session, None, 0, lambda *a: (print('closed', flush=True), loop.quit()))
    node, about = started['streams'][0]
    reply, files = bus.call_with_unix_fd_list_sync(*desktop, 'OpenPipeWireRemote', GLib.Variant('(oa{sv})', (session, {})), None, 0, -1, None)
    pipe = files.get(reply.unpack()[0])
    film = subprocess.Popen([taker, str(pipe), str(node), out], pass_fds=[pipe])
    print('size', *about['size'], flush=True)
    loop.run()
    film.kill()


def run(home, machines, cast, taker):
    (home / 'run').mkdir(mode=0o700)
    subprocess.run(['cp', '-r', '--reflink=auto', machines, home / 'm'], check=True)
    data = home / 'portals'
    shutil.copytree(ROOT / 'tools/yesterdesk/portal', data)
    reader, writer = os.pipe()
    started = [subprocess.Popen(['Xvfb', '-displayfd', str(writer), '-screen', '0', '1024x768x24'], pass_fds=[writer], stderr=subprocess.DEVNULL)]
    env = dict(os.environ, HOME=str(home), XDG_RUNTIME_DIR=str(home / 'run'), DISPLAY=':' + os.read(reader, 9).decode().strip(), XDG_CURRENT_DESKTOP='YesterDesk',
               YESTERDESK_HOST=str(HOST), YESTERDESK_CAST=str(cast), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1',
               XDG_DESKTOP_PORTAL_DIR=str(data), DBUS_SESSION_BUS_ADDRESS=f'unix:path={home}/run/bus')
    log = open(home / 'log', 'wb')

    def start(*command, **more):
        started.append(subprocess.Popen(command, env=env, stderr=log, **{'stdout': log, **more}))
        return started[-1]

    def output(*command):
        return subprocess.run(command, env=env, capture_output=True, text=True).stdout

    def until(what, check, seconds=15):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if found := check():
                return found
            time.sleep(.1)
        subprocess.run(['import', '-window', 'root', str(Path(tempfile.gettempdir()) / 'screen-sharing-failure.png')], env=env)
        sys.stderr.write((home / 'log').read_text(errors='replace')[-3000:])
        raise AssertionError(f'never: {what}')

    def window(title):
        return next((line.split()[0] for line in output('wmctrl', '-l').splitlines() if line.split(None, 3)[3:] == [title]), None)

    def share(name, choose):
        """The client, after the question was answered."""
        out = home / name
        out.mkdir()
        program = start(sys.executable, __file__, '--client', out, taker, stdout=subprocess.PIPE, text=True)
        until('the question', lambda: window('Share Screen'))
        time.sleep(1)
        choose()
        until('the question goes', lambda: not window('Share Screen'))
        return program, out

    def hears(program, line):
        heard = program.stdout.readline()
        assert heard.startswith(line), (heard, (home / 'log').read_text(errors='replace')[-3000:])
        return heard.split()[1:]

    def colour(out, x, y):
        """Of the newest whole picture, with its size."""
        files = sorted(out.glob('*.ppm'), key=lambda file: int(file.stem))
        return output('convert', str(files[-1]), '-format', f'%wx%h %[hex:p{{{x},{y}}}]', 'info:') if files else ''
    try:
        start('dbus-daemon', '--session', '--nofork', f"--address={env['DBUS_SESSION_BUS_ADDRESS']}")
        start('pipewire')
        start(PORTAL)  # before YesterDesk, as at a log-in
        time.sleep(1)
        start(ROOT / 'tools/yesterdesk/yesterdesk-session', '--drive-c', home / 'm/Windows98')
        until('the desktop', lambda: output('xdotool', 'search', '--class', 'explorer'), 40)
        time.sleep(5)
        if welcome := window('Welcome to Windows 98'):
            output('wmctrl', '-ic', welcome)
        start('xterm', '-T', 'below', '-bg', '#204060', '-geometry', '60x20+100+100')
        until('a window', lambda: window('below'))
        time.sleep(1)
        start('xterm', '-T', 'above', '-bg', '#a03020', '-geometry', '60x20+120+120')
        until('another', lambda: window('above'))
        time.sleep(1)
        # The screen, which comes first in the list.
        program, out = share('screen', lambda: output('xdotool', 'key', 'Return'))
        hears(program, 'answer 0')
        hears(program, 'size 1024 768')
        until('the picture of the screen', lambda: colour(out, 300, 300) == '1024x768 A03020')
        program.terminate()
        until('its helper ends with the program', lambda: not output('pgrep', '-x', 'yesterdesk-cast'))
        # The window below the other, the third after the screen and the one above.
        program, out = share('window', lambda: output('xdotool', 'key', 'Down', 'Down', 'Return'))
        hears(program, 'answer 0')
        size = '{}x{}'.format(*hears(program, 'size'))
        until('the picture of a covered window', lambda: colour(out, 200, 200) == f'{size} 204060')
        output('wmctrl', '-r', 'below', '-e', '0,-1,-1,500,400')
        until('the new size', lambda: (now := colour(out, 200, 200)).endswith(' 204060') and not now.startswith(size))
        output('wmctrl', '-c', 'below')
        until('the program hears that the window closed', lambda: program.poll() is not None)
        assert program.stdout.read() == 'closed\n'
        # A window of Windows, which is the front one.
        output('xdotool', 'key', 'super+r')
        until('the Run box', lambda: window('Run'))
        output('xdotool', 'type', 'notepad')
        output('xdotool', 'key', 'Return')
        until('Notepad', lambda: window('Untitled - Notepad'))
        time.sleep(1)
        program, out = share('notepad', lambda: output('xdotool', 'key', 'Down', 'Return'))
        hears(program, 'answer 0')
        size = '{}x{}'.format(*hears(program, 'size'))
        until('the picture of Notepad', lambda: colour(out, 100, 100) == f'{size} FFFFFF' and colour(out, 30, 30) == f'{size} C0C0C0')
        program.terminate()
        # No is an answer too.
        program, out = share('none', lambda: output('xdotool', 'key', 'Escape'))
        hears(program, 'answer 1')
    finally:
        for one in reversed(started):
            one.terminate()
        for one in started:
            one.wait(10)


def main():
    if sys.argv[1] == '--client':
        return client(*sys.argv[2:])
    for needed in ('pipewire', 'Xvfb', 'dbus-daemon', 'xterm', 'wmctrl', PORTAL):
        if not shutil.which(needed):
            print('SKIP: needs', needed)
            return 77
    with tempfile.TemporaryDirectory() as name:
        home = Path(name)
        built = Path(sys.argv[2]) if len(sys.argv) > 2 else home
        cast, taker = built / 'yesterdesk-cast', built / 'taker'
        if len(sys.argv) < 3:
            import yesterdesk_qt_style
            yesterdesk_qt_style.cast(cast)
            subprocess.run(['cc', str(ROOT / 'tools/screen_sharing_fixture.c'), '-o', str(taker), *subprocess.check_output(['pkg-config', '--cflags', '--libs', 'libpipewire-0.3'], text=True).split()], check=True)
        run(home, Path(sys.argv[1]).resolve(), cast.resolve(), taker.resolve())
    print('screen sharing: ok')


if __name__ == '__main__':
    sys.exit(main())
