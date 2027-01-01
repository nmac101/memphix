#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that the repository contains only publishable source.

Usage:
  python3 tools/check_release.py            every tracked file in the working tree (CI)
  python3 tools/check_release.py --staged   staged changes only (pre-commit hook)
  python3 tools/check_release.py --staged --all   the whole index

The repository is public. Rejected are product keys, private paths and names,
notes on the inside of Windows, binaries and pictures that are not listed,
build products, and broken links between documents.
Findings name the file and the rule, never the matched text.
"""
from __future__ import annotations

import argparse
import ast
import io
import os
from pathlib import Path, PurePosixPath
import posixpath
import re
import subprocess
import sys
import tokenize

TOOLS = Path(__file__).resolve().parent
PART_9X, PART_NT = 'yesterdesk-9x', 'yesterdesk-nt'
PATTERNS = [re.compile(p, re.I) for p in (
    rb'andreashorvat[h]', rb'/User[s]/', rb'a[r]m98', rb'pico_it[x]', rb'win95-phon[e]',
    rb'\b[A-Z0-9]{5}(?:-[A-Z0-9]{5}){4}\b', # retail product keys
    rb'\b[0-9]{3}-[0-9]{7}\b', rb'\b[0-9]{5}-OEM-[0-9]{7}-[0-9]{5}\b')]


# Context limits these checks to provenance annotations. Ordinary hexadecimal
# error codes, flag values and executable operands remain valid source text.
TRACE_PATTERNS = {name: re.compile(pattern, re.I) for name, pattern in {
    'named VMM code location': rb'\b(?:VMM[0-9]+|SYSE|RARE|THCR):[0-9a-f]{4,8}\b',
    'module offset list': rb'\b[A-Z][A-Z0-9]*(?:\.(?:DLL|EXE|DRV))\s*[,;:]\s*(?:0x)?[0-9a-f]{4,8}(?:\s*[,;]\s*(?:0x)?[0-9a-f]{4,8})+\b',
    'module segment offsets': rb'\b[A-Z][A-Z0-9]*\.(?:DLL|EXE|DRV)[^\n]{0,60}\bsegment\s+[0-9]+[^\n]{0,30}\boffsets?\s+(?:0x)?[0-9a-f]{4,8}\b',
    'issue reference': rb'\bB[-][0-9]{3,5}\b',
    'segmented system address': rb'\b(?:USER|GDI|KERNEL|KRNL386|DIBENG|DDRAW|DCIMAN|SHELL)(?:16|32)?(?:\.(?:EXE|DLL|DRV))?\s*(?:at\s+)?[0-9a-f]{1,4}:(?:0x)?[0-9a-f]{3,8}\b',
    'segmented address annotation': rb'(?m)(?://|/\*|^[ \t]*#(?!define\b|include\b|if\b|elif\b|endif\b|pragma\b))[^\n]*?(?<![\w.])[0-9]{1,2}:(?:0x)?[0-9a-f]{4,8}\b',
    'system code address annotation': rb'(?m)(?://|/\*|^[ \t]*#(?!define\b|include\b|if\b|elif\b|endif\b|pragma\b))(?![^\n]*\b(?:flags?|mask|HRESULT|error code)\b)[^\n]*\b(?:0x)?(?:BF[0-9a-f]|7F[0-9a-f]|BE[AB])(?!FFFFF\b)[0-9a-f]{5}\b',
    'named original address': rb'\b(?:KERNEL32|USER32|GDI32|SHELL32)(?:\.DLL)?\s+(?:at|@)\s+(?:0x)?[0-9a-f]{8}\b',
    'module location annotation': rb'\b[A-Z][A-Z0-9]*(?:\.(?:DLL|EXE|DRV))\s+(?:at\s+)?(?:0x[0-9a-f]{5,8}|[0-9a-f]{8})\b',
    'library code location annotation': rb'(?m)(?://|/\*|^[ \t]*#(?!define\b|include\b|if\b|elif\b|endif\b|pragma\b))(?![^\n]*\b(?:flags?|mask|HRESULT|error code|pseudo-handle|tokens?|native USER)\b)[^\n]*\b(?:0x)?(?:70|77|78|7E|7F)(?!F{6}\b)[0-9a-f]{6}\b',
    'original instruction claim': rb'(?:matches|follows|copies)\s+the\s+original\s+instruction\s+sequence',
    'original code evidence': rb'\b(?:original|Win98|Windows\s+98)\s+(?:code\s+)?disassembl(?:y|ies)',
    'disassembly provenance claim': rb'\b(?:reconstructed|derived|ported|copied)\s+from\s+(?:the\s+)?disassembl(?:y|ies)\b|\bsee\s+[^\n]{0,60}\bdisassembl(?:y|ies)\b',
    'original instruction excerpt': rb'(?m)(?://|/\*|^[ \t]*#(?!define\b|include\b|if\b|elif\b|endif\b|pragma\b))[^\n]*\boriginal\b[^\n]*\b(?:xor\s+eax|mov\s+[a-z]{2,3},|push\s+ebp|retf\s+0x)',
    'comparison log reference': rb'\b86Box[^\n]{0,100}\b(?:logs?|transcripts?)\b',
    'private bug report': rb'docs/bug[s]/|\bBUG[S]\.md\b',
}.items()}


PROSE_LOCATION = re.compile(
    r'(?<![\w.])[0-9]{1,2}:(?:0x)?[0-9a-f]{4,8}\b|'
    r'\b(?:0x)?(?:7[0-9a-e][0-9a-f]{6}|BF[0-9a-f]{6})\b', re.I)
C_PROSE = re.compile(
    r'R"([^\s()\\]{0,16})\(.*?\)\1"|"(?:\\.|[^"\\])*"|'
    r"'(?:\\.|[^'\\])*'|//[^\n]*|/\*.*?\*/", re.S)


def prose_locations(path, data):
    """Check annotations separately from executable addresses and constants."""
    try:
        text = data.decode('utf-8')
    except UnicodeDecodeError:
        return False
    prose = []
    if path.suffix == '.py':
        try:
            tree = ast.parse(text)
        except SyntaxError:
            return False
        for node in ast.walk(tree):
            if isinstance(node, (ast.Module, ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                doc = ast.get_docstring(node)
                if doc:
                    prose.append(doc)
    elif path.suffix in {'.c', '.cpp', '.h', '.hpp', '.inc', '.mm'}:
        prose = [m.group() for m in C_PROSE.finditer(text)
                 if m.group().startswith(('//', '/*'))]
    elif path.suffix == '.md':
        prose = [text]
    for block in prose:
        for line in block.splitlines():
            if re.search(r'\b(?:flags?|mask|HRESULT|error code|pseudo-handle|tokens?|native USER)\b', line, re.I):
                continue
            if PROSE_LOCATION.search(line):
                return True
    return False


COMMENT_DAMAGE = re.compile(
    r'^[.,;:](?:[ ,;:]*)(?=\s|$)|,,|(?<![\w)])\(\s*\)|'
    r'\w[ \t]+[.,](?=\s|$)')


def comment_prose_violations(path, relative, data):
    """Catch punctuation left behind by removed annotations, only in prose."""
    try:
        text = data.decode('utf-8')
    except UnicodeDecodeError:
        return []
    blocks = []
    if path.suffix == '.py':
        try:
            blocks.extend((token.start[0], token.string[1:])
                          for token in tokenize.generate_tokens(io.StringIO(text).readline)
                          if token.type == tokenize.COMMENT)
            tree = ast.parse(text)
            for node in ast.walk(tree):
                if isinstance(node, (ast.Module, ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                    doc = ast.get_docstring(node, clean=False)
                    if doc is not None:
                        blocks.append((node.body[0].lineno, doc))
        except (SyntaxError, tokenize.TokenError):
            return []
    elif path.suffix in {'.c', '.cpp', '.h', '.hpp', '.inc', '.mm'}:
        for match in C_PROSE.finditer(text):
            value = match.group()
            if value.startswith(('//', '/*')):
                blocks.append((text.count('\n', 0, match.start()) + 1,
                               value[2:-2] if value.startswith('/*') else value[2:]))
    elif path.suffix in {'.s', '.S'}:
        blocks = [(number, line.lstrip()[1:])
                  for number, line in enumerate(text.splitlines(), 1)
                  if line.lstrip().startswith('#')]
    problems = []
    for first, block in blocks:
        fenced = False
        for offset, line in enumerate(block.splitlines()):
            line = re.sub(r'^\s*\* ?', '', line).strip()
            if line.startswith('```'):
                fenced = not fenced
                continue
            if fenced:
                continue
            # Literal examples and function calls are not English punctuation.
            line = re.sub(r'`[^`]*`|"(?:\\.|[^"\\])*"', 'example', line)
            if COMMENT_DAMAGE.search(line):
                problems.append(f'{relative}:{first + offset}: broken comment prose')
    return problems


DOC_REFERENCE = re.compile(rb"\bdocs/[A-Za-z0-9_./-]+\.md\b")


def analysis_violations(path, relative, data):
    """Keep internal binary-analysis scripts and provenance out of releases."""
    problems = []
    script = path.suffix.lower() in {'.java', '.py', '.idc'}
    if script and (path.suffix.lower() == '.idc' or
                   re.search(r'(?:ghid[r]a|ida[_-]script|^Export(?:All|CommonControls|Dibeng|Gui|Winmine)\.java$)', path.name, re.I) or
                   re.search(rb'(?:ghid[r]a\.(?:app|program)|Ghid[r]aScript|analyzeHead[l]ess|'
                             rb'(?m:^\s*(?:from|import)\s+(?:ida[a-z_]*|id[c])\b))', data)):
        problems.append(relative + ': internal analysis script')
    if relative.startswith('LICENSES/'):
        return problems
    try:
        text = data.decode('utf-8')
    except UnicodeDecodeError:
        return problems
    # Compiler/JIT instruction decoders are legitimate. Reject prose about
    # analysing Windows binaries, in either word order and across line breaks.
    action = r'\b(?:decompi[l](?:e[ds]?|ing|ation)|disassemb[l](?:e[ds]?|ing|y|ies)|reverse[- ]engineer(?:ing|ed)?)\b'
    windows = (r'\b(?:Windows(?:\s+98)?|Win9[58]|original|USER(?:32)?|GDI(?:32)?|'
               r'KERNEL(?:32)?|DIBENG|WINMINE|[A-Z0-9_]+\.(?:DLL|EXE|DRV|VXD))\b')
    near = r'[\s\S]{0,160}?'
    blocks = [text]
    if path.suffix == '.py':
        try:
            tokens = list(tokenize.generate_tokens(io.StringIO(text).readline))
            blocks = []
            comments = []
            for token in tokens:
                if token.type == tokenize.COMMENT:
                    comments.append(token.string)
                elif token.type == tokenize.STRING:
                    blocks.append(token.string)
                elif token.type not in {tokenize.NL, tokenize.NEWLINE, tokenize.INDENT, tokenize.DEDENT}:
                    if comments:
                        blocks.append('\n'.join(comments))
                        comments = []
            if comments:
                blocks.append('\n'.join(comments))
        except (tokenize.TokenError, IndentationError):
            pass
    if any(re.search(action + near + windows + '|' + windows + near + action, block, re.I)
           for block in blocks):
        problems.append(relative + ': Windows binary analysis provenance')
    return problems


def entry_violations(relative, data, exists, symlink=False):
    """Check one tree entry by name and content, without touching the disk.

    data is None for a directory. exists(relative_path, directory_ok) tells
    whether a file (or, with directory_ok, also a directory) is in the tree.
    """
    path = PurePosixPath(relative)
    if symlink:
        return [relative + ': symbolic link']
    if data is not None and original_page(relative):
        return []
    found = []
    if data is not None:
        if len(data) > 2 * 1024 * 1024:
            found.append(relative + ': file exceeds source size limit')
        if (path.suffix.lower() in {'.exe', '.dll', '.dat', '.xz', '.zip', '.png', '.jpg', '.ppm', '.log', '.ttf', '.fon', '.nls', '.cab', '.dmp', '.state'}):
            found.append(relative + ': binary, snapshot or evidence file')
    content = relative.encode() + (b'\n' + data if data is not None else b'')
    if path.parts[0] == PART_NT:  # not from Neo98: its own style, with paths from its folder; only product keys
        return found + [relative + ': product key' for pattern in PATTERNS[5:] if pattern.search(content)]
    for line in content.splitlines():
        if b'Andreas ' + b'Horvath' in line and b'opyright' not in line:
            found.append(relative + ': personal name outside copyright notice')
    if data is not None:
        for match in sorted(set(DOC_REFERENCE.findall(content))):
            target = match.decode('ascii')
            if not any(exists(folder + target, False) for folder in ('', PART_9X + '/', PART_NT + '/')):
                found.append(f'{relative}: missing document link {target}')
    for index, pattern in enumerate(PATTERNS):
        if pattern.search(content):
            # Do not echo a possible secret into build logs.
            found.append(f'{relative}: forbidden pattern {index + 1}')
    if data is not None:
        found += analysis_violations(path, relative, data)
        found += comment_prose_violations(path, relative, data)
    for label, pattern in TRACE_PATTERNS.items():
        if pattern.search(content):
            found.append(f'{relative}: {label}')
    if data is not None and prose_locations(path, data):
        found.append(f'{relative}: code location in prose')
    if data is not None and path.suffix == '.md':
        text = data.decode('utf-8', errors='replace')
        for link in re.findall(r'\]\(([^)]+)\)', text):
            target = link.split('#', 1)[0]
            if not target or re.match(r'[a-z]+:', target):
                continue
            if not exists(posixpath.normpath(posixpath.join(str(path.parent), target)), True):
                found.append(relative + ': missing document link ' + target)
    return found


# Top-level entries a public checkout may contain.
TOP_LEVEL = {PART_9X, PART_NT, 'yesterdesk-shared', 'tools', 'LICENSES', '.github', '.githooks', 'COPYING', 'README.md', 'THIRD_PARTY.md',
             '.gitignore', '.gitattributes', '.coderabbit.yaml'}
PART_LEVEL = {'src', 'tools', 'fex', 'unicorn', 'docs', 'CMakeLists.txt', 'neo98.py', 'ARCHITECTURE.md', '.gitignore'}
# Raster formats a screenshot or extracted resource would use; own .ico/.svg icons are fine.
IMAGE_SUFFIXES = {'.png', '.jpg', '.jpeg', '.gif', '.bmp', '.webp', '.tif', '.tiff'}
# The original pages of Windows Update (its README.txt): Microsoft's, so no rule on our own text fits, but no programs.
ORIGINAL_PAGES = 'yesterdesk-9x/tools/yesterdesk/windows-update/pages/'
ORIGINAL_SUFFIXES = {'.htm', '.asp', '.js', '.css', '.gif', '.jpg', '.png', '.txt'}
BUILD_PARTS = {'__pycache__', '.pytest_cache', 'build', '.DS_Store', 'third_party'}
BUILD_SUFFIXES = {'.pyc', '.o', '.obj', '.dylib', '.so', '.a', '.lib'}


def git(root, *args, data=None):
    return subprocess.run(['git', '-C', str(root), *args], input=data, check=True,
                          capture_output=True).stdout


def original_page(relative):
    return relative.startswith(ORIGINAL_PAGES) and not relative.startswith(ORIGINAL_PAGES + 'unbranded/') and \
        PurePosixPath(relative).suffix.lower() in ORIGINAL_SUFFIXES


def path_violations(relative):
    """Rules about where a file lives, independent of its content."""
    path = PurePosixPath(relative)
    parts = path.parts
    found = []
    if parts[0] not in TOP_LEVEL or parts[0] == PART_9X and parts[1] not in PART_LEVEL:
        found.append(relative + ': not a public top-level entry')
    if parts[0] == '.github' and not (len(parts) == 3 and parts[1] in {'workflows', 'ISSUE_TEMPLATE'}
                                      and path.suffix in {'.yml', '.yaml'}):
        found.append(relative + ': only workflow files and issue forms belong in .github')
    if any(part in BUILD_PARTS for part in parts) or path.suffix in BUILD_SUFFIXES:
        found.append(relative + ': build product or cache')
    if path.suffix.lower() in IMAGE_SUFFIXES and not original_page(relative):
        found.append(relative + ': image')
    return found


class Tree:
    """Tracked files of the working tree or of the index."""

    def __init__(self, root, staged):
        self.root = Path(root)
        self.staged = staged
        self.modes = {}
        if staged:
            for record in git(root, 'ls-files', '-s', '-z').split(b'\0'):
                if record:
                    meta, name = record.split(b'\t', 1)
                    mode, sha, _stage = meta.split()
                    self.modes[name.decode()] = (mode.decode(), sha.decode())
        else:
            for name in git(root, 'ls-files', '-z').split(b'\0'):
                name = name.decode()
                if name and os.path.lexists(self.root / name):
                    self.modes[name] = None
        self.directories = set()
        for name in self.modes:
            parent = PurePosixPath(name).parent
            while str(parent) != '.':
                self.directories.add(str(parent))
                parent = parent.parent

    def exists(self, relative, directory_ok):
        return relative in self.modes or (directory_ok and relative in self.directories)

    def symlink(self, relative):
        if self.staged:
            return self.modes[relative][0] == '120000'
        return (self.root / relative).is_symlink()

    def read(self, names):
        """Yield (name, bytes) for regular files, reading blobs in one batch."""
        names = [n for n in names if not self.symlink(n)]
        if not self.staged:
            for name in names:
                yield name, (self.root / name).read_bytes()
            return
        if not names:
            return
        request = ''.join(self.modes[n][1] + '\n' for n in names).encode()
        output = git(self.root, 'cat-file', '--batch', data=request)
        offset = 0
        for name in names:
            header_end = output.index(b'\n', offset)
            _sha, _kind, size = output[offset:header_end].split()
            start = header_end + 1
            end = start + int(size)
            yield name, output[start:end]
            offset = end + 1


def check(root, staged=False, everything=True):
    root = Path(root)
    tree = Tree(root, staged)
    if staged and not everything:
        changed = git(root, 'diff', '--cached', '--name-only', '-z', '--diff-filter=ACMRT')
        names = sorted(n for n in changed.decode().split('\0') if n in tree.modes)
    else:
        names = sorted(tree.modes)
    found = []
    for name in names:
        found += path_violations(name)
        if tree.symlink(name):
            found += entry_violations(name, None, tree.exists, symlink=True)
    for name, data in tree.read(names):
        found += entry_violations(name, data, tree.exists)
    return names, found


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--staged', action='store_true', help='check the index instead of the working tree')
    parser.add_argument('--all', action='store_true', help='with --staged: check the whole index')
    parser.add_argument('--root', type=Path, default=TOOLS.parent)
    args = parser.parse_args()
    names, found = check(args.root, staged=args.staged, everything=args.all or not args.staged)
    for line in found:
        print(line)
    if found:
        print(f'Release check failed: {len(found)} findings in {len(names)} files.', file=sys.stderr)
        return 1
    print(f'Release check passed: {len(names)} files.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
