#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Qt style of yesterdesk-shared/look/qt_style.cpp: a default button that is held down is sunken as any other.
    python3 tools/test_qt_style.py        for each Qt with PyQt and its headers here"""
import importlib, os, subprocess, sys, tempfile
import yesterdesk_qt_style


def check(number):
    widgets, gui = (importlib.import_module(f'PyQt{number}.Qt{name}') for name in ('Widgets', 'Gui'))
    app = widgets.QApplication([])
    style, state, feature = widgets.QStyleFactory.create('Yesterdesk'), widgets.QStyle.StateFlag, widgets.QStyleOptionButton.ButtonFeature
    assert style, 'the style is not loaded'

    def picture(features, *states):
        option, image = widgets.QStyleOptionButton(), gui.QImage(75, 23, gui.QImage.Format.Format_RGB32)
        option.rect, option.palette, option.features = image.rect(), app.palette(), features
        for each in (state.State_Enabled, *states):
            option.state |= each
        image.fill(0)
        painter = gui.QPainter(image)
        style.drawPrimitive(widgets.QStyle.PrimitiveElement.PE_PanelButtonCommand, option, painter)
        painter.end()
        return image
    held = picture(feature.DefaultButton, state.State_Sunken)
    assert held == picture(getattr(feature, 'None_', None) or feature(0), state.State_Sunken) != picture(feature.DefaultButton, state.State_Raised)
    assert held.pixel(1, 1) != held.pixel(73, 21), 'it is flat'


if __name__ == '__main__':
    if len(sys.argv) > 1:
        sys.exit(check(int(sys.argv[1])))
    with tempfile.TemporaryDirectory() as folder:
        for number in yesterdesk_qt_style.build(folder):
            if subprocess.run([sys.executable, '-c', f'import PyQt{number}'], stderr=subprocess.DEVNULL).returncode == 0:
                subprocess.run([sys.executable, __file__, str(number)], check=True, env=dict(os.environ, QT_PLUGIN_PATH=f'{folder}/{number}', QT_QPA_PLATFORM='offscreen'))
                print(f'Qt {number} style: ok')
