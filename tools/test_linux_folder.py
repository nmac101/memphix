#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build and run tools/test_linux_folder.cpp in a folder of its own."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

with tempfile.TemporaryDirectory() as folder:
    binary = Path(folder) / 'test'
    subprocess.run(['clang++', '-std=c++17', '-g', '-fsanitize=address,undefined', str(ROOT / 'tools/test_linux_folder.cpp'), '-o', str(binary)],
                   check=True, env=neo98.tool_environment())
    sys.exit(subprocess.run([binary, folder]).returncode)
