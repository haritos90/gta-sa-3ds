#!/usr/bin/env python3
"""Writes and checks the PS2 asset set's tables (#5949): what the game knows of PC 1.0's map and of the PS2 disc's files
without having them on disk.

usage: ps2-tables.py pc --game DIR       write assets/data/pc-map.txt (PC 1.0's text files from sa_data_files' base,
                                          its images' directories and streamed IPLs from DIR, a PC 1.0 game folder)
       ps2-tables.py disc --disc DIR     write src/Game/Core/PS2DiscFiles.h from the player's own PS2 disc (PAL
                                          SLES-52541 v1.03, its top folder)
       ps2-tables.py --check             assets/data/pc-map.txt is what PC 1.0's text files give (CI: no game files)

**assets/data/pc-map.txt** (shipped in every release, read by the game only with the PS2 asset set): PC 1.0's names,
ids, positions and draw distances, nothing else (no geometry, no textures; the user's decision of 2026-12-26). The
player's PC files may have been overwritten by the disc's, so the game takes PC's map from here:
- `model <id> <name> <draw distance or ->`: every model of PC's IDEs (default.dat's, then gta.dat's). The PS2's models
  take PC's draw distance where theirs is shorter; the saves translate model ids by name.
- `ipl <slot> <name>`: PC's IPL slots, as CIplStore numbers them: "generic", then each IPL of gta3.img's directory and
  then gta_int.img's, in their order.
- `building <index> <name> <x> <y> <z>` and `dummy ...`: the building and dummy pools' entities of the text IPLs (gta.dat's
  order), at the pool index PC's LoadLevel gives each: the next free slot, one more skipped after a text IPL whose
  streamed IPLs (SetupRelatedIpls, loaded and removed at once) had a building (a dummy) in them, as CPool::New's
  pre-increment from the lowest freed slot leaves one. A model in object.dat is a dummy (CDummyObject).
- `streams <text IPL> <buildings 0/1> <dummies 0/1>`: whether a text IPL's streamed IPLs have buildings and dummies, from
  the images: the part --check can't rebuild with no game files, so it's taken from the file as it is.

**tests/saves/ps2-map.txt** (disc): the PS2's model names and ids of default.dat's IDEs, of DATA/MAPS/GENERIC and every
id under 2000 (the pickups' and the generic objects' models: weapons, the collectables), and its IPL slots: the PS2 side of the save translation's test with no game
files (tools/save-roundtrip.py codec --ps2).

**src/Game/Core/PS2DiscFiles.h**: the disc's files the asset set checks, as SHA-1s (no content): gta_int.img's signature
(size, entries, directory) and each map file gta.dat names, with whether PC 1.0's has other bytes.
"""
import argparse
import hashlib
import os
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = os.path.join(ROOT, "datafiles", "sources")
BASE_COMMIT = os.path.join(ROOT, "datafiles", "base-commit")
PC_MAP = os.path.join(ROOT, "assets", "data", "pc-map.txt")
DISC_FILES = os.path.join(ROOT, "src", "Game", "Core", "PS2DiscFiles.h")
PS2_TEST_MAP = os.path.join(ROOT, "tests", "saves", "ps2-map.txt")
# the map files the asset set keeps as PC's (PS2Assets.cpp's kKeptMapFiles)
KEPT = {"OCCLUSF.IPL", "OCCLUVEG.IPL", "OCCLULA.IPL", "OCCLUINT.IPL", "OCCLU.IPL", "TUNNELS.IPL", "AUDIOZON.IPL",
        "SEABED.IPL"}
SECTIONS = ("objs", "tobj", "anim", "weap", "hier", "cars", "peds", "txdp", "path", "2dfx", "inst", "cull", "grge",
            "enex", "pick", "jump", "tcyc", "auzo", "mult", "cars", "occl", "zone")


def base_commit():
    for line in open(BASE_COMMIT, encoding="utf-8"):
        line = line.strip()
        if line and not line.startswith("#"):
            return line
    sys.exit(f"no commit in {BASE_COMMIT}")


