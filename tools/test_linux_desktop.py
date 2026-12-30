#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise file associations and per-program dock actions."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from linux_x11_test import X11
from native_app import ROOT
import win98_c


def wait(check, seconds=15):
    until=time.monotonic()+seconds
    while time.monotonic()<until:
        value=check()
        if value: return value
        time.sleep(.08)
    raise AssertionError('Desktop condition did not arrive')



def main():
    import importlib.util
    if importlib.util.find_spec('gi') is None:
        print('SKIP: desktop launch integration requires PyGObject (gi) in this Python')
        return 77
    source=win98_c.use_pristine(); binary=ROOT/'build/native-app/neo98-host'
    out=ROOT/'build/native-linux/desktop';out.mkdir(parents=True,exist_ok=True)
    x=X11(); reports={}
    (out/'results.json').unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix='neo98 desktop $ % ',dir=out) as temporary:
        folder=Path(temporary); drive=folder/'C'
        subprocess.run(['cp','-a','--reflink=auto',str(source),str(drive)],check=True)
        settings=folder/'settings.ini';settings.write_text('seamless = 0\n')
        env=dict(os.environ,NEO98_WIN98_ROOT=str(drive),NEO98_SETTINGS_FILE=str(settings),
            XDG_DATA_HOME=str(folder/'data'),SDL_AUDIODRIVER='dummy',NEO98_CLIPBOARD='private',NEO98_LOG_TO_FILE='0')
        for name in ('SDL_VIDEODRIVER','GDK_BACKEND','NEO98_HOST_INPUT','NEO98_HOST_MENU','NEO98_HOST_INPUT_ONCE'):
            env.pop(name,None)
        from gi.repository import Gio
        context=Gio.AppLaunchContext()
        for key,value in env.items():context.setenv(key,value)
        copied=folder/'Notepad $ % ä.exe';shutil.copy2(drive/'WINDOWS/NOTEPAD.EXE',copied)
        def launch(name,*options):
            log=(out/(name+'.log')).open('w')
            current=dict(env)
            if name=='open-normal': current['NEO98_HOST_INPUT']=f'2:wait=Notepad;3:type=hello;4:ctrl=41;5:ctrl=43;6:pbdump={out/"opened.txt"}'
            p=subprocess.Popen([str(binary),'--drive-c',str(drive),'--no-registry-file','--no-pause-unfocused','--time-limit','45',*options],env=current,cwd=ROOT,stdout=log,stderr=log)
            return p,log
        def stop(p,log):
            if p.poll() is None: p.terminate()
            try: p.wait(timeout=15)
            except subprocess.TimeoutExpired: p.kill(); p.wait(timeout=10)
            log.close()
        p,log=launch('open-normal','--exe',r'C:\WINDOWS\CALC.EXE','--open-host',copied.as_uri())
        try:
            wait(lambda:(out/'opened.txt').exists() and (out/'opened.txt').read_text()=='hello')
            # A second launch hands this host an external file without starting
            # a second machine.
            second=subprocess.run([str(binary),'--drive-c',str(drive),'--open-host',str(copied)],env=env,cwd=ROOT,capture_output=True,timeout=15)
            assert second.returncode==0,second.stderr
            reports['open']={'file_uri':True,'external_folder':True,'single_instance':True}
        finally:stop(p,log)
        settings.write_text('seamless = 1\n')
        p,log=launch('dock','--exe',r'C:\WINDOWS\NOTEPAD.EXE','--seamless')
        try:
            window=wait(lambda:next((w for w in x.windows(p.pid) if 'Notepad' in w['title']),None))
            entries=list((folder/'data/applications').glob('neo98-program-*.desktop'))
            entry=next(path for path in entries if 'NOTEPAD.EXE' in path.read_text().upper())
            subprocess.run(['desktop-file-validate',str(entry)],check=True)
            assert entry.stem.encode() in x.property(window['id'],'WM_CLASS')
            x.x.XIconifyWindow(x.display,window['id'],0);x.x.XFlush(x.display);time.sleep(.4)
            # Run the generated.desktop actions through GLib's actual parser.
            from gi.repository import Gio
            desktop=Gio.DesktopAppInfo.new_from_filename(str(entry));assert desktop
            desktop.launch_action('Activate',context)
            wait(lambda:'NEO98 dock activate found=1' in (out/'dock.log').read_text())
            wait(lambda:any(w['id']==window['id'] for w in x.windows(p.pid)))
            desktop.launch_action('Quit',context)
            p.wait(timeout=15);assert p.returncode==0
            reports['dock']={'desktop_valid':True,'class_matches':True,'activate_restores':True,'quit':True}
        finally:stop(p,log)
    assert not win98_c.pristine_problems(source)
    (out/'results.json').write_text(json.dumps(reports,indent=2)+'\n')
    print('LINUX DESKTOP PASS: file handlers, dock activate/quit')

if __name__=='__main__':raise SystemExit(main())
