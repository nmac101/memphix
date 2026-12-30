#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Starts and ends host processes for tests, with SIGTERM only, so a host can
write back its registry and give up its drive C:."""
import subprocess


class Stuck(RuntimeError):
    """A process did not end after SIGTERM. It is still running."""


def end(process, patience=120):
    """Asks a process to end and waits. Never kills."""
    if process.poll() is not None:
        return process.returncode
    process.terminate()
    try:
        return process.wait(patience)
    except subprocess.TimeoutExpired:
        raise Stuck(f'process {process.pid} did not end {patience} s after SIGTERM; it is left running') from None


def run(arguments, timeout, env=None, cwd=None):
    """Runs to the end with captured output. After `timeout` seconds the
    process is asked to end; the result then has `timed_out` set."""
    process = subprocess.Popen(arguments, env=env, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                               errors='replace', stdin=subprocess.DEVNULL)
    timed_out = False
    try:
        out, err = process.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        timed_out = True
        process.terminate()
        try:
            out, err = process.communicate(timeout=120)
        except subprocess.TimeoutExpired:
            raise Stuck(f'process {process.pid} did not end 120 s after SIGTERM; it is left running') from None
    result = subprocess.CompletedProcess(arguments, process.returncode, out, err)
    result.timed_out = timed_out
    return result
