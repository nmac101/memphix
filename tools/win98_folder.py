#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The layer over a freshly installed drive C:.

The SYSTEM.INI with `shell=Explorer.exe` and without the [boot] lines of BOOT_LINES,
and the registry change journal beside the folder that removes the autostart entries
AUTOSTART lists, each with the evidence for what a standard Win98 installation has in
its place. Tests put the same layer over their own scratch drive with cleanup.
"""
from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# DOS attribute bits, as FindFirstFile reports them.
READONLY, HIDDEN, SYSTEM, LABEL, DIRECTORY, ARCHIVE = 1, 2, 4, 8, 16, 32
# The [boot] Shell of an ordinary Win98 installation; see shell_overlay.
SHELL_NAME = "Explorer.exe"
LONGNAME = READONLY | HIDDEN | SYSTEM | LABEL

RUN = "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"
RUN_SERVICES = "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\RunServices"

# Every Run and RunServices entry the ISO installation carries, with the
# evidence for what a standard Win98 installation has in the same place.
# `standard` is true when a setup INF of this very tree writes the entry, so the
# evidence comes out of the installation and not out of memory. `remove` is what
# the cleanup layer takes away; see cleanup.
#
# A removal is a `delete value` record in the registry change journal beside
# drive C:; the hives in the folder stay as Setup wrote them.
AUTOSTART = (
    {"place": RUN, "name": "ScanRegistry", "data": "C:\\WINDOWS\\scanregw.exe /autorun",
     "standard": True, "remove": True, "group": "maintenance",
     "evidence": "WINDOWS/INF/SUBASE.INF line 989 writes it during setup",
     "reason": "the registry check of the machine; the port builds its registry out of the "
               "imported hives on every run, so the check has nothing to guard"},
    {"place": RUN, "name": "TaskMonitor", "data": "C:\\WINDOWS\\taskmon.exe",
     "standard": True, "remove": True, "group": "maintenance",
     "evidence": "WINDOWS/INF/SUBASE.INF line 991 writes it during setup",
     "reason": "it logs program starts for the defragmenter, which a reference tree does not run"},
    {"place": RUN, "name": "Welcome", "data": "C:\\WINDOWS\\welcome.exe",
     "standard": False, "remove": True, "group": "installation",
     "evidence": "Run value in the fresh ISO installation's SYSTEM.DAT",
     "reason": "the first-boot welcome window is unrelated to the shell test"},
    {"place": RUN, "name": "bpcpost.exe", "data": "C:\\WINDOWS\\SYSTEM\\bpcpost.exe",
     "standard": False, "remove": True, "group": "installation",
     "evidence": "Run value in the fresh ISO installation's SYSTEM.DAT",
     "reason": "the post-setup task has already run before the tree is imported"},
    {"place": RUN, "name": "SchedulingAgent", "data": "mstinit.exe /firstlogon",
     "standard": True, "remove": True, "group": "maintenance",
     "evidence": "Run value in the fresh ISO installation's SYSTEM.DAT",
     "reason": "the scheduler's first-logon initialization is unrelated to the shell test"},
    {"place": RUN, "name": "SystemTray", "data": "SysTray.Exe",
     "standard": True, "remove": False, "group": "shell",
     "evidence": "the INFs of the tree write it, among them MACHINE.INF, WAVE.INF, PCMCIA.INF and WDMAUDIO.INF",
     "reason": "part of the Win98 shell: it puts the volume, battery and PC card icons into the "
               "tray. It stays, and that it dies in this port still requires investigation"},
    {"place": RUN, "name": "LoadPowerProfile",
     "data": "Rundll32.exe powrprof.dll,LoadCurrentPwrScheme",
     "standard": True, "remove": False, "group": "shell",
     "evidence": "WINDOWS/INF/POWERCFG.INF writes it into Run and into RunServices",
     "reason": "a standard Win98 component that runs through in this port"},
    {"place": RUN_SERVICES, "name": "SchedulingAgent", "data": "C:\\WINDOWS\\SYSTEM\\mstask.exe",
     "standard": True, "remove": True, "group": "maintenance",
     "evidence": "WINDOWS/INF/SUBASE.INF line 1003 writes it during setup",
     "reason": "the task scheduler behind the ScanDisk, defragmenter and tune-up jobs of "
               "WINDOWS/Tasks; a reference tree runs no scheduled maintenance"},
    {"place": RUN_SERVICES, "name": "LoadPowerProfile",
     "data": "Rundll32.exe powrprof.dll,LoadCurrentPwrScheme",
     "standard": True, "remove": False, "group": "shell",
     "evidence": "WINDOWS/INF/POWERCFG.INF writes it into Run and into RunServices",
     "reason": "a standard Win98 component"},
)

# The [boot] lines of SYSTEM.INI the cleanup layer drops, with the same evidence
# rule. The shell line is not dropped but rewritten; see shell_overlay. The
# ISO installation has none: its [boot] has no SCRNSAVE.EXE line, which the
# reference system installation this port was first built on carried (3D Maze).
BOOT_LINES = ()


JOURNAL_SIGNATURE = b"NEO98REG1"


def journal_record(kind, path, name=None):
    """One record of the registry change journal of src/registry_persist.cpp.

    Kind 4 is `delete value`: the key path, then the value name, each as a two
    byte length and that many bytes. The signature belongs in front of the
    records and is written once, by journal_bytes.
    """
    out = bytearray([kind])
    for text in (path, name) if kind >= 3 else (path,):
        raw = (text or "").encode("cp1252")
        out += len(raw).to_bytes(2, "little") + raw
    return bytes(out)


def journal_walk(body):
    """Every record of a journal body as (kind, path, name), in order.

    Stops at the first byte it cannot read, so a journal an older version wrote
    is still usable up to that point.
    """
    at, end = 0, len(body)

    def text(at):
        if at + 2 > end:
            return None, end + 1
        length = int.from_bytes(body[at:at + 2], "little")
        return body[at + 2:at + 2 + length], at + 2 + length

    while at < end:
        kind = body[at]
        path, at = text(at + 1)
        if path is None or at > end or kind not in (1, 2, 3, 4):
            return
        name = b""
        if kind >= 3:
            name, at = text(at)
            if name is None or at > end:
                return
        if kind == 3:
            if at + 8 > end:
                return
            at += 8 + int.from_bytes(body[at + 4:at + 8], "little")
            if at > end:
                return
        yield kind, path.decode("cp1252"), name.decode("cp1252")


def journal_bytes(records, existing=b""):
    """The journal file: signature, the records already in it, then the new ones.

    A deletion is left out when the journal already ends on the same deletion
    for that value, so repeated imports leave the journal the same size. A guest
    that set the value again afterwards gets the deletion once more, because the
    replay follows the order of the records. Everything a guest wrote earlier
    stays where it is.
    """
    body = existing[len(JOURNAL_SIGNATURE):] if existing.startswith(JOURNAL_SIGNATURE) else b""
    last = {}
    for kind, path, name in journal_walk(body):
        last[path.upper(), name.upper()] = kind
    for record in records:
        kind, path, name = next(journal_walk(record))
        if last.get((path.upper(), name.upper())) != kind:
            body += record
            last[path.upper(), name.upper()] = kind
    return JOURNAL_SIGNATURE + body


def cleanup_entries(keep_standard=False):
    """The autostart entries the cleanup layer removes.

    `keep_standard` narrows the list to what no Win98 setup INF of this tree
    writes, so only what this particular installation added goes away.
    """
    return [entry for entry in AUTOSTART
            if entry["remove"] and not (keep_standard and entry["standard"])]


def cleanup_lines(keep_standard=False):
    """The [boot] lines of SYSTEM.INI the cleanup layer drops."""
    return [entry for entry in BOOT_LINES
            if entry["remove"] and not (keep_standard and entry["standard"])]


def registry_overlay(drive, registry=None, keep_standard=False):
    """Write the cleaned registry layer beside the writable C:.

    The imported hives are the start state of every run and the tree stays
    read-only, so a removed autostart entry cannot be a change of the hive. It
    is a record in the change journal that lies beside the drive directory, the
    file tools/registry_file.h opens by default : one
    `delete value` per entry, replayed by Registry::Restore right after the
    import and before the run records anything of its own.

    Returns (path, written, entries).
    """
    target = Path(registry) if registry else Path(str(drive) + ".registry")
    entries = cleanup_entries(keep_standard)
    records = [journal_record(4, entry["place"], entry["name"]) for entry in entries]
    existing = target.read_bytes() if target.is_file() else b""
    image = journal_bytes(records, existing)
    if image == existing:
        return target, False, entries
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(image)
    return target, True, entries


def cleanup(tree, drive, registry=None, keep_standard=False, force=False):
    """Both halves of the layer above the tree: the SYSTEM.INI and the journal.

    Returns a report with the shell line, the dropped [boot] lines and the
    removed autostart entries.
    """
    ini = shell_overlay(tree, drive, force=force, keep_standard=keep_standard)
    if ini is None:
        return None
    path, written, previous = ini
    # What the RunOnce entry RestoreCfgAuto of the first boot puts back, which
    # an installation of Windows' Setup leaves behind (tools/win98_first_boot.py). It
    # goes in front of the removed autostart entries, so one of them that the
    # restore names (SchedulingAgent) stays removed.
    import win98_first_boot
    restored = win98_first_boot.apply(tree, Path(registry) if registry else Path(str(drive) + ".registry"))
    journal, journal_written, entries = registry_overlay(drive, registry, keep_standard)
    return {"system_ini": str(path), "system_ini_written": written, "image_shell": previous,
            "boot_lines": cleanup_lines(keep_standard), "journal": str(journal),
            "journal_written": journal_written or bool(restored), "first_boot_restored": restored,
            "autostart": entries,
            "kept": [e for e in AUTOSTART if e not in entries]}


def image_shell(text):
    """The [boot] Shell value of a SYSTEM.INI, or None when it has none."""
    section = ""
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped[1:-1].lower()
        elif section == "boot" and stripped.lower().startswith("shell="):
            return stripped.split("=", 1)[1].strip()
    return None


def shell_overlay_text(text, keep_standard=False, cleanup_boot=True):
    """The SYSTEM.INI of the layer: the file of the image with shell= rewritten
    and, with `cleanup_boot`, without the [boot] lines of BOOT_LINES."""
    section, done, out = "", False, []
    for line in text.splitlines(keepends=True):
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped[1:-1].lower()
        elif section == "boot" and not done and stripped.lower().startswith("shell="):
            done = True
            line = "shell=" + SHELL_NAME + line[len(line.rstrip("\r\n")):]
        elif section == "boot" and cleanup_boot and any(
                stripped.lower().startswith(entry["name"].lower() + "=")
                for entry in cleanup_lines(keep_standard)):
            continue
        out.append(line)
    return "".join(out).encode("latin-1")


def shell_overlay(tree, drive, force=False, keep_standard=False, cleanup_boot=True):
    """Make the SYSTEM.INI of the writable C: name Explorer.exe as [boot] Shell.

    EXPLORER.EXE reads `[boot] Shell` out of SYSTEM.INI and builds desktop and
    taskbar only when that line names its own file. The ISO installation already has `shell=Explorer.exe`;
    this keeps the rule for a tree that does not. `tree` holds the original
    file, `drive` receives the copy; both may be the same folder, the Win98
    folder of setup. The copy is the original byte for byte except for that
    line and, with `cleanup_boot`, the [boot] lines of BOOT_LINES.

    Returns (path, written, previous shell value) or None when the tree has no
    SYSTEM.INI. An existing copy somebody edited is kept unless `force` is set;
    an identical one is not written again.
    """
    source = Path(tree) / "WINDOWS/SYSTEM.INI"
    if not source.is_file():
        return None
    target = Path(drive) / "WINDOWS/SYSTEM.INI"
    text = source.read_bytes().decode("latin-1")
    previous = image_shell(text)
    if previous is None:
        return None
    out = shell_overlay_text(text, keep_standard, cleanup_boot)
    if target.is_file():
        existing = target.read_bytes()
        if existing == out:
            return target, False, previous
        if not force and existing not in (text.encode("latin-1"),
                                          shell_overlay_text(text, keep_standard, False)):
            return target, False, previous
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(out)
    return target, True, previous


SIDECAR_HEADER = "# NEO98 volume index 1: flags\tattributes\tcdate,ctime,chundredths\talias\tname\n"


def write_sidecar(directory, records):
    """The.neo98-index of one directory, in the order FAT lists the entries.

    `records` are (attributes, (cdate, ctime, chundredths), alias, name) with
    guest names."""
    lines = [SIDECAR_HEADER]
    for attributes, created, alias, name in records:
        lines.append(f"0\t{attributes}\t{created[0]},{created[1]},{created[2]}\t{alias}\t{name}\n")
    (Path(directory) / ".neo98-index").write_bytes("".join(lines).encode("latin-1"))
