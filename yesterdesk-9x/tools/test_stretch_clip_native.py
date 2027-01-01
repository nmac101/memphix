#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A stretched picture under a clip region shows what the whole one shows there."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows  # noqa: E402


def main():
    out = ROOT / 'build/stretch-clip-native'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'stretch-clip'
    env, _ = runner_windows.build(out, [ROOT / 'tools/test_stretch_clip_native.cpp'], binary, replaced={'gdi': None})
    subprocess.run([str(binary)], cwd=ROOT, env=env, check=True)


if __name__ == '__main__':
    main()