class Base:
    """PC 1.0's text files, from sa_data_files' base commit (git objects only), found by any case."""

    def __init__(self):
        commit = base_commit()
        out = subprocess.run(["git", "-C", SOURCES, "ls-tree", "-r", "-z", commit], capture_output=True, check=True)
        self.blobs = {}
        for entry in out.stdout.split(b"\0"):
            if entry:
                meta, path = entry.split(b"\t", 1)
                self.blobs[path.decode().upper().replace("\\", "/")] = meta.split()[2].decode()

    def read(self, path):
        blob = self.blobs.get(path.upper().replace("\\", "/"))
        if blob is None:
            return None
        return subprocess.run(["git", "-C", SOURCES, "cat-file", "blob", blob], capture_output=True,
                              check=True).stdout


def lines(data):
    """The game's LoadLine: commas and control characters as spaces, leading spaces dropped."""
    for raw in data.decode("latin-1").splitlines():
        line = "".join(" " if (c < " " or c == ",") else c for c in raw).strip()
        if line and not line.startswith("#"):
            yield line


def dat_lines(base, name, kind):
    return [line[len(kind) + 1:].strip() for line in lines(base.read(name)) if line.startswith(kind + " ")]


def read_ides(base):
    """{id: (name, draw distance or None)} of default.dat's and gta.dat's IDEs, as the game loads them."""
    models = {}
    for ide in dat_lines(base, "data/default.dat", "IDE") + dat_lines(base, "data/gta.dat", "IDE"):
        data = base.read(ide)
        if data is None:
            sys.exit(f"{ide}: not in sa_data_files' base")
        section = None
        for line in lines(data):
            if section is None:
                section = line[:4]
                continue
            if line.startswith("end"):
                section = None
                continue
            fields = line.split()
            if section not in ("objs", "tobj", "anim", "weap", "hier", "cars", "peds") or not fields[0].isdigit():
                continue
            distance = None
            if section in ("objs", "tobj"):
                # LoadObject's two forms: id name txd distance flags (a distance of 4 or more), else id name txd
                # count distance...
                try:
                    distance = fields[3] if float(fields[3]) >= 4.0 else fields[4]
                except (ValueError, IndexError):
                    distance = None
            elif section == "anim":
                distance = fields[4]
            models.setdefault(int(fields[0]), (fields[1], distance))
    return models


def object_names(base):
    names = set()
    for raw in base.read("data/object.dat").decode("latin-1").splitlines():
        line = raw.strip()
        if not line or line[0] in ";*#":
            continue
        names.add(line.replace(",", " ").split()[0].upper())
    return names


def img_entries(path):
    with open(path, "rb") as f:
        tag, count = struct.unpack("<4sI", f.read(8))
        out = []
        for _ in range(count):
            offset, size, _, name = struct.unpack("<IHH24s", f.read(32))
            out.append((name.split(b"\0")[0].decode("latin-1"), offset, size))
    return out


def binary_ipl_ids(path, offset, size):
    with open(path, "rb") as f:
        f.seek(offset * 2048)
        data = f.read(size * 2048)
    if data[:4] != b"bnry":
        return []
    count = struct.unpack_from("<i", data, 4)[0]
    start = struct.unpack_from("<i", data, 0x1c)[0]
    return [struct.unpack_from("<i", data, start + 40 * k + 28)[0] for k in range(count)]


def find(folder, *parts):
    path = folder
    for part in parts:
        match = [x for x in os.listdir(path) if x.lower() == part.lower()]
        if not match:
            return None
        path = os.path.join(path, match[0])
    return path


def image_lines(game, base, models, dynamic):
    """The lines --check can't rebuild: the IPL slots and each text IPL's streams."""
    slots = ["generic"]
    streams = {}
    for image in ("gta3.img", "gta_int.img"):
        path = find(game, "models", image)
        if path is None:
            sys.exit(f"{game}: no models/{image}")
        for name, offset, size in img_entries(path):
            if not name.lower().endswith(".ipl"):
                continue
            stem = name[:-4]
            if stem.lower() not in (s.lower() for s in slots):
                slots.append(stem)
            ids = binary_ipl_ids(path, offset, size)
            streams[stem.lower()] = ids
    out = [f"ipl {i} {name}" for i, name in enumerate(slots)]
    for ipl in dat_lines(base, "data/gta.dat", "IPL"):
        stem = os.path.splitext(ipl.replace("\\", "/").split("/")[-1])[0]
        prefix = (stem + "_stream").lower()
        has_building = has_dummy = 0
        for name, ids in streams.items():
            if not name.startswith(prefix):
                continue
            for model in ids:
                if model not in models:
                    continue
                if models[model][0].upper() in dynamic:
                    has_dummy = 1
                else:
                    has_building = 1
        out.append(f"streams {stem} {has_building} {has_dummy}")
    return out


