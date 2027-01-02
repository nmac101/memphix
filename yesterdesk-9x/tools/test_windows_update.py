#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows Update site (yesterdesk-shared/windows-update/server) with stand-ins for apt and Flatpak: pages, control calls and an installation."""
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT.parent / 'yesterdesk-shared/windows-update/server'
PAGES = SERVER.with_name('pages')
STAND_INS = {
    'apt-get': '''case " $* " in
*" -s "*) grep -q new "$STATE" || printf 'Inst browser [1.0] (1.1 Test:stable-security [all])\\nInst paint [1.0] (2.0 Test:stable [all])\\nInst library [1.0] (2.0 Test:stable [all])\\n' ;;
*" -d "*) echo 'dlstatus:1:50.0:Downloading browser'; [ -e "$STATE.slow" ] && exec sleep 20; : ;;
*" install "*) echo "$*" >> "$CALLS"; echo 'pmstatus:browser:50.0:Installing browser'; [ -e "$STATE.fail" ] && exit 1; echo new > "$STATE" ;;
esac''',
    # The fix of the browser is in the archive of security updates; for the picture editor there is none; for the library it is earlier than the waiting one.
    'apt-cache': '''case "$*" in *madison*) printf ' browser | 1.1 | http://test stable-security/main amd64 Packages\\n library | 1.5 | http://test stable-security/main amd64 Packages\\n paint | 2.0 | http://test stable/main amd64 Packages\\n'; exit ;; esac
printf 'Package: browser\\nVersion: 1.1\\nSize: 2048000\\nDescription-en: web browser\\n\\nPackage: paint\\nVersion: 2.0\\nSize: 10\\nDescription: picture editor\\n\\nPackage: library\\nVersion: 2.0\\nSize: 10\\nDescription: a library\\n\\n' ''',
    'dpkg-query': '''v=1.0; grep -q new "$STATE" && v=1.1; echo "browser $v installed"''',
    # An application of the user's with its languages, and nothing for all users.
    'flatpak': '''case "$*" in
"list --user"*active*) printf 'org.test.Draw/x86_64/stable\\t%s\\n' "$(cat "$STATE.draw" 2>/dev/null || echo aaa)" ;;
"list --user"*) printf 'org.test.Draw/x86_64/stable\\t1.0\\norg.test.Draw.Locale/x86_64/stable\\n' ;;
"remote-ls --updates --user"*) [ -e "$STATE.draw" ] || printf 'app/org.test.Draw/x86_64/stable\\tDraw\\t2.0\\t1.5\\302\\240MB\\tdraw pictures\\nruntime/org.test.Draw.Locale/x86_64/stable\\tDraw translations\\t\\t10.0\\302\\240kB\\n' ;;
history*) printf 'Jan  1 00:00:01\\tdeploy update\\tapp/org.test.Draw/x86_64/stable\\tbbb\\n' ;;
update*) echo "flatpak $*" >> "$CALLS"; [ -e "$STATE.fail" ] && exit 1; echo bbb > "$STATE.draw" ;;
esac''',
    'pkexec': 'echo pkexec >> "$CALLS"; exec "$@"',
    'id': '[ "$1" = -u ] && echo "${WHO:-1000}" || echo sudo',
    # Takes the password "right", three times at most, as the real one.
    'sudo': '''for _ in 1 2 3; do printf 'yesterdesk-password:tester:' >&2; IFS= read -r word || exit 1
[ "$word" = right ] && { while [ "$1" != -- ]; do shift; done; shift; exec "$@"; }; echo 'Sorry, try again.' >&2; done; exit 1''',
}


