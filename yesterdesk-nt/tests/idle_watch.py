#!/usr/bin/env python3
"""session/idle-watch.c on a real X server: its reports (the screen saver's
and Power Options' sleep), input and XResetScreenSaver holding them off,
what Wine's SetThreadExecutionState holds (_YESTERDESK_NT_AWAKE), DPMS, and
that it sleeps while idle.

    tests/idle_watch.py IDLE_WATCH [DPMS_STAND_IN]

DPMS_STAND_IN is tests/dpms-stand-in.c, built as a library, for an X server
without DPMS, as Xvfb.

Needs an X display of its own (DISPLAY, e.g. Xvfb) with SYNC and XTEST, and
python3-xlib. Build it with: gcc -o idle-watch session/idle-watch.c -lXext -lX11
"""
import argparse
import os
from pathlib import Path
import select
import subprocess
import tempfile
import time

from Xlib import X, Xatom, display
from Xlib.ext import dpms, xtest

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('binary', type=Path)
parser.add_argument('stand_in', type=Path, nargs='?')
args = parser.parse_args()

d = display.Display()
d.set_screen_saver(600, 600, X.PreferBlanking, X.AllowExposures)
pointer = 0


def move():
    global pointer
    pointer = (pointer + 7) % 200
    xtest.fake_input(d, X.MotionNotify, x=100 + pointer, y=100)
    d.sync()


temporary = tempfile.TemporaryDirectory()
dpms_log = Path(temporary.name) / 'dpms'
dpms_log.touch()
environment = dict(os.environ)
if args.stand_in:
    environment.update(LD_PRELOAD=str(args.stand_in.resolve()), DPMS_LOG=str(dpms_log))

move()
watch = subprocess.Popen([str(args.binary.resolve())], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         bufsize=0, env=environment)


def say(command):
    watch.stdin.write(command.encode() + b'\n')


def line(timeout):
    """The next report, or None after TIMEOUT seconds without one."""
    if not select.select([watch.stdout], [], [], timeout)[0]:
        return None
    return watch.stdout.readline().decode().strip()


def switches():
    text = Path(f'/proc/{watch.pid}/status').read_text()
    return sum(int(row.split()[1]) for row in text.splitlines() if 'ctxt_switches' in row)


def dpms_calls():
    """The DPMS calls since the last time."""
    lines = dpms_log.read_text().splitlines()
    dpms_log.write_text('')
    return lines


SYSTEM, DISPLAY = 1, 2


def awake(window, held, once=0):
    """What Wine's driver writes."""
    d.screen().root.change_property(d.intern_atom('_YESTERDESK_NT_AWAKE'), Xatom.CARDINAL, 32,
                                    [window.id, held, once])
    d.sync()
    time.sleep(0.2)


def check(what, condition):
    print('ok' if condition else 'FAILED', what, flush=True)
    if not condition:
        watch.kill()
        raise SystemExit(1)