def pc_map(base, kept_image_lines):
    models = read_ides(base)
    dynamic = object_names(base)
    out = ["# PC 1.0's map for the PS2 asset set (#5949): names, ids, positions and draw distances only, written by",
           "# tools/ps2-tables.py from PC 1.0's text files (sa_data_files' base) and its images. Not to be edited."]
    for model in sorted(models):
        name, distance = models[model]
        out.append(f"model {model} {name} {distance if distance is not None else '-'}")
    out += kept_image_lines
    streams = {}
    for line in kept_image_lines:
        if line.startswith("streams "):
            _, stem, b, d = line.split()
            streams[stem.lower()] = (b == "1", d == "1")
    free = {"building": -1, "dummy": -1}
    for ipl in dat_lines(base, "data/gta.dat", "IPL"):
        data = base.read(ipl)
        if data is None:
            sys.exit(f"{ipl}: not in sa_data_files' base")
        section = None
        for line in lines(data):
            if section is None:
                section = line[:4]
                continue
            if line.startswith("end"):
                section = None
                continue
            if section != "inst":
                continue
            fields = line.split()
            model = int(fields[0])
            if model not in models:
                continue  # LoadObjectInstance makes nothing
            kind = "dummy" if models[model][0].upper() in dynamic else "building"
            free[kind] += 1
            out.append(f"{kind} {free[kind]} {fields[1]} {fields[3]} {fields[4]} {fields[5]}")
        stem = os.path.splitext(ipl.replace("\\", "/").split("/")[-1])[0]
        has_building, has_dummy = streams.get(stem.lower(), (False, False))
        if has_building:
            free["building"] += 1
        if has_dummy:
            free["dummy"] += 1
    return "\n".join(out) + "\n"


def write_pc(game):
    base = Base()
    models = read_ides(base)
    kept = image_lines(game, base, models, object_names(base))
    os.makedirs(os.path.dirname(PC_MAP), exist_ok=True)
    with open(PC_MAP, "w", encoding="latin-1", newline="\n") as f:
        f.write(pc_map(base, kept))
    print(f"wrote {PC_MAP}")


def check():
    base = Base()
    have = open(PC_MAP, encoding="latin-1").read()
    kept = [line for line in have.splitlines() if line.startswith(("ipl ", "streams "))]
    if pc_map(base, kept) != have:
        print(f"{PC_MAP} isn't what PC 1.0's text files give: run ps2-tables.py pc --game <PC 1.0 folder>")
        return 1
    print(f"{PC_MAP} matches PC 1.0's text files")
    return 0


