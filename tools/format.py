#!/usr/bin/env python3
"""Formats the code with clang-format, LLVM's style as it is (#5854).

usage: format.py [--check] [--base REF] [PATH...]

The style is the repository's .clang-format (`BasedOnStyle: LLVM`, nothing else), and .clang-format-ignore lists what
is left alone (the files the tools write, the third-party code). Every C, C++ and Objective-C++ file git has under
src/ and port/ is formatted in place, or only the PATHs given (files or folders).

--check writes nothing and fails (exit 1) on a file that isn't formatted, with what would change: CI's check, in
verify.yml's `format` job. --base REF checks only the files changed since REF (git diff --name-only REF).

The output depends on clang-format's version, so this one only runs the pinned one, VERSION: `pip install
clang-format==21.1.8` installs it on Windows, Linux and macOS (or set CLANG_FORMAT to its path).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VERSION = "21.1.8"
FOLDERS = ("src", "port")
EXTENSIONS = (".c", ".cpp", ".h", ".hpp", ".inl", ".mm")


def clang_format():
    """The path of the pinned clang-format, or exits with how to install it."""
    exe = os.environ.get("CLANG_FORMAT") or shutil.which("clang-format")
    found = None
    if exe:
        out = subprocess.run([exe, "--version"], capture_output=True, text=True).stdout
        match = re.search(r"clang-format version (\d+\.\d+\.\d+)", out)
        found = match.group(1) if match else out.strip()
        if found == VERSION:
            return exe
    sys.exit(f"format.py: needs clang-format {VERSION}" + (f" (found {found} at {exe})" if exe else "") +
             f": pip install clang-format=={VERSION}, or set CLANG_FORMAT to its path")


def files(paths, base):
    """The files to format: git's under src/ and port/ (or under PATHs), changed since base if given."""
    if base:
        cmd = ["git", "diff", "--name-only", "--diff-filter=d", base, "--"]
    else:
        cmd = ["git", "ls-files", "--"]
    cmd += paths or list(FOLDERS)
    names = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, check=True).stdout.splitlines()
    return [n for n in names if n.endswith(EXTENSIONS) and n.split("/")[0] in FOLDERS]


def contents(names):
    """{name: its bytes} of the files."""
    return {n: open(os.path.join(ROOT, n), "rb").read() for n in names}


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="write nothing, fail on an unformatted file")
    parser.add_argument("--base", metavar="REF", help="only the files changed since REF")
    parser.add_argument("paths", nargs="*", metavar="PATH", help="files or folders (default: src/ and port/)")
    args = parser.parse_args()
    exe = clang_format()
    paths = [os.path.relpath(os.path.abspath(p), ROOT).replace(os.sep, "/") for p in args.paths]
    names = files(paths, args.base)
    flags = ["--dry-run", "--Werror"] if args.check else ["-i"]
    violation = re.compile(r"^(\S+?):\d+:\d+: (?:error|warning): code should be clang-formatted", re.M)

    def run(batch):
        return subprocess.run([exe, "--style=file", *flags, *batch], cwd=ROOT, capture_output=True, text=True)

    def clang_format_all(names):
        """Runs clang-format over names, 50 at a time; (the files it reports unformatted, whether it failed)."""
        failed, errors = set(), False
        with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
            for result in pool.map(run, [names[i:i + 50] for i in range(0, len(names), 50)]):
                sys.stderr.write(result.stderr)
                found = violation.findall(result.stderr)
                failed.update(found)
                errors |= bool(result.returncode and not found)
        return failed, errors

    if args.check:
        failed, errors = clang_format_all(names)
        if errors:
            print("clang-format failed (above)")
            return 1
        if failed:
            print(f"{len(failed)} file(s) not formatted: python3 tools/format.py " + " ".join(sorted(failed)))
            return 1
        print(f"{len(names)} file(s) formatted")
        return 0
    # a second pass can still change a file that the first one changed (a trailing comment's alignment after a
    # wrapped line), so the changed files are formatted again until none changes
    for _ in range(5):
        before = contents(names)
        _, errors = clang_format_all(names)
        if errors:
            print("clang-format failed (above)")
            return 1
        after = contents(names)
        names = [n for n in names if before[n] != after[n]]
        if not names:
            return 0
    print("format.py: still changing after 5 passes: " + " ".join(names))
    return 1


if __name__ == "__main__":
    sys.exit(main())
