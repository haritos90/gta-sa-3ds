#!/usr/bin/env python3
"""Check a release version, its candidate draft and its package before publishing.

usage: release-package.py COMMAND [options]

version    compare the tag with port/3ds/VERSION, or name the candidate's
           version when --tag is empty, and print version=, commit=, draft=
           and previous=, the highest version tag below it
notes      check .github/release-notes.md against the updater panel's limits
           and against the notes of every earlier version tag
candidate  look for the version's draft in a list of releases and print found=
           and release_id=; a new candidate requires that no release exists
notices    build THIRD-PARTY-NOTICES.txt with the verbatim licence texts of
           every library bundled into the 3DS release
verify     check the files of a package: names, SHA256SUMS, licence notices,
           embedded version, commit, production config and absence of test code

The list of releases holds one JSON object per line with the id, tag_name,
draft, target_commitish and assets fields of the GitHub API.
"""

import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
VERSION_FILE = Path("port/3ds/VERSION")
NOTES_FILE = Path(".github/release-notes.md")
# The updater panel shows 9 wrapped lines of 276 pixels from a 511-byte text.
NOTES_LINES = 7
NOTES_COLUMNS = 46
NOTES_BYTES = 320
SUMS_NAME = "SHA256SUMS"
NOTICES_NAME = "THIRD-PARTY-NOTICES.txt"
PRODUCTION_CONFIG = "gtasa-cfg:lto=1,harness=0,counters=0,diag=0,reports=0,grant=0,rdebug=0"
FORBIDDEN_RELEASE_MARKERS = (
    "PortTestHarnessInit",
    "PortTestHarnessTickPlaying",
    "PortTestHarnessApplyInput",
    "PortTestInput",
    "PortOldModel",
    "PortTestQueue",
    "test_harness_3ds.cpp",
    "test_queue_3ds.cpp",
    "test_queue_system_3ds.c",
    "input_script_3ds.cpp",
    "diag_hud_3ds.cpp",
    "etc1_bench_3ds.cpp",
    "shot_writer_3ds.cpp",
    "sound_dump_3ds.cpp",
)
# Fixed order keeps generated notice files deterministic across builds.
BUNDLED_NOTICES = (
    ("OpenDSP v1.3.1 (BSD-2-Clause)", Path("thirdparty/opendsp/LICENSE"), None, None),
    ("libogg 1.3.6 (BSD-3-Clause)", Path("thirdparty/libogg-1.3.6/COPYING"), None, None),
    ("libvorbis 1.3.7 (BSD-3-Clause)", Path("thirdparty/libvorbis-1.3.7/COPYING"), None, None),
    (
        "zlib 1.1.3 (zlib License)",
        Path("thirdparty/zlib-1.1.3/README"),
        "Copyright notice:",
        "jloup@gzip.org          madler@alumni.caltech.edu",
    ),
    ("libpng 1.0.12 (libpng License)", Path("thirdparty/libpng-1.0.12/LICENSE"), None, None),
    (
        "jpeg-6b (IJG License)",
        Path("thirdparty/jpeg-6b/README"),
        "LEGAL ISSUES",
        "assumed by the product vendor.",
    ),
    (
        "dr_mp3 0.7.5 (Unlicense / MIT-0, with minimp3 CC0)",
        Path("thirdparty/dr_mp3/dr_mp3.h"),
        "This software is available as a choice of the following licenses.",
        "See <http://creativecommons.org/publicdomain/zero/1.0/>.",
    ),
    (
        "rg_etc1 1.04 (zlib License)",
        Path("thirdparty/rg_etc1/rg_etc1.h"),
        "rg_etc1 uses the ZLIB license:",
        "3. This notice may not be removed or altered from any source distribution.",
    ),
    ("SilentPatch fixes (MIT License)", Path("thirdparty/silentpatch/LICENSE"), None, None),
)
MBEDTLS_NOTICE_TITLE = "Mbed TLS (Apache-2.0 OR GPL-2.0-or-later)"
TOOLCHAIN_NOTICE_TEXT = (
    "This binary also links the following libraries provided by the pinned devkitARM\n"
    "container toolchain (see the release workflow for the exact image digest):\n"
    "- libctru (devkitPro, zlib License)\n"
    "- citro3d (devkitPro, zlib License)\n"
    "- newlib (BSD/MIT/Red Hat notices per upstream newlib distribution)\n"
    "- libgcc and libstdc++ (GPL-3.0 with GCC Runtime Library Exception)\n"
)
SEMVER_RE = re.compile(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?")
COMMIT_RE = re.compile(r"[0-9a-f]{40}")
# The build embeds at least this many digits of the commit.
BUILD_ID_DIGITS = 9


class ReleaseError(Exception):
    """A reason not to publish."""


def git(root, *arguments):
    result = subprocess.run(["git", "-C", str(root), *arguments], capture_output=True, check=False)
    if result.returncode:
        raise ReleaseError(f"git {arguments[0]} failed: {result.stderr.decode(errors='replace').strip()}")
    return result.stdout


def file_version(root):
    text = (Path(root) / VERSION_FILE).read_text(encoding="utf-8").strip()
    if not SEMVER_RE.fullmatch(text):
        raise ReleaseError(f"{VERSION_FILE} holds {text!r}, expected MAJOR.MINOR.PATCH with an optional -suffix")
    return "v" + text


def require_file_version(root, version):
    expected = file_version(root)
    if version != expected:
        raise ReleaseError(f"version {version!r} does not match {VERSION_FILE} ({expected!r})")


def package_names(version):
    base = f"gtasa-3ds-{version}"
    return [f"{base}.cia", f"{base}-cia-qr.png", f"{base}.elf", f"{base}.map"]


def release_asset_names(version):
    return package_names(version) + [NOTICES_NAME]


def read_notice_text(path, start_marker=None, end_marker=None):
    path = Path(path)
    if not path.is_file():
        raise ReleaseError(f"licence file is missing: {path}")
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    if start_marker is not None:
        start = text.find(start_marker)
        if start < 0:
            raise ReleaseError(f"missing start marker {start_marker!r} in {path}")
        text = text[start:]
    if end_marker is not None:
        end = text.find(end_marker)
        if end < 0:
            raise ReleaseError(f"missing end marker {end_marker!r} in {path}")
        text = text[:end + len(end_marker)]
    text = text.strip()
    if not text:
        raise ReleaseError(f"licence text is empty: {path}")
    return text


def build_notices(root, mbedtls_license):
    root = Path(root)
    sections = [
        "Third-Party Software Notices — Grand Theft Auto: San Andreas (New Nintendo 3DS)\n"
        "\n"
        "This release bundles or links the following third-party components.\n"
        "Their verbatim licence and copyright notices follow.\n"
    ]
    for title, rel_path, start_marker, end_marker in BUNDLED_NOTICES:
        body = read_notice_text(root / rel_path, start_marker, end_marker)
        bar = "=" * len(title)
        sections.append(f"{title}\n{bar}\n\n{body}\n")
    mbedtls_body = read_notice_text(mbedtls_license)
    bar = "=" * len(MBEDTLS_NOTICE_TITLE)
    sections.append(f"{MBEDTLS_NOTICE_TITLE}\n{bar}\n\n{mbedtls_body}\n")
    toolchain_title = "Toolchain Libraries"
    sections.append(f"{toolchain_title}\n{'=' * len(toolchain_title)}\n\n{TOOLCHAIN_NOTICE_TEXT}")
    return "\n".join(sections)


def verify_notices(path):
    path = Path(path)
    text = path.read_text(encoding="utf-8")
    if not text.strip():
        raise ReleaseError(f"{NOTICES_NAME} is empty")
    required = [title for title, _, _, _ in BUNDLED_NOTICES] + [MBEDTLS_NOTICE_TITLE, "Toolchain Libraries"]
    for title in required:
        if title not in text:
            raise ReleaseError(f"{NOTICES_NAME} is missing section {title!r}")
    if "Independent JPEG Group" not in text:
        raise ReleaseError(f"{NOTICES_NAME} is missing the IJG acknowledgement")


def release_version(root, tag):
    """Return the version to release; an empty tag asks for a candidate's version."""
    version = file_version(root)
    if tag:
        require_file_version(root, tag)
    elif git(root, "tag", "--list", version).strip():
        raise ReleaseError(f"{version} is already tagged: raise {VERSION_FILE} before building a candidate")
    return version


def version_key(tag):
    # SemVer precedence: a suffix sorts before its release, numeric parts by value
    major, minor, patch, suffix = SEMVER_RE.fullmatch(tag[1:]).groups()
    parts = [(0, int(part), "") if part.isdigit() else (1, 0, part) for part in suffix.split(".")] if suffix else []
    return int(major), int(minor), int(patch), not suffix, parts


def earlier_tags(root, version):
    """Return the version tags below a version, highest first and whatever their ancestry."""
    tags = [tag for tag in git(root, "tag", "--list", "v*").decode().split() if SEMVER_RE.fullmatch(tag[1:])]
    return sorted((tag for tag in tags if version_key(tag) < version_key(version)), key=version_key, reverse=True)


def notes_problems(data):
    """Return every way the release notes break the limits of the updater panel."""
    problems = []
    lines = data.decode("latin-1").removesuffix("\n").split("\n")
    if len(data) > NOTES_BYTES:
        problems.append(f"{len(data)} bytes, at most {NOTES_BYTES} fit")
    if len(lines) > NOTES_LINES:
        problems.append(f"{len(lines)} lines, at most {NOTES_LINES} fit")
    for number, line in enumerate(lines, 1):
        if not re.fullmatch(r"- \S(.*\S)?", line):
            problems.append(f"line {number} is not a '- ' bullet")
        if len(line) > NOTES_COLUMNS:
            problems.append(f"line {number} has {len(line)} characters, at most {NOTES_COLUMNS} fit")
        if not re.fullmatch(r"[ -~]*", line):
            problems.append(f"line {number} is not plain ASCII")
    return problems


def check_notes(root, version):
    data = (Path(root) / NOTES_FILE).read_bytes()
    problems = notes_problems(data)
    if problems:
        raise ReleaseError(f"{NOTES_FILE}: {'; '.join(problems)}")
    # A release cut from a side branch can leave the notes of an older one here.
    for tag in earlier_tags(root, version):
        if git(root, "ls-tree", "--name-only", tag, "--", str(NOTES_FILE)) \
                and git(root, "show", f"{tag}:{NOTES_FILE}") == data:
            raise ReleaseError(f"{NOTES_FILE} still holds the notes of {tag}: rewrite it for {version}")


def read_releases(path):
    lines = Path(path).read_text(encoding="utf-8").splitlines()
    return [json.loads(line) for line in lines if line.strip()]


def find_candidate(releases, version, commit, new):
    """Return the version's draft, or None when no release of that version exists."""
    found = [release for release in releases if release["tag_name"] == version]
    if not found:
        return None
    if new:
        raise ReleaseError(f"a release or draft of {version} exists already: delete the draft to build a new candidate")
    if len(found) > 1:
        raise ReleaseError(f"{len(found)} releases of {version} exist: keep only the tested draft")
    release = found[0]
    if not release["draft"]:
        raise ReleaseError(f"{version} is already published")
    if release["target_commitish"] != commit:
        raise ReleaseError(f"the draft of {version} was built from {release['target_commitish']}, the tag is {commit}")
    names = sorted(asset["name"] for asset in release["assets"])
    expected = sorted(release_asset_names(version) + [SUMS_NAME])
    if names != expected:
        raise ReleaseError(f"the draft of {version} holds {names}, expected {expected}")
    return release


def read_sums(path):
    sums = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64}) [ *](\S+)", line)
        if not match or match.group(2) in sums:
            raise ReleaseError(f"{SUMS_NAME} has an unexpected line: {line!r}")
        sums[match.group(2)] = match.group(1)
    return sums