try:
    say('dpms 0')
    say('idle 2')
    time.sleep(0.3)
    check("the server's own blanking is off", d.get_screen_saver().timeout == 0)
    for round_ in (1, 2):
        move()
        start = time.monotonic()
        check(f'idle after 2 s ({round_})', line(4) == 'idle' and 1.7 < time.monotonic() - start < 3)
        check('nothing more while idle', line(2.5) is None)
        move()
        check(f'active on input ({round_})', line(1) == 'active')
    quiet = True
    for _ in range(6):
        time.sleep(0.7)
        d.force_screen_saver(X.ScreenSaverReset)
        d.sync()
        quiet = quiet and line(0) is None
    check('XResetScreenSaver holds it off', quiet)
    check('and then idle', line(4) == 'idle')
    say('idle 1')
    check('a new time starts afresh, reached already', line(1) == 'idle')
    say('idle 100')
    time.sleep(0.3)
    before = switches()
    time.sleep(5)
    check(f'sleeps while idle ({switches() - before} context switches in 5 s)', switches() == before)
    # Power Options' sleep: a second time, with reports of its own.
    move()
    say('idle 2')
    say('sleep 3')
    start = time.monotonic()
    check('idle first', line(4) == 'idle')
    check('then sleep after 3 s', line(3) == 'sleep' and 2.7 < time.monotonic() - start < 4)
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    check(f'back: both say so ({reports})', reports == ['active', 'awake'])
    say('sleep 0')
    move()
    check('sleep 0: the idle time alone', line(4) == 'idle' and line(4) is None)
    move()
    check('active', line(1) == 'active')
    d.screen().root.change_property(d.intern_atom('_NET_ACTIVE_WINDOW'), Xatom.WINDOW, 32, [1234])
    move()
    check('the active window', line(4) == 'idle 1234')
    d.screen().root.delete_property(d.intern_atom('_NET_ACTIVE_WINDOW'))
    move()
    check('then active', line(1) == 'active' and line(4) == 'idle')
    start = time.monotonic()
    say('again')
    check('once more after the same time', line(4) == 'idle' and 1.7 < time.monotonic() - start < 3)
    move()
    check('active after it', line(1) == 'active')
    check('and the usual time', line(4) == 'idle')
    move()
    check('active as usual', line(1) == 'active')
    # What programs keep awake.
    check('it says that it is there', d.get_selection_owner(d.intern_atom('_YESTERDESK_NT_IDLE_WATCH')) != X.NONE)
    holder = d.screen().root.create_window(0, 0, 1, 1, 0, X.CopyFromParent)
    say('sleep 3')
    move()
    awake(holder, SYSTEM | DISPLAY)
    check('the screen saver comes all the same', line(4) == 'idle')
    check('but no sleep', line(3) is None)
    start = time.monotonic()
    awake(holder, 0)
    check('sleep counts from the end of it', line(5) == 'sleep' and 2.5 < time.monotonic() - start < 4)
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    check(f'back: both say so ({reports})', reports == ['active', 'awake'])
    awake(holder, DISPLAY)
    check('the display alone', line(4) == 'idle')
    check('does not keep the system', line(3) == 'sleep')
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    awake(holder, 0)
    move()
    check('idle', line(4) == 'idle')
    time.sleep(0.5)
    start = time.monotonic()
    awake(holder, 0, SYSTEM)
    check('once: sleep starts afresh', line(5) == 'sleep' and 2.5 < time.monotonic() - start < 4)
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    start = time.monotonic()
    check('after input the time is the usual one', line(4) == 'idle' and line(4) == 'sleep' and
          2.7 < time.monotonic() - start < 4)
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    awake(holder, SYSTEM)
    check('held', line(4) == 'idle' and line(2) is None)
    before = switches()
    time.sleep(3)
    check('sleeps while it is held', switches() == before)
    holder.destroy()
    d.sync()
    check('sleep after the holder is gone', line(5) == 'sleep')
    awake(holder, SYSTEM)
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    check('a window that is gone holds nothing', line(4) == 'idle' and line(3) == 'sleep')
    move()
    reports = sorted(filter(None, (line(1), line(1))))
    say('sleep 0')
    if args.stand_in:
        holder = d.screen().root.create_window(0, 0, 1, 1, 0, X.CopyFromParent)
        say('dpms 90')
        time.sleep(0.2)
        check('DPMS', dpms_calls()[-1] == 'off 90')
        awake(holder, SYSTEM)
        check('the system does not hold the monitor', dpms_calls() == [])
        awake(holder, SYSTEM | DISPLAY)
        check('the display does', dpms_calls() == ['off 0'])
        time.sleep(1.5)
        awake(holder, SYSTEM)
        calls = dpms_calls()
        check(f'off counts from the end of it ({calls})', len(calls) == 1 and 92 <= int(calls[0].split()[1]) <= 96)
        move()
        time.sleep(0.5)
        check('and after input from there', dpms_calls() == ['off 90'])
        Path(f'{dpms_log}.level').write_text('3')
        awake(holder, 0)
        check('no monitor goes on when something ends', dpms_calls() == [])
        awake(holder, 0, DISPLAY)
        check('once: the monitor goes on', dpms_calls()[0] == 'level 0')
        Path(f'{dpms_log}.level').unlink()
        while line(3):
            pass
        move()
        check('active again', line(1) == 'active')
    say('off')
    say('nonsense')
    move()
    check('off: no reports', line(2) is None)
    say('idle 1')
    check('on again', line(3) == 'idle')
    if not args.stand_in and d.has_extension('DPMS') and d.dpms_capable().capable:
        say('dpms 90')
        time.sleep(0.3)
        times = d.dpms_get_timeouts()
        check('DPMS off time', (times.standby_timeout, times.suspend_timeout, times.off_timeout) == (0, 0, 90))
        say('dpms 0')
        time.sleep(0.3)
        check('DPMS never', d.dpms_get_timeouts().off_timeout == 0)
    else:
        print('skipped DPMS: the server has none')
    watch.stdin.close()
    check('ends with its input', watch.wait(timeout=3) == 0)
finally:
    if watch.poll() is None:
        watch.kill()
