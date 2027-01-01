#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Set up drive C: once, from a supported Windows 98 SE ISO.

`python3 neo98.py setup --iso ...` and the Setup of the session (tools/linux_setup.py)
accept known ISO hashes and other images whose setup metadata and system files match
tools/win98_isos.json. Windows' own Setup engine installs into the folder
(tools/direct_setup.py); the SHA-256 of every file is recorded and the done-marker
written last. The ISO is only read.
"""
from __future__ import annotations

import getpass
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
sys.path.insert(0, str(ROOT / "tools"))
import win98_c    # noqa: E402
import win98_time_zone    # noqa: E402
import win98_glide_driver    # noqa: E402
import win98_cabs    # noqa: E402
import win98_iso    # noqa: E402
import win98_source    # noqa: E402


# The work folder and drive C: together, with room for what Windows writes while it installs.
INSTALL_SPACE = 2 << 30


def check_space(work, folder):
    """Refuse an installation that would run out of space on its way."""
    for path in (work, folder):
        path = Path(path).absolute()
        while not path.exists():
            path = path.parent
        free = shutil.disk_usage(path).free
        if free < INSTALL_SPACE:
            raise RuntimeError(f"Not enough free disk space to install Windows 98: {INSTALL_SPACE >> 20} MiB "
                               f"required, {free >> 20} MiB available.")


def use_work_for_temporary_files(work_root):
    """Keep temporary files on the disk of the installation.

    /tmp is a RAM disk on Fedora, Arch and others: too small for an ISO out of
    an archive, and full with hundreds of GB free on the disk. TMPDIR still
    chooses another place.
    """
    if os.environ.get("TMPDIR"):
        return None
    directory = work_root / "temporary"
    # A setup that was killed leaves its copy of the ISO.
    shutil.rmtree(directory, ignore_errors=True)
    directory.mkdir(parents=True, mode=0o700)
    tempfile.tempdir = str(directory)
    return directory


def run(*args, **kwargs):
    kwargs.setdefault("stdin", subprocess.DEVNULL)
    kwargs.setdefault("stdout", subprocess.PIPE)
    kwargs.setdefault("stderr", subprocess.STDOUT)
    kwargs.setdefault("text", True)
    kwargs.setdefault("start_new_session", True)
    result = subprocess.run(args, **kwargs)
    if result.stdout:
        print(result.stdout, end="" if result.stdout.endswith("\n") else "\n", flush=True)
    result.check_returncode()
    return result


# The locale of the CD's language: Mexico for Spanish, the default of the CD (Default_Locale of LOCALE.INF).
LOCALES = {"EN": "L0409", "DE": "L0407", "ES": "L080A"}


def iso_language(record):
    """The language of a checked ISO record (check_iso)."""
    if record.get("language"):
        return record["language"]
    profiles = json.loads(win98_c.SUPPORTED_ISOS.read_text())["content_profiles"]
    return next((p["language"] for p in profiles if p["id"] == record.get("profile")), "EN")


def owner():
    """Who Windows is registered to: the user of this computer."""
    import getpass
    name = getpass.getuser()
    return name if name.isascii() and name.isprintable() and '"' not in name else "NEO98"


def computer_name():
    """The host name as a NetBIOS name, as HostRegistry::StartDesktopSession makes it (tools/host_registry.h)."""
    import socket
    name = "".join(c for c in socket.gethostname().split(".")[0].upper() if c.isascii() and (c.isalnum() or c in "-_"))[:15]
    return name if name and name != "LOCALHOST" else "NEO98"


class KeyRejected(RuntimeError):
    """Windows did not accept the product key; the next run goes on there."""


def check_iso(iso):
    """Recognize a known image or validate another image's compatible content."""
    iso = Path(iso)
    size = iso.stat().st_size
    supported = win98_c.supported_isos()
    candidates = [entry for entry in supported if entry["size"] == size]
    digest = hashlib.sha256()
    if candidates:
        with iso.open("rb") as source:
            for chunk in iter(lambda: source.read(1024 * 1024), b""):
                digest.update(chunk)
        for entry in candidates:
            if entry["sha256"] == digest.hexdigest():
                return dict(entry, validation="sha256")
    return win98_iso.content_record(iso, digest=digest.hexdigest() if candidates else None)