def load_cia_version():
    tool = Path(__file__).resolve().with_name("cia-version.py")
    spec = importlib.util.spec_from_file_location("gtasa_cia_version", tool)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


CIA_VERSION = load_cia_version()


def title_version(version):
    """Return the CIA title version of a release: its MAJOR.MINOR.PATCH."""
    try:
        return CIA_VERSION.pack_version(".".join(SEMVER_RE.fullmatch(version[1:]).groups()[:3]))
    except CIA_VERSION.VersionError as error:
        raise ReleaseError(str(error)) from error


def read_cia_versions(path):
    try:
        return CIA_VERSION.read_versions(Path(path).read_bytes())
    except CIA_VERSION.VersionError as error:
        raise ReleaseError(f"{Path(path).name}: {error}") from error


def elf32_symbol_names(data):
    """Return symbol names from ELF32 symbol tables, ignoring debug sections."""
    if len(data) < 52 or data[:6] != b"\x7fELF\x01\x01":
        return None
    e_shoff = struct.unpack_from("<I", data, 32)[0]
    e_shentsize, e_shnum = struct.unpack_from("<HH", data, 46)
    if e_shoff == 0 or e_shnum == 0 or e_shentsize < 40 or e_shoff + e_shnum * e_shentsize > len(data):
        return None
    sections = [
        struct.unpack_from("<10I", data, e_shoff + idx * e_shentsize)
        for idx in range(e_shnum)
    ]
    saw_symtab = False
    names = []
    for sh in sections:
        sh_type, _, _, sh_offset, sh_size, sh_link, _, _, sh_entsize = sh[1:]
        if sh_type not in (2, 11) or sh_entsize < 16 or sh_link >= len(sections):
            continue
        strtab = sections[sh_link]
        str_off, str_size = strtab[4], strtab[5]
        str_end = str_off + str_size
        if sh_offset + sh_size > len(data) or str_end > len(data):
            continue
        saw_symtab = True
        for pos in range(sh_offset, sh_offset + sh_size - 15, sh_entsize):
            st_name = struct.unpack_from("<I", data, pos)[0]
            if st_name == 0 or str_off + st_name >= str_end:
                continue
            end = data.find(b"\0", str_off + st_name, str_end)
            if end < 0:
                end = str_end
            names.append(data[str_off + st_name:end].decode("utf-8", errors="replace"))
    return names if saw_symtab else None


