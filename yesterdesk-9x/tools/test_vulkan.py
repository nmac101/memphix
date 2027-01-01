#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise a renderer offscreen, including screen-space sky depth: Vulkan, or
OpenGL with the argument opengl, which needs an X display."""
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() != 'x86_64':
        print('SKIP: Vulkan host requires Linux x64')
        return 77
    import neo98
    from native_app import RENDERER_LIBS, vulkan_objects
    out = ROOT / 'build/vulkan-test'
    out.mkdir(parents=True, exist_ok=True)
    objects = vulkan_objects()
    binary = out / 'test'
    subprocess.run(['clang++', '-std=c++17', '-O2', '-DNEO98_WITH_VULKAN', str(ROOT / 'tools/test_vulkan.cpp'),
                    *map(str, objects), *RENDERER_LIBS, '-lX11', '-ldl', '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    gpu = sys.argv[1] if len(sys.argv) > 1 else 'vulkan'
    failed = subprocess.run([str(binary)], env=dict(os.environ, NEO98_GPU=gpu)).returncode
    # Every Direct3D shader instruction through the translation of that renderer.
    shaders = out / f'shaders-{gpu}'
    subprocess.run(['clang++', '-std=c++17', '-O2', f'-DNEO98_SHADER_{gpu.upper()}', str(ROOT / 'tools/test_d3d_shader_msl.cpp'),
                    *map(str, objects), *RENDERER_LIBS, '-lX11', '-ldl', '-o', str(shaders)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    result = subprocess.run([str(shaders)]).returncode
    if gpu == 'opengl' and not failed:
        present = out / 'present'
        subprocess.run(['clang++', '-std=c++17', '-O2', str(ROOT / 'tools/test_opengl_present.cpp'),
                        *map(str, objects), *RENDERER_LIBS, '-lX11', '-ldl', '-o', str(present)],
                       env=neo98.tool_environment(), cwd=ROOT, check=True)
        failed = subprocess.run([str(present)]).returncode
        failed = failed if failed != 77 else 0
        # The same with the work done at once, as on one processor.
        for test in (binary, present):
            alone = subprocess.run([str(test)], env=dict(os.environ, NEO98_GPU=gpu, NEO98_GPU_THREAD='0')).returncode
            failed |= alone if alone != 77 else 0
        for name in ('opengl_groups', 'work_queue', 'nouveau', 'block_sum'):
            subprocess.run(['clang++', '-std=c++17', '-O2', str(ROOT / f'tools/test_{name}.cpp'), '-lpthread', '-o', str(out / name)],
                           env=neo98.tool_environment(), check=True)
            failed |= subprocess.run([str(out / name)]).returncode
    return failed or (result if result != 77 else 0)


if __name__ == '__main__':
    sys.exit(main())
