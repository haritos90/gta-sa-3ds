#!/usr/bin/env python3
"""Runs clang-tidy over the code with the repository's .clang-tidy (#5854, phase 4).

usage: tidy.py -p BUILD [--jobs N] [--fix] [PATH...]

BUILD is a CMake build folder of the Linux port (port/linux), for its compile_commands.json. Every unit of src/ and
port/ that it compiles is checked (or only those under the PATHs given), but the ones .clang-format-ignore lists (the
files the tools write) and the third-party code; a unit's "-w" is dropped, so the renderer's units are checked too.
A finding in a header under src/ or port/ is reported once, wherever it's included from. It exits 1 on any finding:
the `static-analysis` job of gates.

The modernize checks (nullptr, using, override) aren't taken in a header that a C unit includes too (RenderWare's): C
has neither, so those headers keep NULL and typedef. Which headers those are comes from the build's depfiles, so the
build has to have run.

--fix applies the checks' fixes (one unit at a time, so that two units sharing a header can't fix it twice).

clang-tidy's findings change from one version to the next, so this runs only the pinned one, VERSION, as clang's
own: nixpkgs' clang-tools of the nix shell's pin (`nix-shell nix/linux-port-shell.nix --arg tidy true`), or set
CLANG_TIDY to that version's path. CONTRIBUTING.md's "Code style" has the rules and what's left out, and why.
"""
import argparse
import fnmatch
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VERSION = "21.1.8"
FOLDERS = ("src/", "port/")
DIAGNOSTIC = re.compile(r"^(/[^:]+):(\d+):(\d+): (warning|error): (.*?) \[([^\]]+)\]$")


def clang_tidy():
    """The path of the pinned clang-tidy, or exits with how to get it."""
    exe = os.environ.get("CLANG_TIDY") or shutil.which("clang-tidy")
    found = None
    if exe:
        out = subprocess.run([exe, "--version"], capture_output=True, text=True).stdout
        match = re.search(r"LLVM version (\d+\.\d+\.\d+)", out)
        found = match.group(1) if match else out.strip()
        if found == VERSION:
            return exe
    sys.exit(f"tidy.py: needs clang-tidy {VERSION}" + (f" (found {found} at {exe})" if exe else "") +
             ": nix-shell nix/linux-port-shell.nix --arg tidy true, or set CLANG_TIDY to its path")


def ignored():
    """.clang-format-ignore's patterns: the generated files and the third-party code."""
    patterns = []
    with open(os.path.join(ROOT, ".clang-format-ignore")) as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#"):
                patterns.append(line)
    return patterns


def left_out(rel, patterns):
    return (not rel.startswith(FOLDERS) or "/thirdparty/" in "/" + rel or
            any(fnmatch.fnmatch(rel, p) for p in patterns))


def units(build, paths, patterns):
    """The units to check and a compile database of them without "-w", written into the build folder."""
    with open(os.path.join(build, "compile_commands.json")) as f:
        entries = json.load(f)
    database, seen = [], set()
    for entry in entries:
        path = os.path.normpath(os.path.join(entry["directory"], entry["file"]))
        rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
        arguments = entry.get("arguments") or shlex.split(entry["command"])
        # compile-report.py's platform units, which the port doesn't link (CMake's gtasa_survey target)
        if left_out(rel, patterns) or rel in seen or any("gtasa_survey" in a for a in arguments):
            continue
        if paths and not any(rel == p or rel.startswith(p.rstrip("/") + "/") for p in paths):
            continue
        seen.add(rel)
        database.append({"directory": entry["directory"], "file": path,
                         "arguments": [a for a in arguments if a != "-w"]})
    folder = os.path.join(build, "tidy")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "compile_commands.json"), "w") as f:
        json.dump(database, f)
    return folder, [e["file"] for e in database]


def c_headers(build, patterns):
    """The headers of src/ and port/ that a C unit includes (from the build's depfiles)."""
    with open(os.path.join(build, "compile_commands.json")) as f:
        entries = json.load(f)
    headers = set()
    for entry in entries:
        arguments = entry.get("arguments") or shlex.split(entry["command"])
        if not arguments or os.path.basename(arguments[0]) not in ("clang", "cc", "gcc") or "output" not in entry:
            continue
        depfile = os.path.join(entry["directory"], entry["output"] + ".d")
        if not os.path.exists(depfile):
            continue
        with open(depfile, errors="replace") as f:
            for word in f.read().replace("\\\n", " ").split():
                if word.endswith((".h", ".hpp", ".inl")):
                    rel = os.path.relpath(os.path.normpath(os.path.join(entry["directory"], word)), ROOT)
                    headers.add(rel.replace(os.sep, "/"))
    return headers


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("-p", dest="build", required=True, help="the port's CMake build folder")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--fix", action="store_true", help="apply the fixes")
    parser.add_argument("paths", nargs="*", metavar="PATH", help="files or folders (default: src/ and port/)")
    args = parser.parse_args()
    exe = clang_tidy()
    patterns = ignored()
    paths = [os.path.relpath(os.path.abspath(p), ROOT).replace(os.sep, "/") for p in args.paths]
    database, files = units(os.path.abspath(args.build), paths, patterns)
    shared = c_headers(os.path.abspath(args.build), patterns)
    if not files:
        sys.exit("tidy.py: no unit to check (is the build folder configured?)")

    def run(path):
        command = [exe, "-p", database, "--quiet"] + (["--fix"] if args.fix else []) + [path]
        return path, subprocess.run(command, cwd=ROOT, capture_output=True, text=True, errors="replace")

    findings, failed = {}, []
    with ThreadPoolExecutor(max_workers=1 if args.fix else args.jobs) as pool:
        for path, result in pool.map(run, files):
            reported = False
            for line in result.stdout.splitlines():
                match = DIAGNOSTIC.match(line)
                if not match:
                    continue
                reported = True
                rel = os.path.relpath(os.path.normpath(match.group(1)), ROOT).replace(os.sep, "/")
                if left_out(rel, patterns):
                    continue
                check = match.group(6).split(",")[0]
                if check.startswith("modernize-") and rel in shared:
                    continue
                key = (rel, int(match.group(2)), int(match.group(3)), check)
                findings.setdefault(key, match.group(5))
            if result.returncode and not reported:
                failed.append((path, (result.stderr or result.stdout).strip()[-2000:]))
    for (rel, line, column, check), message in sorted(findings.items()):
        print(f"{rel}:{line}:{column}: {message} [{check}]")
    for path, text in failed:
        print(f"{os.path.relpath(path, ROOT)}: clang-tidy failed\n{text}")
    if findings or failed:
        print(f"{len(findings)} finding(s) in {len(files)} unit(s)" + (f", {len(failed)} unit(s) failed" if failed else "") +
              ": fix them, or where the code is right, say why next to a NOLINT (CONTRIBUTING.md, Code style)")
        return 1
    print(f"{len(files)} unit(s): no finding")
    return 0


if __name__ == "__main__":
    sys.exit(main())
