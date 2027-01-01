#!/usr/bin/env python3
"""The desktop that asks to be raised stays under the taskbar all the time, without
Wine: raised for a moment, the wallpaper flashed over the taskbar.

Run on an empty X display (Xvfb) where bridge-wm is not running yet: wm_desktop.py
WM. Needs python3-xlib."""
import subprocess
import sys
import tempfile
import time
from Xlib import X, Xatom, display

d = display.Display()
root = d.screen().root
wm = subprocess.Popen([sys.argv[1], '--ipc', tempfile.mkdtemp()])
try:
    time.sleep(1)

    def show(kind, y, height):
        w = root.create_window(0, y, 400, height, 0, X.CopyFromParent)
        w.change_property(d.intern_atom('_NET_WM_WINDOW_TYPE'), Xatom.ATOM, 32, [d.intern_atom('_NET_WM_WINDOW_TYPE_' + kind)])
        w.map()
        d.sync()
        time.sleep(.3)
        return w

    desktop, dock = show('DESKTOP', 0, 300), show('DOCK', 270, 30)
    order = [w.id for w in root.query_tree().children]
    assert order.index(desktop.id) < order.index(dock.id)
    root.change_attributes(event_mask=X.SubstructureNotifyMask)
    desktop.change_attributes(event_mask=X.StructureNotifyMask)
    for _ in range(5):
        desktop.configure(stack_mode=X.Above)
        d.sync()
        time.sleep(.1)
    told = 0
    while d.pending_events():
        e = d.next_event()
        if e.type != X.ConfigureNotify or e.window.id != desktop.id:
            continue
        told += 1
        above = e.above_sibling.id if e.above_sibling else 0
        assert e.send_event or above != dock.id and order.index(desktop.id) >= (order.index(above) if above in order else 0), 'over the taskbar'
    assert told, 'it is told its place'
    order = [w.id for w in root.query_tree().children]
    assert order.index(desktop.id) < order.index(dock.id)
    assert wm.poll() is None
    print('desktop: ok')
finally:
    wm.terminate()