def verify_package(directory, version, commit):
    directory = Path(directory)
    pkg_names = package_names(version)
    asset_names = release_asset_names(version)
    present = sorted(path.name for path in directory.iterdir())
    if present != sorted(asset_names + [SUMS_NAME]):
        raise ReleaseError(f"the package holds {present}, expected {sorted(asset_names + [SUMS_NAME])}")
    sums = read_sums(directory / SUMS_NAME)
    if sorted(sums) != sorted(asset_names):
        raise ReleaseError(f"{SUMS_NAME} lists {sorted(sums)}, expected {sorted(asset_names)}")
    for name in asset_names:
        data = (directory / name).read_bytes()
        if not data:
            raise ReleaseError(f"{name} is empty")
        if hashlib.sha256(data).hexdigest() != sums[name]:
            raise ReleaseError(f"{name} does not match {SUMS_NAME}")
    verify_notices(directory / NOTICES_NAME)
    wanted = title_version(version)
    for part, embedded in zip(("ticket", "title metadata"), read_cia_versions(directory / pkg_names[0])):
        if embedded != wanted:
            raise ReleaseError(f"{pkg_names[0]} carries title version {embedded} in its {part}, {version} needs {wanted}")
    # The CIA compresses its code, so version, commit and config are read from the ELF.
    code = (directory / pkg_names[2]).read_bytes()
    link_map = (directory / pkg_names[3]).read_bytes()
    if version[1:].encode() + b"\0" not in code:
        raise ReleaseError(f"{pkg_names[2]} does not embed version {version[1:]}")
    # A build with uncommitted changes ends its commit in "+" and fails here.
    if not any(commit[:digits].encode() + b"\0" in code for digits in range(BUILD_ID_DIGITS, len(commit) + 1)):
        raise ReleaseError(f"{pkg_names[2]} was not built from commit {commit}")
    if PRODUCTION_CONFIG.encode() + b"\0" not in code:
        raise ReleaseError(f"{pkg_names[2]} does not embed the production build configuration")
    symbols = elf32_symbol_names(code)
    for marker in FORBIDDEN_RELEASE_MARKERS:
        encoded = marker.encode()
        if symbols is None:
            if encoded in code:
                raise ReleaseError(f"{pkg_names[2]} contains forbidden test symbol or marker {marker!r}")
        else:
            if any(marker in sym for sym in symbols):
                raise ReleaseError(f"{pkg_names[2]} contains forbidden test symbol or marker {marker!r}")
        if encoded in link_map:
            raise ReleaseError(f"{pkg_names[3]} contains forbidden test symbol or marker {marker!r}")


