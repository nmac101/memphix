#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The table TIMES of session/yesterdesk-nt, from an installation that it runs.

    setup-times.py SECONDS COMMAND...    such as: 15,27,116,11 yesterdesk-nt-setup --shell xp --media XP.iso

SECONDS: how long its steps took on an old PC (Copying, files, prefix, Programs), whose
disk is slower than this one; - for the times of this run.
For an account without that Windows, and without any other to time the first one."""
import os
import subprocess
import sys
import tempfile
import time

with tempfile.NamedTemporaryFile() as notes:
    begun, seen, rest = time.monotonic(), [], b''
    process = subprocess.Popen(sys.argv[2:], env={**os.environ, 'YESTERDESK_NT_PROGRESS': notes.name}, stdin=subprocess.DEVNULL, stdout=sys.stderr)
    while True:
        ended = process.poll() is not None
        *lines, rest = (rest + notes.read()).split(b'\n')
        seen += [(time.monotonic() - begun, line.decode('utf-8', 'replace')) for line in lines]
        if ended:
            break
        time.sleep(.05)
    whole = time.monotonic() - begun
assert not process.returncode, process.returncode
steps = []
for at, line in seen:
    if line.startswith('=== '):
        steps.append((at, line[4:], []))
    else:
        steps[-1][2].append(at)
MAIN = ('Copying', ' files', ' prefix', 'Programs of all shells')
spans = []
for name in MAIN:
    step = next(i for i, one in enumerate(steps) if one[1].endswith(name))
    start = steps[step][0]
    end = steps[step + 1][0] if step + 1 < len(steps) else whole
    spans.append((steps[step][1], [(at - start) / (end - start) for at in steps[step][2]], end - start))
shares = [span for *_, span in spans] if sys.argv[1] == '-' else [float(one) for one in sys.argv[1].split(',')]
print(f'# {whole:.0f} s here')
percent = begin = 0
for (name, done, _), share in zip(spans, shares):
    share *= 100 / sum(shares)
    points = []
    while percent < 100 and percent + 1 <= begin + share + 1e-6:
        percent += 1
        # It is over when what came next is there; at the end of a step nothing may.
        points.append(min(sum(at <= (percent - begin) / share for at in done) + 1, max(len(done), 1)))
    begin += share
    print(f'({name!r}, {" ".join(map(str, points))!r}),')
