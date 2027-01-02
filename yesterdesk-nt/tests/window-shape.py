#!/usr/bin/env python3
"""Whether a window of Wine has the shape on the X server that its program gave it
(Wine patch win32u-narrow-shape-strips). Needs a display and python3-xlib:

    tests/window-shape.py WINE window-shape-test.exe"""
import subprocess
import sys
import time
from Xlib import display
from Xlib.ext import shape

program = subprocess.Popen(sys.argv[1:])
root = display.Display().screen().root
wanted, found = [(16, row, row, 1) for row in range(1, 13)], None
while found != wanted and program.poll() is None:
    time.sleep(.05)
    for window in root.query_tree().children:
        place = window.get_geometry()
        if (place.width, place.height) == (64, 32):
            found = [(one.x, one.y, one.width, one.height) for one in window.shape_get_rectangles(shape.SK.Bounding).rectangles]
program.terminate()
print('window-shape: PASS' if found == wanted else f'window-shape: FAIL: {found}')
sys.exit(found != wanted)
