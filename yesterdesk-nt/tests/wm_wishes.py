#!/usr/bin/env python3
"""What Linux windows ask of the WM: clicks with the locks on, the keyboard,
splash screens, tray icons and dialogs.

    tests/wm_wishes.py [WM]

Needs an empty X display of its own (Xvfb), python3-xlib and xdotool."""
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from Xlib import X, Xatom, Xutil, display

WM = sys.argv[1] if len(sys.argv) > 1 else str(Path(__file__).resolve().parents[1] / '.local/bridge/wm')
ipc = Path(tempfile.mkdtemp())
ipc.chmod(0o700)
wm = subprocess.Popen([WM, '--ipc', str(ipc)], stderr=subprocess.DEVNULL)
d = display.Display()
root, atom = d.screen().root, d.intern_atom
area = d.screen().width_in_pixels, d.screen().height_in_pixels


def wait(check, what):
    for _ in range(60):
        d.sync()
        if check():
            return
        time.sleep(.05)
    raise AssertionError(what)


def window(x, y, width=200, height=150, prepare=None, **events):
    w = root.create_window(x, y, width, height, 0, X.CopyFromParent, background_pixel=0x406080, **events)
    if prepare:
        prepare(w)
    w.map()
    return w


def atoms(w, name):
    value = w.get_full_property(atom(name), X.AnyPropertyType)
    return list(value.value) if value else []


def active():
    return (atoms(root, '_NET_ACTIVE_WINDOW') or [0])[0]


def listed(w):
    lines = (ipc / 'windows.tsv').read_text().splitlines() if (ipc / 'windows.tsv').exists() else []
    return next((line.split('\t') for line in lines if int(line.split('\t')[0], 16) == w.id), None)


def typed(*kinds):
    return lambda w: w.change_property(atom('_NET_WM_WINDOW_TYPE'), Xatom.ATOM, 32, [atom('_NET_WM_WINDOW_TYPE_' + k) for k in kinds])


try:
    wait(lambda: atoms(root, '_NET_SUPPORTED'), 'the WM started')
    assert atoms(d.create_resource_object('window', atoms(root, '_NET_SUPPORTING_WM_CHECK')[0]), '_NET_WM_NAME')
    first = window(10, 10, event_mask=X.ButtonPressMask)
    second = window(400, 10)
    wait(lambda: active() == second.id, 'the newest window is active')
    assert atoms(second, '_NET_WM_STATE') == [atom('_NET_WM_STATE_FOCUSED')] and not atoms(first, '_NET_WM_STATE')
    # A click chooses a window with Num Lock on too, and the window gets it.
    subprocess.run(['xdotool', 'key', 'Num_Lock', 'mousemove', '60', '60', 'click', '1'], check=True)
    wait(lambda: active() == first.id, 'a click with Num Lock on')
    wait(lambda: d.pending_events() and d.next_event().type == X.ButtonPress, 'the window gets the click')
    subprocess.run(['xdotool', 'key', 'Num_Lock'], check=True)
    assert atoms(first, '_NET_WM_STATE') == [atom('_NET_WM_STATE_FOCUSED')] and not atoms(second, '_NET_WM_STATE')

    # An on-screen keyboard leaves the keyboard where it is.
    def no_keys(w):
        w.set_wm_hints(flags=Xutil.InputHint, input=0)
    keys = window(10, 300, prepare=no_keys)
    wait(lambda: listed(keys), 'the on-screen keyboard is listed')
    assert active() == first.id and d.get_input_focus().focus.id == first.id

    # A splash screen: in the middle, without a frame, and not the active window
    splash = window(0, 0, 300, 100, typed('SPLASH'))
    wait(lambda: splash.get_attributes().map_state == X.IsViewable, 'the splash screen is shown')
    wait(lambda: (splash.get_geometry().x, splash.get_geometry().y) == ((area[0] - 300) // 2, (area[1] - 100) // 2), 'in the middle')
    assert not listed(splash) and active() == first.id

    # A dialog has no taskbar button (4), and with one size no edges to drag (2).
    def fixed(w):
        typed('DIALOG')(w)
        w.set_wm_normal_hints(flags=Xutil.PMinSize | Xutil.PMaxSize, min_width=200, min_height=150, max_width=200, max_height=150)
    dialog = window(100, 100, prepare=fixed)
    wait(lambda: listed(dialog) and listed(dialog)[3] == '7:200:150:200:150:200:150:0:0', 'a dialog of one size')

    # A tray icon that looks for its tray is left alone.
    icon = window(0, 0, 22, 22, lambda w: w.change_property(atom('_XEMBED_INFO'), atom('_XEMBED_INFO'), 32, [0, 1]))
    time.sleep(.3)
    assert not listed(icon) and icon.get_attributes().map_state == X.IsUnmapped

    # The middle button pastes nothing.
    first.set_selection_owner(Xatom.PRIMARY, X.CurrentTime)
    wait(lambda: d.get_selection_owner(Xatom.PRIMARY) == first, 'text is selected')
    subprocess.run(['xdotool', 'mousemove', '40', '40', 'click', '2'], check=True)
    wait(lambda: d.get_selection_owner(Xatom.PRIMARY) == X.NONE, 'the middle button')
    print('what Linux windows ask of the WM: ok')
finally:
    wm.terminate()