def check_source_iso(folder, iso):
    """Do not add another Windows variant's cabinets to an installed machine."""
    expected = win98_c.record(folder).get("iso", {})
    if expected.get("sha256") == iso["sha256"]:
        return

    def profile(record):
        if record.get("profile"):
            return record["profile"]
        return next((known.get("profile") for known in win98_c.supported_isos()
                     if known["sha256"] == record.get("sha256")), None)

    if profile(expected) and profile(expected) == profile(iso):
        return
    raise RuntimeError("This ISO does not match the existing Windows installation. "
                       "To add installation files, use the original ISO or "
                       "an image with the same verified content profile.")


def generate_assets(environment):
    """Everything the build derives from Win98 files, generated once from the folder."""
    python = str(ROOT / "build/analysis-venv/bin/python")
    run(python, str(ROOT / "tools/sync_win98_programs.py"), env=environment)
    if not (ROOT / "tools/import_win98.py").is_file():
        return  # Public hosts read resources from the installed tree at runtime.
    run(python, "-c", "import neo98; neo98.win98_assets(); neo98.registry_assets(); "
                "neo98.dibeng_assets(); neo98.text_assets(); neo98.user_assets(); "
                "neo98.frame_control_assets(); neo98.dialog_assets(); neo98.message_table_assets()",
        cwd=str(ROOT), env=environment)


# Copies of Win98 files the tools keep under build/ once they have taken them
# out of the installation. Setup clears them, so nothing of an earlier
# installation stays behind; each tool copies its file again from the new
# folder when it needs it.
CACHES = ("programs", "win98-original", "gdi-audit", "registry-import", "start-menu", "host-window",
          "nls", "crt-locale", "vmm-bitmap", "vmm-internals/VMM.VXD", "vmm-internals/VMM32.VXD",
          "time-family/IFSMGR.VXD", "win87em/WIN87EM.DLL", "dibeng/DIBENG.DLL",
          "nonclient-fidelity/fonts/MARLETT.TTF", "api-inventory/originals")


def clear_caches():
    # The records of the generated assets name the files they came from; without
    # them every generator runs again, out of the new folder. WINMINE is the
    # Windows 95 file the user imports separately.
    generated = BUILD / "generated"
    if generated.is_dir() and not generated.is_symlink():
        for record in generated.rglob("*provenance*.json"):
            if record.name != "winmine-provenance.json":
                record.unlink()
    for name in CACHES:
        path = BUILD / name
        # A worktree links some of these to another checkout; only the link
        # goes, and nothing behind a linked directory is touched.
        if path.is_symlink():
            path.unlink()
            continue
        if not path.resolve().is_relative_to(BUILD.resolve()):
            continue
        if path.is_file():
            path.unlink()
        elif path.is_dir():
            shutil.rmtree(path)


def foreign_folder(folder):
    """Whether `folder` holds something setup did not put there: it exists,
    is not empty and is not the unfinished copy of an earlier attempt."""
    folder = Path(folder)
    if not folder.exists():
        return False
    if not folder.is_dir():
        return True
    names = [name for name in os.listdir(folder) if name != ".DS_Store"]
    return bool(names) and win98_c.SIDECAR not in names


def finish_folder(folder, iso, journal, user, iso_path):
    """What every new folder gets at its end: the assets of the development (not `user`), the checksums, the
    done-marker and, for the development, the snapshot the tests start from."""
    if not user:
        clear_caches()
        # The children read the folder before the done-marker exists.
        environment = dict(os.environ, NEO98_WIN98_ROOT=str(folder.resolve()), NEO98_SETUP_RUNNING="1")
        print("setup: importing the registry and generating assets", flush=True)
        generate_assets(environment)
    print("setup: recording checksums", flush=True)
    count = win98_c.write_checksums(folder)
    record = {"iso": {"name": iso["name"], "size": iso["size"], "sha256": iso["sha256"]},
              "created": time.strftime("%Y-%m-%dT%H:%M:%S"),
              "checksums": count,
              "registry_journal": str(journal), "time_zone": win98_time_zone.ZONE,
              "glide_driver": win98_glide_driver.VERSION}
    for key in ("profile", "language", "os_version", "product_type", "media_type", "validation"):
        if key in iso:
            record["iso"][key] = iso[key]
    if iso_path:
        record["cabs"] = win98_cabs.VERSION
    (folder / win98_c.MARKER).write_text(json.dumps(record, indent=2) + "\n")
    if user:
        return folder
    # The state the tests start from; the folder itself becomes the user's
    # machine from the first start on.
    print(f"setup: snapshot for the tests {win98_c.snapshot_pristine(folder)}", flush=True)
    return folder