def main():
    with tempfile.TemporaryDirectory() as folder:
        home = Path(folder)
        for name, body in STAND_INS.items():
            (home / name).write_text('#!/bin/sh\n' + body + '\n')
            (home / name).chmod(0o755)
        state, calls = home / 'state', home / 'calls'
        state.write_text('old\n')
        path = f'{home}:{os.environ["PATH"]}'
        ours, theirs = socket.socketpair()
        helper = subprocess.Popen([sys.executable, '-B', SERVER], stdin=theirs, env={
            'PATH': path, 'HOME': folder, 'STATE': str(state), 'CALLS': str(calls)})
        theirs.close()

        def ask(request, body=b''):
            here, there = socket.socketpair()
            socket.send_fds(ours, [b'x'], [there.fileno()])
            there.close()
            with here:
                here.settimeout(20)
                here.sendall(request.encode() + b'\r\nContent-Length: %d\r\nConnection: close\r\n\r\n' % len(body) + body)
                answer = b''.join(iter(lambda: here.recv(65536), b''))
            head, _, body = answer.partition(b'\r\n\r\n')
            return int(head.split()[1]), head.decode(), body

        def call(*words):
            code, _, body = ask('POST /yesterdesk-control HTTP/1.1\r\nX-Yesterdesk-Control: 1', ''.join(w + '\0' for w in words).encode('utf-16-le'))
            assert code == 200, code
            return body.decode('utf-16-le').split('\0')[:-1]

        def until(check):
            for _ in range(200):
                if check(progress := call('Progress')):
                    return progress
                time.sleep(.05)
            raise AssertionError(progress)

        def install(*passwords):
            """Answers each question; the last progress and the results."""
            assert call('InstallSelectedItems', '', '0', '') == ['E']
            for number, word in enumerate(passwords, 1):
                asks = until(lambda p: p[13] == 'N1')
                assert asks[14:16] == ['Ttester', f'N{number}'], asks
                call('Password', word)
            return until(lambda p: p[11] == 'N1'), call('InstallResults')

        try:
            # The bundled pages, then those put in the user's folder.
            assert ask('GET / HTTP/1.1')[2] == (PAGES / 'default.htm').read_bytes()
            assert 'Location: /R1150/V31site/default.htm' in ask('GET /scripts/redir.dll? HTTP/1.1')[1]
            assert ask('GET /R1150/v31SITE/DEFAULT.htm?x HTTP/1.1')[0] == 200
            assert ask('GET /R1150/V31site/x86/w98/en/Ie5/Images/PU.gif HTTP/1.1')[0] == 200
            assert ask('GET /R1150/V31site/x86/whi/en/Ie5/Home.htm HTTP/1.1')[0] == 200
            assert ask('GET /R1150/V31site/x86/whi/pt/Ie5/Toolbar.htm HTTP/1.1')[0] == 200
            user = home / '.config/yesterdesk/windows-update/Deep'
            user.mkdir(parents=True)
            (home / '.config/secret').write_text('secret')
            (user / 'Default.htm').write_text('http://v3.windowsupdaterestored.com/x http://v4.windowsupdaterestored.com')
            (user / 'control.cab').write_text('program')
            assert 'Location: /Deep/Default.htm' in ask('GET / HTTP/1.1')[1]
            assert ask('GET /deep/default.HTM HTTP/1.1')[2] == b'http://windowsupdate.microsoft.com/x http://v4.windowsupdate.microsoft.com'
            for lost in ('/deep/control.cab', '/../../secret', '/%2e%2e/%2e%2e/secret'):
                assert ask(f'GET {lost} HTTP/1.1')[0] == 404, lost
            # Another site's form cannot send the header.
            assert ask('POST /yesterdesk-control HTTP/1.1', 'GetInstallMetrics\0'.encode('utf-16-le'))[0] == 403
            assert call('scan')[0].startswith('X') and call('GetCatalogItem', '5')[0].startswith('X')

            assert call('GetCatalog', '0')[:3] == ['A1', '2', 'N31']
            table = call('GetCatalog', '31', '', '0', 'en', '0', '0')
            rows = [table[at:at + 8] for at in range(2, len(table), 8)]
            titles = [row[1] for row in rows]
            assert titles.index('TCritical Updates') < titles.index('Tbrowser') < titles.index('Tlibrary') < titles.index('TRecommended Updates') < titles.index('Tpaint'), titles
            browser = rows[titles.index('Tbrowser')]
            assert browser[2:5] == ['TWeb browser. Version 1.1 replaces version 1.0.', 'N2048', 'N2000'], browser
            number = browser[0][1:]
            assert call('GetInstallMetrics') == ['A0', '3']
            call('ChangeItemState', number, '4')
            assert call('GetInstallMetrics') == ['A1', '3', 'N' + number, 'N2000', 'N2']
            call('ChangeItemState', number, '16')
            assert call('GetCatalogItem', number)[4] == f'N{2048 | 2 | 65536}'

            (home / 'state.fail').touch()
            assert install('right')[1] == ['A1', '3', 'N' + number, 'N2', 'N-2147467259']
            (home / 'state.fail').unlink()
            # A wrong password, no password and a stop in the download change nothing.
            call('ChangeItemState', number, '4')
            assert install('a', 'b', 'c')[1][3:] == ['N2', 'N-2147467260']
            call('ChangeItemState', number, '4')
            call('InstallSelectedItems')
            until(lambda p: p[13] == 'N1')
            call('Cancel')
            until(lambda p: p[11] == 'N1')
            assert call('InstallResults')[3:] == ['N2', 'N-2147467260']
            (home / 'state.slow').touch()
            call('ChangeItemState', number, '4')
            call('InstallSelectedItems')
            until(lambda p: p[13] == 'N1')
            call('Password', 'right')
            progress = until(lambda p: p[9] == 'N50')
            assert progress[1:9] == ['TDownload progress:', 'TDownload time remaining:', 'TInstall Progress:', 'TCancel', 'TMicrosoft Windows Update', 'TDownloading browser', 'T1000 KB/2000 KB', progress[8]], progress
            assert progress[10:13] == ['N0', 'N0', 'N1'] and progress[8].endswith(' sec'), progress
            call('Cancel')
            until(lambda p: p[11] == 'N1')
            assert call('InstallResults')[3:] == ['N2', 'N-2147467260'] and 'new' not in state.read_text()
            (home / 'state.slow').unlink()
            call('ChangeItemState', number, '4')
            progress, results = install('wrong', 'right')
            assert progress[6] == 'TInstalling browser' and progress[9:11] == ['N100', 'N100'], progress
            assert results[:3] == ['A1', '3', 'N' + number] and results[3] in ('N1', 'N3'), results
            assert calls.read_text().splitlines()[-1].endswith('install --only-upgrade --reinstall -- browser'), calls.read_text()

            # Flatpak: the program and its languages are one entry, and each manager gets its own packages.
            draw = rows[titles.index('TDraw')]
            assert titles.index('TRecommended Updates') < titles.index('TDraw') < titles.index('Tpaint'), titles
            assert draw[2:5] == ['TDraw pictures. Version 2.0 replaces version 1.0. From Flatpak.', 'N2048', 'N1510'], draw
            number = draw[0][1:]
            (home / 'state.fail').touch()
            call('ChangeItemState', number, '4')
            assert install()[1][:4] == ['A1', '3', 'N' + number, 'N2']
            (home / 'state.fail').unlink()
            call('ChangeItemState', number, '4')
            progress, results = install()
            assert progress[9:11] == ['N100', 'N100'], progress
            assert results[2] == 'N' + number and results[3] in ('N1', 'N3'), results
            assert calls.read_text().splitlines()[-2:] == [f'flatpak update -y --noninteractive --user org.test.Draw{part}/x86_64/stable' for part in ('', '.Locale')], calls.read_text()
            assert 'Torg.test.Draw' in call('GetInstallHistory'), call('GetInstallHistory')
        finally:
            ours.close()
        assert helper.wait(10) == 0

        # yesterdesk-nt: on a port of this computer, for who knows the word; the session asks for the password.
        state.write_text('old\n')
        helper = subprocess.Popen([sys.executable, '-B', SERVER, '--listen', home / 'port'], env={
            'PATH': path, 'HOME': folder, 'STATE': str(state), 'CALLS': str(calls)})
        while not (home / 'port').exists():
            time.sleep(.05)
        port, word = (home / 'port').read_bytes().split()
        assert (home / 'port').stat().st_mode & 0o77 == 0
        browser_line = socket.create_connection(('127.0.0.1', int(port)), 20)

        def ask(request, body=b'', word=word):
            with socket.create_connection(('127.0.0.1', int(port)), 20) as here:
                here.sendall(word + request.encode() + b'\r\nContent-Length: %d\r\nConnection: close\r\n\r\n' % len(body) + body)
                try:
                    answer = b''.join(iter(lambda: here.recv(65536), b''))
                except ConnectionResetError:
                    answer = b''
            head, _, body = answer.partition(b'\r\n\r\n')
            return int((head.split() or [0, 0])[1]), head.decode(), body

        assert ask('GET /x HTTP/1.1', word=b'0' * len(word))[0] == 0 and ask('GET /x HTTP/1.1')[0] == 404
        call('GetCatalog', '0')
        call('GetCatalog', '31', '', '0', 'en', '0', '0')
        number = browser[0][1:]
        call('ChangeItemState', number, '4')
        assert install()[1][3] in ('N1', 'N3') and 'pkexec' in calls.read_text()
        browser_line.close()
        assert helper.wait(10) == 0
    print('Windows Update: pages, control and installation passed')


if __name__ == '__main__':
    main()