def commit_text(text):
    if not COMMIT_RE.fullmatch(text):
        raise argparse.ArgumentTypeError(f"{text!r} is not a full commit hash")
    return text


def parse_args(arguments):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", type=Path, default=ROOT, help="checkout of the release commit")
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("version")
    command.add_argument("--tag", default="", help="pushed tag; empty for a release candidate")
    command = commands.add_parser("notes")
    command.add_argument("--version", required=True)
    command = commands.add_parser("candidate")
    command.add_argument("--releases", type=Path, required=True, help="list of releases, one JSON object per line")
    command.add_argument("--version", required=True)
    command.add_argument("--commit", type=commit_text, required=True)
    command.add_argument("--new", action="store_true", help="fail when a release of the version exists")
    command.add_argument("--assets", type=Path, help="write the draft's asset ids and names to this file")
    command = commands.add_parser("notices")
    command.add_argument("--out", type=Path, required=True, help="output THIRD-PARTY-NOTICES.txt path")
    command.add_argument("--mbedtls-license", type=Path, required=True, help="path to the linked Mbed TLS LICENSE file")
    command = commands.add_parser("verify")
    command.add_argument("--dir", type=Path, required=True)
    command.add_argument("--version", required=True)
    command.add_argument("--commit", type=commit_text, required=True)
    return parser.parse_args(arguments)