def complete(folder=None, iso=None):
    """Setup steps a folder of an earlier version of setup still lacks.

    Each step notes itself in the done-marker and runs once; what the guest
    changed since stays in the journal before the new records.
    """
    folder = Path(folder or win98_c.FOLDER)
    if iso:
        check_source_iso(folder, check_iso(Path(iso)))
    journal = win98_c.journal(folder)
    if win98_time_zone.apply(folder, journal):
        print(f"setup: time zone {win98_time_zone.ZONE!r} added ({journal})")
    if win98_glide_driver.apply(folder, journal):
        print(f"setup: Glide driver registered ({journal})")
    # The wallpaper RUNONCE.EXE puts back at the end of the first boot
    # (tools/win98_first_boot.py), unless one has been chosen since.
    import win98_first_boot
    if win98_first_boot.apply_wallpaper(folder, journal):
        print(f"setup: the wallpaper before setup's own picture restored ({journal})")
    # The cabinets need the ISO; `neo98.py setup --iso ISO` on a folder that is
    # set up already brings them in.
    if iso:
        result = win98_cabs.apply(iso, folder, journal)
        if result:
            print(f"setup: Cabinet files copied to {win98_cabs.SOURCE} ({result[0]} files), "
                  f"SourcePath recorded ({journal})")
    elif json.loads((folder / win98_c.MARKER).read_text()).get("cabs") != win98_cabs.VERSION:
        print(f"setup: no --iso supplied; cabinet files missing from {win98_cabs.SOURCE}; Windows will request the CD")
    print(f"setup: pristine test copy {win98_c.pristine(folder)}")


class KeyMissing(RuntimeError):
    """The installation has to run and no usable product key was given."""


def read_product_key(given=None):
    """The product key as five groups of five characters: `given` (the line the
    assistant of the app wrote to our standard input), else asked for on the
    terminal with hidden input. It never appears in an argument, a file other
    than those of the work folder, a log or an error text."""
    if given is None:
        if not sys.stdin.isatty():
            raise KeyMissing("Run setup in a terminal to paste your Windows 98 product key")
        try:
            given = getpass.getpass("Windows 98 product key (input hidden): ")
        except (EOFError, KeyboardInterrupt) as error:
            raise KeyMissing("No Windows 98 product key supplied") from error
    compact_key = given.strip().upper().replace("-", "").replace(" ", "")
    if not compact_key:
        raise KeyMissing("No Windows 98 product key supplied")
    if not re.fullmatch(r"[A-Z0-9]{25}", compact_key):
        raise KeyMissing("Expected a Windows 98 product key with 25 letters and digits")
    return "-".join(compact_key[index:index + 5] for index in range(0, 25, 5))


def setup(iso=None, reset=False, folder=None, work_root=None, product_key=None, user=False):
    """Install from an ISO, or the one ISO inside a ZIP/7z archive, and make `folder` drive C:.

    The defaults are those of `python3 neo98.py setup`: build/win98-c, the work folder
    build/setup-win98, the key from the terminal, and all the generated assets of the
    development. The Setup of the session gives its own folders and key, and `user`,
    which stops after what a user needs.
    """
    folder = Path(folder) if folder else win98_c.FOLDER
    work_root = Path(work_root) if work_root else BUILD / "setup-win98"
    work_root.mkdir(parents=True, exist_ok=True)
    if iso is None:
        if not win98_c.ready(folder):
            raise RuntimeError(f"Choose an ISO to set up {folder}")
        print(f"Windows 98 is already installed in {folder}")
        if not user:
            complete(folder)
        return 0
    with win98_source.installation_iso(iso) as image:
        return _install(image, reset, folder, work_root, product_key, user)


