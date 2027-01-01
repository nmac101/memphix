#!/usr/bin/env python3
"""No window gets over the taskbar, not even for a moment, without Wine: the desktop,
Show Desktop's window (WorkerW) and an ordinary window ask to be raised, are activated
and are shown. The wallpaper flashed over the taskbar with each click on the desktop.

Run on an empty X display (Xvfb) where bridge-wm is not running yet: wm_desktop.py
WM. Needs python3-xlib."""
import subprocess
import sys
import tempfile
import time
from Xlib import X, Xatom, display, protocol

d = display.Display()
root = d.screen().root
atom = d.intern_atom
wm = subprocess.Popen([sys.argv[1], '--ipc', tempfile.mkdtemp()])
names, order, shown, seen = {}, [], set(), 0


def follow():
    """Every step of the stacking order, as the X server tells it."""
    global seen
    d.sync()
    time.sleep(.2)
    while d.pending_events():
        e = d.next_event()
        w = getattr(e, 'window', None)
        if e.type == X.CreateNotify:
            order.append(w.id)
        elif e.type == X.DestroyNotify:
            order.remove(w.id)
        elif e.type == X.MapNotify:
            shown.add(w.id)
        elif e.type == X.ConfigureNotify and not e.send_event:
            order.remove(w.id)
            above = e.above_sibling.id if e.above_sibling else 0
            order.insert(order.index(above) + 1 if above else 0, w.id)
        else:
            continue
        seen += 1
        visible = [names[i] for i in order if i in names and i in shown]
        assert 'dock' not in visible or visible[-1] == 'dock', visible


def show(name, y, height, kind='NORMAL', cls=None):
    w = root.create_window(0, y, 400, height, 0, X.CopyFromParent)
    names[w.id] = name
    w.change_property(atom('_NET_WM_WINDOW_TYPE'), Xatom.ATOM, 32, [atom('_NET_WM_WINDOW_TYPE_' + kind)])
    if cls:
        w.change_property(atom('_YESTERDESK_NT_CLASS'), Xatom.STRING, 8, cls.encode())
        w.change_property(atom('_YESTERDESK_NT_HWND'), Xatom.CARDINAL, 32, [w.id])
    w.map()
    follow()
    return w


try:
    time.sleep(1)
    order = [w.id for w in root.query_tree().children]
    root.change_attributes(event_mask=X.SubstructureNotifyMask)
    desktop, dock = show('desktop', 0, 300, 'DESKTOP'), show('dock', 270, 30, 'DOCK')
    wallpaper, window = show('wallpaper', 0, 300, cls='WorkerW'), show('window', 100, 200)
    for w in (desktop, wallpaper, window, wallpaper, desktop):
        w.configure(stack_mode=X.Above)
        follow()
    for w in (wallpaper, window, wallpaper):
        root.send_event(protocol.event.ClientMessage(window=w, client_type=atom('_NET_ACTIVE_WINDOW'), data=(32, [2, 0, 0, 0, 0])),
                        event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
        follow()
    assert [names[w.id] for w in root.query_tree().children if w.id in names] == ['desktop', 'window', 'wallpaper', 'dock']
    assert seen > 10 and wm.poll() is None
    print('desktop: ok')
finally:
    wm.terminate()