def write_disc(disc):
    base = Base()
    sha1 = lambda data: hashlib.sha1(data).hexdigest()
    img = find(disc, "MODELS", "GTA_INT.IMG")
    with open(img, "rb") as f:
        header = f.read(8)
        count = struct.unpack_from("<I", header, 4)[0]
        directory = f.read(count * 32)
    size = os.path.getsize(img)
    files = []
    for ipl_or_ide in dat_lines(base, "data/gta.dat", "IDE") + dat_lines(base, "data/gta.dat", "IPL"):
        path = ipl_or_ide.replace("\\", "/")
        if not path.upper().startswith("DATA/MAPS/") or path.split("/")[-1].upper() in KEPT:
            continue
        on_disc = find(disc, *path.split("/"))
        if on_disc is None:
            sys.exit(f"{path}: not on the disc")
        data = open(on_disc, "rb").read()
        pc = base.read(path)
        files.append((path.replace("/", "\\\\"), sha1(data), int(pc is None or pc != data), 0))
    # the files the set keeps as PC's, which a copy of the disc's folders would put over PC's: the game says so
    for path in ["DATA/MAPS/occluSF.ipl", "DATA/MAPS/occluveg.ipl", "DATA/MAPS/occluLA.ipl", "DATA/MAPS/occluint.ipl",
                 "DATA/MAPS/tunnels.ipl", "DATA/MAPS/audiozon.ipl", "DATA/OBJECT.DAT", "DATA/POPCYCLE.DAT",
                 "DATA/TIMECYC.DAT", "DATA/FONTS.DAT"]:
        data = open(find(disc, *path.split("/")), "rb").read()
        pc = base.read(path)
        files.append((path.replace("/", "\\\\"), sha1(data), int(pc is None or pc != data), 1))
    # the save translation's test table: the PS2's default and generic models, its IPL slots
    out_map = ["# the PS2 disc's default.dat and generic models and its IPL slots (names and ids only): the save",
               "# translation's test (tools/save-roundtrip.py codec --ps2). Written by tools/ps2-tables.py disc."]
    def wanted(ide):
        path = ide.replace("\\", "/").upper()
        return not path.startswith("DATA/MAPS/") or path.startswith("DATA/MAPS/GENERIC/")
    ides = dat_lines(base, "data/default.dat", "IDE") + dat_lines(base, "data/gta.dat", "IDE")
    seen = {}
    for ide in ides:
        section = None
        for line in lines(open(find(disc, *ide.replace("\\", "/").split("/")), "rb").read()):
            if section is None:
                section = line[:4]
                continue
            if line.startswith("end"):
                section = None
                continue
            fields = line.split()
            if section in ("objs", "tobj", "anim", "weap", "hier", "cars", "peds") and fields[0].isdigit() and (
                    wanted(ide) or int(fields[0]) < 2000):
                seen.setdefault(int(fields[0]), fields[1])
    out_map += [f"model {i} {seen[i]} -" for i in sorted(seen)]
    slots = ["generic"]
    for image in ("GTA3.IMG", "GTA_INT.IMG"):
        for name, _, _ in img_entries(find(disc, "MODELS", image)):
            if name.lower().endswith(".ipl") and name[:-4].lower() not in (x.lower() for x in slots):
                slots.append(name[:-4])
    out_map += [f"ipl {i} {name}" for i, name in enumerate(slots)]
    with open(PS2_TEST_MAP, "w", newline="\n") as f:
        f.write("\n".join(out_map) + "\n")
    to_c = lambda h: ", ".join(f"0x{h[i:i + 2]}" for i in range(0, 40, 2))
    out = ["#pragma once", "",
           "// #5949: the PS2 disc's files (PAL SLES-52541 v1.03) that the asset set checks, by their SHA-1s only.",
           "// Written by tools/ps2-tables.py disc. Not to be edited.", "",
           "#include <stdint.h>", "",
           f"#define PS2DISC_GTA_INT_SIZE {size}L",
           f"#define PS2DISC_GTA_INT_ENTRIES {count}u",
           f"static const uint8_t kPS2DiscGtaIntSha1[20] = {{{to_c(sha1(header + directory))}}};", "",
           "struct PS2DiscFile {",
           "  const char *pPath;    // as gta.dat names it",
           "  uint8_t sha1[20];     // the disc's file",
           "  bool differsFromPc;   // PC 1.0's file has other bytes",
           "  bool keptAsPc;        // a file the set keeps as PC's: the disc's is only told about",
           "};", "",
           "static const PS2DiscFile kPS2DiscFiles[] = {"]
    for path, digest, differs, kept in files:
        out.append(f'    {{"{path}", {{{to_c(digest)}}}, {"true" if differs else "false"}, {"true" if kept else "false"}}},')
    out.append("};")
    with open(DISC_FILES, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print(f"wrote {DISC_FILES}: {len(files)} files")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("what", nargs="?", choices=("pc", "disc"))
    parser.add_argument("--game")
    parser.add_argument("--disc")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check:
        return check()
    if args.what == "pc" and args.game:
        return write_pc(args.game)
    if args.what == "disc" and args.disc:
        return write_disc(args.disc)
    parser.error("pc --game DIR, disc --disc DIR or --check")


if __name__ == "__main__":
    sys.exit(main())