def run(options):
    if options.command == "version":
        version = release_version(options.root, options.tag)
        commit = git(options.root, "rev-parse", "HEAD").decode().strip()
        previous = next(iter(earlier_tags(options.root, version)), "")
        print(f"version={version}\ncommit={commit}\ndraft={'false' if options.tag else 'true'}\nprevious={previous}")
        return
    if options.command == "notices":
        text = build_notices(options.root, options.mbedtls_license)
        options.out.parent.mkdir(parents=True, exist_ok=True)
        options.out.write_text(text, encoding="utf-8", newline="\n")
        verify_notices(options.out)
        print(f"OK: {options.out} ({len(text.encode('utf-8'))} bytes)")
        return
    require_file_version(options.root, options.version)
    if options.command == "notes":
        check_notes(options.root, options.version)
        print(f"OK: {NOTES_FILE}")
    elif options.command == "candidate":
        release = find_candidate(read_releases(options.releases), options.version, options.commit, options.new)
        if release and options.assets:
            rows = [f"{asset['id']} {asset['name']}\n" for asset in release["assets"]]
            options.assets.write_text("".join(rows), encoding="utf-8")
        print(f"found={'true' if release else 'false'}\nrelease_id={release['id'] if release else ''}")
    else:
        verify_package(options.dir, options.version, options.commit)
        print(f"OK: {options.version} from {options.commit}")


def main(arguments=None):
    options = parse_args(arguments)
    try:
        run(options)
    except (ReleaseError, OSError) as error:
        print(f"::error::{error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
