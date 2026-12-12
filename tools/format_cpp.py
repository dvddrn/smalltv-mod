#!/usr/bin/env python3
"""Run pinned LLVM formatting on explicitly selected C/C++ changes.

Default: staged/unstaged changes versus HEAD, plus untracked C/C++ files.
--base REF: changes since the merge base with REF, including the working tree.
--whole-file PATH...: explicit opt-in to formatting complete selected files.
Generated/vendor files follow .clang-format-ignore in every mode.
"""
import argparse
import difflib
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
EXTENSIONS = {'.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx'}


def run(command, **kwargs):
    return subprocess.run(command, cwd=ROOT, check=True, **kwargs)


def git(*args):
    return run(['git', *args], stdout=subprocess.PIPE).stdout


def names(output):
    return {name.decode('utf-8', errors='surrogateescape') for name in output.split(b'\0') if name}


def eligible(path):
    absolute = ROOT / path
    return (absolute.suffix.lower() in EXTENSIONS and absolute.is_file()
            and not absolute.is_symlink() and absolute.resolve().is_relative_to(ROOT))


def requested_paths(paths):
    result = set()
    for value in paths:
        literal = Path(value).absolute()
        if literal.is_symlink():
            raise ValueError(f'Symlinks are not formatted: {value}')
        absolute = literal.resolve()
        if not absolute.is_relative_to(ROOT):
            raise ValueError(f'Path must be inside the repository: {value}')
        if not absolute.is_file():
            raise ValueError(f'Expected a file, not a directory or missing path: {value}')
        result.add(absolute.relative_to(ROOT).as_posix())
    return result


def formatter_tools():
    directory = ROOT / '.venv-format' / 'bin'
    clang = directory / 'clang-format'
    integration = directory / 'git-clang-format'
    if not clang.is_file() or not integration.is_file():
        raise ValueError('Formatter is not installed. Run: make format-setup')
    requirements = (ROOT / 'tools' / 'requirements-format.txt').read_text()
    expected = re.search(r'^clang-format==([\d.]+)$', requirements, re.MULTILINE).group(1)
    actual = run([str(clang), '--version'], capture_output=True, text=True).stdout
    if not re.search(r'\bversion ' + re.escape(expected) + r'\b', actual):
        raise ValueError(f'Expected clang-format {expected}; run: make format-setup')
    return clang, integration


def format_complete_file(clang, path, check):
    absolute = ROOT / path
    original = absolute.read_bytes()
    result = run([str(clang), '--style=file', '--assume-filename=' + str(absolute)],
                 input=original, capture_output=True)
    if original == result.stdout:
        return False
    if check:
        print(''.join(difflib.unified_diff(
            original.decode().splitlines(keepends=True),
            result.stdout.decode().splitlines(keepends=True),
            fromfile='a/' + path, tofile='b/' + path)), end='')
    else:
        absolute.write_bytes(result.stdout)
        print('formatted:', path)
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Report differences; write nothing; exit 1 if needed')
    parser.add_argument('--base', metavar='REF', help='Compare against the merge base with this ref')
    parser.add_argument('--whole-file', action='store_true', help='Format whole files; requires explicit paths')
    parser.add_argument('paths', nargs='*', help='Optional file paths, relative to the current directory')
    args = parser.parse_args(argv)
    if args.whole_file and (not args.paths or args.base):
        parser.error('--whole-file requires explicit paths and cannot be combined with --base')
    try:
        requested = requested_paths(args.paths)
        base = git('merge-base', 'HEAD', args.base).decode().strip() if args.base else 'HEAD'
        changed = names(git('diff', '--name-only', '--diff-filter=ACMRT', '-z', base, '--'))
        untracked = names(git('ls-files', '--others', '--exclude-standard', '-z'))
        candidates = requested if args.whole_file else changed | untracked
        if requested:
            candidates &= requested
        candidates = sorted(path for path in candidates if eligible(path))
        if not candidates:
            print('No selected C/C++ changes to format.')
            return 0
        clang, integration = formatter_tools()
        # Ask clang-format itself to interpret its ignore file. Do not duplicate
        # those patterns in Python or let generated headers slip into Git mode.
        ignored = run([str(clang), '--list-ignored', *candidates],
                      capture_output=True, text=True).stdout.splitlines()
        selected = sorted(set(candidates) - set(ignored))
        if not selected:
            print('Selected files are excluded by .clang-format-ignore.')
            return 0
        complete = set(selected) if args.whole_file else set(selected) & untracked
        tracked = sorted(set(selected) - complete)
        needs_formatting = False
        if tracked:
            command = [str(integration), '--binary', str(clang), '--style=file', '--force']
            if args.check:
                command.append('--diff')
            result = subprocess.run([*command, base, '--', *tracked], cwd=ROOT)
            # LLVM returns 1 for both a displayed diff and successfully applied
            # formatting. Normalize applied formatting to successful exit 0.
            if result.returncode not in (0, 1):
                return result.returncode
            needs_formatting = result.returncode == 1
        for path in sorted(complete):
            needs_formatting |= format_complete_file(clang, path, args.check)
        return int(args.check and needs_formatting)
    except (ValueError, subprocess.CalledProcessError) as error:
        print(f'format-cpp: {error}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
