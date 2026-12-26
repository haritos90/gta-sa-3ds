#!/usr/bin/env python3
"""Build a game folder whose world comes from a PlayStation 2 disc image.

usage: convert.py --disc IMAGE --game DIR --output DIR [--link] [--jobs N]

IMAGE is read in place and never written. DIR of --game is the installed PC game.
From the disc come the model, texture, collision and placement archives, the object
lists and placement files under data/maps, and the shared vehicle textures. They
number objects in their own way, so they are used as one set. Every other file, the
script, sound, texts and tables, is the PC game's; --link makes it a symbolic link.

OUTPUT must not exist. Beside it the converter writes:
  OUTPUT-manifest.tsv  origin, size and path of each file; the origins are
                       converted (disc, new form), disc (disc, as it is) and pc
  OUTPUT-report.json   what was counted for each archive, and what failed
The exit status is 1 when an archive entry could not be converted and was left out.
"""

import argparse
import fnmatch
import json
import multiprocessing
import os
from pathlib import Path
import shutil
import sys

import disc
import models
import textures

# Archives of the disc and whether they hold the player's clothes. The clothes' models are
# plain on the disc too, and the port reads their textures itself, without palettes.
ARCHIVES = {
    "models/gta3.img": False,
    "models/gta_int.img": False,
    "models/cutscene.img": False,
    "models/player.img": True,
}
PLAIN_DICTIONARY = "models/generic/vehicle.txd"
WORLD_FOLDER = "data/maps/"
# Audio zones belong to the sound tables, which stay the PC's
PC_WORLD_FILES = {"data/maps/audiozon.ipl"}
GAME_FOLDERS = ("anim", "audio", "data", "models", "text")
ROOT_FILES = ("stream.ini",)
LEFT_OUT = (".*", "*.jpb", "*.bak", "*.orig", "*.old", "*~")
# The largest file that a FAT32 card holds
LARGEST_FILE = (1 << 32) - 1

_archive = None


def open_archive(image, offset):
    """Open the archive in a worker process, which needs a file position of its own."""
    global _archive
    _archive = disc.Archive(image, offset)


def convert_entry(task):
    """Return an entry's name, its new bytes or None, its counts and the error text."""
    entry, clothes = task
    name = entry[0]
    data = _archive.read(entry)
    report = models.Report()
    try:
        if name.lower().endswith(".dff") and not clothes:
            data = models.convert_model(data, report)
        elif name.lower().endswith(".txd"):
            data = textures.convert_dictionary(data, report, clothes)
        else:
            report.add("other entries kept")
    except (models.ModelError, textures.TextureError) as error:
        return name, None, {}, str(error)
    return name, data, report.counts, None


def convert_archive(image, offset, target, clothes, jobs):
    """Convert one archive and return its counts and failures."""
    source = disc.Archive(image, offset)
    entries = source.entries
    source.close()
    report = models.Report()
    failures = {}
    writer = disc.ArchiveWriter(target, len(entries))
    with multiprocessing.Pool(jobs, open_archive, (image, offset)) as pool:
        for name, data, counts, error in pool.imap(convert_entry, [(entry, clothes) for entry in entries], 16):
            if error:
                failures[name] = error
                continue
            writer.add(name, data)
            for key, number in counts.items():
                report.add(key, number)
    writer.count = len(entries) - len(failures)
    writer.close()
    report.add("entries", writer.count)
    return report.counts, failures


def game_files(game):
    """Return the PC game's files by lower-case path, with their real path."""
    files = {}
    for folder in GAME_FOLDERS:
        for path in sorted((game / folder).rglob("*")):
            name = path.relative_to(game).as_posix()
            if path.is_file() and not any(fnmatch.fnmatch(path.name.lower(), pattern) for pattern in LEFT_OUT):
                files[name.lower()] = name
    for name in ROOT_FILES:
        if (game / name).is_file():
            files[name] = name
    return files


def place_pc_file(source, target, link):
    if link:
        target.symlink_to(source)
    else:
        shutil.copyfile(source, target)


def build(image, game, output, link, jobs):
    """Write the game folder, the manifest and the report; return the failures by archive."""
    source = disc.DiscImage(image)
    files = game_files(game)
    missing = [name for name in (*ARCHIVES, PLAIN_DICTIONARY) if name not in files]
    if missing:
        raise disc.DiscError(f"{game} lacks {', '.join(missing)}")
    output.mkdir(parents=True)
    rows = []
    counts = {}
    failures = {}
    for key, name in sorted(files.items()):
        target = output / name
        world = key.startswith(WORLD_FOLDER) and key not in PC_WORLD_FILES
        if world and key.upper() not in source.files:
            # The disc's lists do not name these old PC files
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        if key in ARCHIVES:
            offset, _ = source.span(key)
            counts[key], failed = convert_archive(image, offset, target, ARCHIVES[key], jobs)
            if failed:
                failures[key] = failed
            print(f"{key}: {counts[key]['entries']} entries, {len(failed)} left out", flush=True)
            origin = "converted"
        elif key == PLAIN_DICTIONARY:
            report = models.Report()
            target.write_bytes(textures.convert_dictionary(source.read(key), report, True))
            counts[key] = report.counts
            origin = "converted"
        elif world:
            target.write_bytes(source.read(key))
            origin = "disc"
        else:
            place_pc_file(game / name, target, link)
            origin = "pc"
        size = target.stat().st_size
        if size > LARGEST_FILE:
            raise disc.DiscError(f"{name} is too large for a FAT32 card: {size} bytes")
        rows.append(f"{origin}\t{size}\t{name}\n")
    beside = output.parent
    (beside / f"{output.name}-manifest.tsv").write_text("".join(rows), encoding="utf-8")
    report = {"counts": counts, "failures": failures}
    (beside / f"{output.name}-report.json").write_text(json.dumps(report, indent=1) + "\n", encoding="utf-8")
    source.close()
    return failures


def main(arguments=None):
    parser = argparse.ArgumentParser(description="Build a game folder whose world comes from a PlayStation 2 disc.")
    parser.add_argument("--disc", type=Path, required=True, help="disc image, read in place")
    parser.add_argument("--game", type=Path, required=True, help="folder of the installed PC game")
    parser.add_argument("--output", type=Path, required=True, help="game folder to make; must not exist")
    parser.add_argument("--link", action="store_true", help="link the unchanged PC files instead of copying them")
    parser.add_argument("--jobs", type=int, default=os.cpu_count(), help="number of worker processes")
    options = parser.parse_args(arguments)
    if options.output.exists():
        parser.error(f"{options.output} exists already")
    try:
        failures = build(options.disc.resolve(), options.game.resolve(), options.output, options.link, options.jobs)
    except (OSError, disc.DiscError, models.ModelError, textures.TextureError) as error:
        print(f"convert: {error}", file=sys.stderr)
        return 2
    for archive, failed in failures.items():
        for name, reason in failed.items():
            print(f"left out: {archive}/{name}: {reason}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
