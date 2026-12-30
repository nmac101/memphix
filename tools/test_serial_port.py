#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""COM1 and COM2 behind the serial host of tools/host_comm.h, used by a Windows program."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402
import runner_windows  # noqa: E402

# The exports of KERNEL32 the fixture uses, with the bytes of their arguments.
KERNEL32 = dict(ExitProcess=4, GetLastError=0, CloseHandle=4, CreateFileA=28, ReadFile=20, WriteFile=20, GetFileType=4, FlushFileBuffers=4,
                Sleep=4, GetTickCount=0, GetCommandLineA=0, GetCommState=8, SetCommState=8, SetCommTimeouts=8, SetupComm=12, PurgeComm=8,
                ClearCommError=12, GetCommModemStatus=8, EscapeCommFunction=8, SetCommMask=8, WaitCommEvent=12, TransmitCommChar=8,
                CreateEventA=16, WaitForSingleObject=8, GetOverlappedResult=16)


def main():
    out = ROOT / 'build/comm-host-native'
    out.mkdir(parents=True, exist_ok=True)
    tools = neo98.tool_environment()
    definition, library, obj, exe = (out / name for name in ('kernel32.def', 'kernel32.lib', 'fixture.obj', 'COMMHOST.EXE'))
    definition.write_text('LIBRARY KERNEL32.dll\nEXPORTS\n' + ''.join(f'{name}@{size}\n' for name, size in KERNEL32.items()))
    subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', str(definition), '-l', str(library)], env=tools, check=True)
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O2', '-ffreestanding', '-fno-builtin', '-fno-stack-protector',
                    '-c', str(ROOT / 'tools/comm_host_fixture.c'), '-o', str(obj)], env=tools, check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:windows,4.0', '/osversion:4.0', '/nodefaultlib', '/machine:x86',
                    '/safeseh:no', f'/out:{exe}', str(obj), str(library)], env=tools, check=True)
    binary = out / 'comm-host'
    environment, font = runner_windows.build(out, [ROOT / 'tools/test_comm_host_native.cpp'], binary)
    subprocess.run([str(binary), str(exe), str(font)], cwd=ROOT, env=environment, check=True, timeout=90)


if __name__ == '__main__':
    main()