def _install(iso, reset, folder, work_root, product_key, user):
    import direct_setup
    iso = iso.expanduser().resolve()
    if not iso.is_file():
        raise RuntimeError(f"ISO not found: {iso}")
    if win98_c.ready(folder):
        print(f"Windows 98 is already installed in {folder}")
        if not user:
            complete(folder, iso)
        else:
            # The assistant with the CD over a finished folder brings in what
            # a newer setup copies from it (the Windows 98 Tour).
            check_source_iso(folder, check_iso(iso))
            if win98_cabs.apply(iso, folder):
                print(f"setup: files of the CD copied to {win98_cabs.SOURCE}", flush=True)
        return 0
    if foreign_folder(folder):
        raise RuntimeError(f"{folder} is not empty; choose another install location")
    print("setup: checking the ISO", flush=True)
    pinned = check_iso(iso)
    if reset:   # what a run with a refused key keeps (direct_setup.install)
        shutil.rmtree(work_root / ("direct-" + pinned["sha256"][:16]), ignore_errors=True)
    reason = direct_setup.unsuited(iso)
    if reason:
        raise RuntimeError(reason)
    if not direct_setup.install(iso, folder, work_root, read_product_key(product_key), pinned, percent=user):
        raise KeyRejected("Windows did not accept the product key. Check it and try again.")
    finish_folder(folder, pinned, win98_c.journal(folder), user, iso)
    print(f"Windows 98 ready: drive C: is {folder}", flush=True)
    return 0


def main(argv=None):
    """The entry of the session's Setup: no terminal, the key on standard input.

        python3 setup_win98.py --user --iso ISO --target FOLDER --work FOLDER --key-stdin

    Every step prints one `setup: ...` line. Exit code 0 when drive C: is
    ready, 3 when the product key is missing or malformed (nothing was
    started) or Windows did not accept it, 2 when cancelled, 1 for every
    other failure. SIGTERM (Cancel) stops it and removes what the run created.
    """
    import argparse
    import signal
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--iso", type=Path)
    parser.add_argument("--target", type=Path, help="the Win98 folder to create, default build/win98-c")
    parser.add_argument("--work", type=Path, help="the work folder, default build/setup-win98")
    parser.add_argument("--key-stdin", action="store_true", help="read the product key from standard input")
    parser.add_argument("--user", action="store_true",
                        help="only what a user needs; no generated assets, no snapshot for the tests")
    parser.add_argument("--reset", action="store_true")
    args = parser.parse_args(argv)

    def stop(signum, frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, stop)
    key = None
    if args.key_stdin:
        key = sys.stdin.readline()
    folder = Path(args.target) if args.target else win98_c.FOLDER
    work_root = Path(args.work) if args.work else BUILD / "setup-win98"
    was_ready = win98_c.ready(folder)
    temporary, previous = None, tempfile.tempdir
    try:
        temporary = use_work_for_temporary_files(work_root)
        return setup(args.iso, args.reset, folder, work_root, key, args.user)
    except (KeyMissing, KeyRejected) as error:
        print(f"setup: ERROR: {error}", flush=True)
        return 3
    except (KeyboardInterrupt, RuntimeError, subprocess.CalledProcessError, OSError) as error:
        cancelled = isinstance(error, KeyboardInterrupt)
        if args.user and not was_ready and not win98_c.ready(folder):
            # Nothing half done stays behind.
            if folder.is_dir() and not foreign_folder(folder):
                shutil.rmtree(folder, ignore_errors=True)
                win98_c.journal(folder).unlink(missing_ok=True)
            for work in work_root.glob("direct-*/"):
                if not (work / "seeded").is_file():   # seeded: the tree before the key step; the next run goes on there
                    shutil.rmtree(work, ignore_errors=True)
        print("setup: cancelled" if cancelled else f"setup: ERROR: {error}", flush=True)
        return 2 if cancelled else 1
    finally:
        if temporary:
            tempfile.tempdir = previous
            shutil.rmtree(temporary, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
