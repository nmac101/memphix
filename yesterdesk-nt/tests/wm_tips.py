#!/usr/bin/env python3
"""The tips of Linux programs, without Wine: bridge-wm cuts the corners that the
theme leaves out and puts a shadow under them, which goes with the tip.

Run on an empty X display (Xvfb) where bridge-wm is not running yet: wm_tips.py
WM. Needs python3-xlib."""
import subprocess
import sys
import tempfile
import time
from Xlib import X, Xatom, display
from Xlib.ext import shape

d = display.Display()
root = d.screen().root
atom = d.intern_atom
ground = root.create_window(0, 0, 400, 300, 0, X.CopyFromParent, background_pixel=0xffffff, override_redirect=1)
ground.map()
wm = subprocess.Popen([sys.argv[1], '--ipc', tempfile.mkdtemp()])
try:
    time.sleep(1)
    root.change_property(atom('_YESTERDESK_NT_TIP'), Xatom.CARDINAL, 32, [1, 1, 2, 1])

    def show(kind, x=100, y=100, **more):
        w = root.create_window(x, y, 60, 20, 0, X.CopyFromParent, background_pixel=0x0000ff, override_redirect=1)
        w.change_property(atom('_NET_WM_WINDOW_TYPE'), Xatom.ATOM, 32, [atom('_NET_WM_WINDOW_TYPE_' + kind)])
        for name, value in more.items():
            w.change_property(atom(name), Xatom.CARDINAL, 32, value)
        w.map()
        d.sync()
        time.sleep(.3)
        return w

    def dot(x, y):
        return int.from_bytes(root.get_image(x, y, 1, 1, X.ZPixmap, 0xffffffff).data[:3], 'little')

    tip = show('TOOLTIP')
    assert [dot(x, 100) == 0xffffff for x in (100, 101, 102, 157, 158, 159)] == [True, True, False, False, True, True]
    assert dot(100, 101) == 0xffffff and dot(101, 101) == 0xff and dot(100, 102) == 0xff and dot(159, 119) != 0xff
    assert dot(162, 112) < dot(164, 112) < 0xffffff, 'a shadow at the right, fading'
    assert dot(130, 122) < dot(130, 124) < 0xffffff, 'and below'
    assert dot(162, 102) == 0xffffff and dot(130, 125) == 0xffffff, 'no further'
    tip.configure(x=200, width=80)
    d.sync()
    time.sleep(.3)
    assert dot(162, 112) == 0xffffff and dot(282, 112) < 0xffffff and dot(279, 100) == 0xffffff, 'it goes with the tip'
    tip.unmap()
    d.sync()
    time.sleep(.3)
    assert dot(282, 112) == 0xffffff and dot(240, 122) == 0xffffff, 'and away with it'
    menu = show('POPUP_MENU')
    assert dot(100, 100) == 0xff and dot(162, 112) == 0xffffff, 'nothing else is touched'
    menu.unmap()
    gtk4 = show('MENU', _NET_WM_USER_TIME_WINDOW=[1])
    assert dot(100, 100) == 0xffffff and dot(162, 112) < 0xffffff, 'a tip of GTK 4'
    gtk4.change_property(atom('_NET_WM_OPAQUE_REGION'), Xatom.CARDINAL, 32, [0, 0, 60, 20])
    d.sync()
    time.sleep(.3)
    assert dot(100, 100) == 0xff and dot(162, 112) == 0xffffff, 'which was a slow menu after all'
    gtk4.unmap()
    show('MENU', _NET_WM_USER_TIME_WINDOW=[1], _NET_WM_OPAQUE_REGION=[0, 0, 60, 20])
    assert dot(100, 100) == 0xff and dot(162, 112) == 0xffffff, 'a menu of GTK 4'
    edge = show('TOOLTIP', -10, 285)
    assert edge.get_geometry().width == 60 and dot(52, 295) < 0xffffff, 'at the edge of the screen'
    root.change_property(atom('_YESTERDESK_NT_TIP'), Xatom.CARDINAL, 32, [0, 0])
    plain = show('TOOLTIP', 200, 200)
    assert dot(200, 200) == 0xff and dot(262, 212) == 0xffffff, 'square and flat, as in Windows 2000'
    assert wm.poll() is None
    print('tips: ok')
finally:
    wm.terminate()
