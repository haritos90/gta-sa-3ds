#!/usr/bin/env python3
"""Build a 3DS-ready game folder from a PlayStation 2 disc image.

usage:
  Standalone mode (no PC installation required):
    convert.py --disc IMAGE --output DIR [--jobs N] [--source DIR]

  Hybrid world-overlay mode (PC installation supplies non-world files):
    convert.py --disc IMAGE --game PC_DIR --output DIR [--link] [--jobs N]

IMAGE is read in place and never written. OUTPUT must not exist. Beside it the
converter writes:
  OUTPUT-manifest.tsv  origin, size and path of each file; origins are
                       converted, derived, generated, disc, and pc
  OUTPUT-report.json   disc details, per-stage counts, coverage, and failures
The exit status is 1 when an entry could not be converted or a required file is
absent, and 2 when the disc image is invalid or a fatal error occurs.
"""

import argparse
import fnmatch
import json
import multiprocessing
import os
from pathlib import Path
import shutil
import sys

import audio
import disc
import loose
import models
import scripts
import texts
import textures

# Archives on disc and whether they hold player clothes (plain DFFs and plain TXDs).
ARCHIVES = {
    "models/gta3.img": False,
    "models/gta_int.img": False,
    "models/cutscene.img": False,
    "models/player.img": True,
}
PLAIN_DICTIONARY = "models/generic/vehicle.txd"
WORLD_FOLDER = "data/maps/"
# Audio zones belong to the sound tables, which stay the PC's in hybrid mode.
PC_WORLD_FILES = {"data/maps/audiozon.ipl"}
GAME_FOLDERS = ("anim", "audio", "data", "models", "text")
ROOT_FILES = ("stream.ini",)
LEFT_OUT = (".*", "*.jpb", "*.bak", "*.orig", "*.old", "*~")
# Maximum file size supported on a FAT32 SD card (4 GiB minus one byte).
LARGEST_FILE = (1 << 32) - 1
COPY_CHUNK_BYTES = 1 << 20
GAME_FILES_LIST = Path(__file__).resolve().parent.parent / "game-files.list"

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
    try:
        entries = source.entries
    finally:
        source.close()
    report = models.Report()
    failures = {}
    writer = disc.ArchiveWriter(target, len(entries))
    tasks = [(entry, clothes) for entry in entries]
    try:
        if jobs is not None and jobs <= 1:
            global _archive
            open_archive(image, offset)
            try:
                for task in tasks:
                    name, data, counts, error = convert_entry(task)
                    if error:
                        failures[name] = error
                        continue
                    writer.add(name, data)
                    for key, number in counts.items():
                        report.add(key, number)
            finally:
                if _archive is not None:
                    _archive.close()
                    _archive = None
        else:
            with multiprocessing.Pool(jobs, open_archive, (image, offset)) as pool:
                for name, data, counts, error in pool.imap(convert_entry, tasks, 16):
                    if error:
                        failures[name] = error
                        continue
                    writer.add(name, data)
                    for key, number in counts.items():
                        report.add(key, number)
        writer.count = len(entries) - len(failures)
        writer.close()
    except Exception:
        writer.file.close()
        raise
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
    """Write the hybrid game folder, manifest, and report; return failures by archive."""
    source = disc.DiscImage(image)
    try:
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
                # The disc's lists do not name these old PC files.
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
        return failures
    finally:
        source.close()


def _load_canonical_paths(list_path=None):
    """Load required paths and PC-compatible casing maps from game-files.list if present."""
    candidate = Path(list_path) if list_path is not None else GAME_FILES_LIST
    if not candidate.is_file():
        return [], {}, {}
    required = loose.load_required_paths(candidate)
    file_map = {}
    dir_map = {}
    for rel_path in required:
        file_map[rel_path.lower()] = rel_path
        parts = rel_path.split("/")[:-1]
        for depth in range(1, len(parts) + 1):
            prefix = "/".join(parts[:depth])
            dir_map.setdefault(prefix.lower(), prefix)
    return required, file_map, dir_map


def canonical_output_path(disc_path, file_map, dir_map):
    """Return the PC-compatible relative path for one verbatim disc file."""
    lower = disc_path.lower()
    if lower in file_map:
        return file_map[lower]
    parts = lower.split("/")
    # Reuse mixed-case parent folder names so case-sensitive filesystems stay unified.
    for depth in range(len(parts) - 1, 0, -1):
        prefix = "/".join(parts[:depth])
        if prefix in dir_map:
            return dir_map[prefix] + "/" + "/".join(parts[depth:])
    return lower


def is_standalone_direct_copy(disc_path):
    """Return True when a PlayStation 2 disc file is copied verbatim in standalone mode."""
    if disc_path == "STREAM.INI":
        return True
    if disc_path.startswith("ANIM/"):
        return True
    if disc_path.startswith("DATA/"):
        return True
    if disc_path.startswith("MODELS/COLL/"):
        return True
    if disc_path == "MODELS/EFFECTS.FXP":
        return True
    if disc_path.startswith("MODELS/GRASS/") and disc_path.endswith(".DFF"):
        return True
    if disc_path.startswith("MODELS/GENERIC/") and disc_path.endswith(".DFF"):
        return True
    return False


def _copy_disc_file(source, disc_path, target):
    """Stream-copy one file from DiscImage to target without loading large files into RAM."""
    offset, size = source.span(disc_path)
    if offset + size > source.size:
        raise disc.DiscError(
            f"image is truncated: {disc_path} requires {offset + size} bytes, "
            f"image is {source.size} bytes"
        )
    target.parent.mkdir(parents=True, exist_ok=True)
    source.file.seek(offset)
    remaining = size
    with target.open("wb") as handle:
        while remaining > 0:
            chunk = source.file.read(min(COPY_CHUNK_BYTES, remaining))
            if not chunk:
                raise disc.DiscError(f"image is truncated while copying {disc_path}")
            handle.write(chunk)
            remaining -= len(chunk)


def _validate_copied_scripts(output, game_source_dir=None):
    """Validate MAIN.SCM header segments, optional engine limits, and SCRIPT.IMG entries."""
    main_path = output / "data" / "script" / "main.scm"
    script_img_path = output / "data" / "script" / "script.img"
    main_bytes = main_path.read_bytes()
    header = scripts.parse_main_header(main_bytes)

    control_dir = (Path(game_source_dir) / "Control") if game_source_dir is not None else scripts.DEFAULT_SOURCE_DIR
    script_h = control_dir / "script.h"
    if script_h.is_file():
        limits = scripts.parse_script_limits(script_h.read_text(encoding="latin1"))
        scripts.check_header_limits(header, limits, total_size=len(main_bytes))

    archive = disc.Archive(script_img_path)
    try:
        streamed_sizes = {name.lower(): length for name, _, length in header["streamed"]}
        seen = set()
        for entry in archive.entries:
            entry_name = entry[0]
            stem = entry_name.rsplit(".", 1)[0].lower()
            seen.add(stem)
            entry_bytes = archive.read(entry)
            if stem == "aaa":
                if "seg5" in header and len(header["seg5"]) == 8 and entry_bytes[:8] != header["seg5"]:
                    raise scripts.ScriptError("SCRIPT.IMG aaa.scm version header does not match MAIN.SCM")
                continue
            if stem not in streamed_sizes:
                raise scripts.ScriptError(f"SCRIPT.IMG entry {entry_name} is missing from MAIN.SCM streamed table")
            if len(entry_bytes) < streamed_sizes[stem]:
                raise scripts.ScriptError(
                    f"SCRIPT.IMG entry {entry_name} truncated ({len(entry_bytes)} < {streamed_sizes[stem]})"
                )
        missing_streamed = sorted(set(streamed_sizes) - seen - {"aaa"})
        if missing_streamed:
            raise scripts.ScriptError(
                f"SCRIPT.IMG lacks streamed scripts declared in MAIN.SCM: {', '.join(missing_streamed)}"
            )
    finally:
        archive.close()

    return {
        "main_size": header["main_size"],
        "missions": header["mission_count"],
        "streamed_scripts": len(header["streamed"]),
        "objects": len(header["objects"]),
    }


def build_standalone(image, output, jobs, game_source_dir=None, game_files_list=None):
    """Build a complete standalone game folder directly from a PlayStation 2 disc image."""
    source = disc.DiscImage(image)
    try:
        info = disc.validate_disc(source)
        if info.warning:
            print(f"warning: {info.warning}", file=sys.stderr)
        print(
            f"disc: {info.serial} (VER {info.version or 'unknown'}, {info.region or 'unknown'})",
            flush=True,
        )

        required_paths, file_map, dir_map = _load_canonical_paths(game_files_list)
        output.mkdir(parents=True)

        manifest = {}
        counts = {}
        failures = {}

        def record(rel_path, origin):
            size = (output / rel_path).stat().st_size
            if size > LARGEST_FILE:
                raise disc.DiscError(f"{rel_path} is too large for a FAT32 card: {size} bytes")
            manifest[rel_path] = (origin, size)

        # 1. Convert the four model and texture IMG archives.
        for rel_path, clothes in ARCHIVES.items():
            target = output / rel_path
            target.parent.mkdir(parents=True, exist_ok=True)
            offset, _ = source.span(rel_path)
            counts[rel_path], failed = convert_archive(image, offset, target, clothes, jobs)
            if failed:
                failures[rel_path] = failed
            print(f"{rel_path}: {counts[rel_path]['entries']} entries, {len(failed)} left out", flush=True)
            record(rel_path, "converted")

        # 2. Copy all required verbatim disc files with PC-compatible paths.
        direct_count = 0
        for disc_path in sorted(source.files):
            if not is_standalone_direct_copy(disc_path):
                continue
            rel_path = canonical_output_path(disc_path, file_map, dir_map)
            _copy_disc_file(source, disc_path, output / rel_path)
            record(rel_path, "disc")
            direct_count += 1
        counts["direct_disc_files"] = {"files": direct_count}
        print(f"disc files: {direct_count} files copied", flush=True)

        # 3. Validate MAIN.SCM header structure and SCRIPT.IMG streamed script archive.
        counts["data/script/main.scm"] = _validate_copied_scripts(output, game_source_dir=game_source_dir)
        print(
            f"scripts: main={counts['data/script/main.scm']['main_size']}B, "
            f"{counts['data/script/main.scm']['missions']} missions, "
            f"{counts['data/script/main.scm']['streamed_scripts']} streamed",
            flush=True,
        )

        # 4. Convert all loose TXDs, sliced grass textures, and procedural frontend sprites.
        loose_counts, loose_failures, loose_rows = loose.convert_loose(image, output)
        for rel_path, entry_counts in loose_counts.items():
            counts[rel_path] = entry_counts
        if loose_failures:
            failures["loose_textures"] = loose_failures
        for origin, _, rel_path, _ in loose_rows:
            record(rel_path, origin)
        print(f"loose textures: {len(loose_rows)} dictionaries, {len(loose_failures)} failed", flush=True)

        # 5. Convert every GXT text language present on the disc.
        text_results = texts.convert_disc_texts(source, output)
        text_failures = {}
        for language, stats in sorted(text_results.items()):
            rel_path = f"text/{language.lower()}.gxt"
            counts[rel_path] = {
                "tables": stats["tables"],
                "entries": stats["entries"],
                "remapped_entries": stats["remapped_count"],
                "token_replacements": stats["token_replacements"],
                "injected_keys": stats["injected_count"],
                "leftover_ps2_tokens": len(stats["leftover_ps2_tokens"]),
            }
            if stats["leftover_ps2_tokens"]:
                text_failures[rel_path] = f"{len(stats['leftover_ps2_tokens'])} leftover PS2 button tokens"
            record(rel_path, "converted")
        if text_failures:
            failures["texts"] = text_failures
        print(f"texts: {len(text_results)} language(s) ({', '.join(sorted(text_results))})", flush=True)

        # 6. Convert audio configs, SFX packs, and compacted P2AD stream packs.
        audio_summary = audio.convert_audio(image, output, game_source_dir=game_source_dir)
        for name in sorted(audio_summary["config_sizes"]):
            record(f"audio/CONFIG/{name}", "converted")
        for name in sorted(audio_summary["sfx_sizes"]):
            record(f"audio/sfx/{name}", "converted")
        for name in sorted(audio_summary["stream_sizes"]):
            record(f"audio/streams/{name}", "converted")
        counts["audio"] = {
            "configs": len(audio_summary["config_sizes"]),
            "sfx_packs": len(audio_summary["sfx_sizes"]),
            "stream_packs": len(audio_summary["stream_sizes"]),
            "tracks_converted": audio_summary["tracks_converted"],
            "ps2audio_bytes": audio_summary["ps2audio_bytes"],
            "script_null_bank": audio_summary["script_null_bank"],
            "scanner_bank_base": audio_summary["scanner_bank_base"],
            "removed_ctx_ids": audio_summary["removed_ctx_ids"],
            "cutscene_remapped": len(audio_summary["cutscene_permutation"]),
        }
        print(
            f"audio: {counts['audio']['configs']} configs, "
            f"{counts['audio']['sfx_packs']} sfx packs, "
            f"{counts['audio']['stream_packs']} stream packs "
            f"({counts['audio']['tracks_converted']} tracks)",
            flush=True,
        )

        # 7. Check required file coverage against game-files.list when available.
        game_files_report = None
        if required_paths:
            present_lower = {rel_path.lower() for rel_path in manifest}
            missing_all = [path for path in required_paths if path.lower() not in present_lower]
            missing_languages = [path for path in missing_all if path.lower() in loose.OPTIONAL_LANGUAGES]
            missing_required = [path for path in missing_all if path.lower() not in loose.OPTIONAL_LANGUAGES]
            game_files_report = {
                "required_total": len(required_paths),
                "present": len(required_paths) - len(missing_all),
                "missing_languages": missing_languages,
                "missing": missing_required,
            }
            if missing_required:
                failures["missing_required"] = {path: "missing from converted output" for path in missing_required}
            print(
                f"game-files.list: {game_files_report['present']}/{game_files_report['required_total']} "
                f"required files present",
                flush=True,
            )

        rows = [f"{origin}\t{size}\t{rel_path}\n" for rel_path, (origin, size) in sorted(manifest.items())]
        beside = output.parent
        (beside / f"{output.name}-manifest.tsv").write_text("".join(rows), encoding="utf-8")
        report = {
            "mode": "standalone",
            "disc": {
                "serial": info.serial,
                "version": info.version,
                "boot_file": info.boot_file,
                "vmode": info.vmode,
                "region": info.region,
                "verified": info.verified,
                "warning": info.warning,
            },
            "counts": counts,
            "failures": failures,
        }
        if game_files_report is not None:
            report["game_files"] = game_files_report
        (beside / f"{output.name}-report.json").write_text(json.dumps(report, indent=1) + "\n", encoding="utf-8")
        return failures
    finally:
        source.close()


def main(arguments=None):
    parser = argparse.ArgumentParser(
        description="Build a game folder from a PlayStation 2 disc (standalone or PC hybrid)."
    )
    parser.add_argument("--disc", type=Path, required=True, help="disc image, read in place")
    parser.add_argument(
        "--game",
        type=Path,
        default=None,
        help="folder of the installed PC game; omit for full standalone PS2 conversion",
    )
    parser.add_argument("--output", type=Path, required=True, help="game folder to make; must not exist")
    parser.add_argument("--link", action="store_true", help="link the unchanged PC files instead of copying them")
    parser.add_argument("--jobs", type=int, default=os.cpu_count(), help="number of worker processes")
    parser.add_argument(
        "--source",
        type=Path,
        default=None,
        help="optional engine src/Game folder for standalone audio and script reference tables",
    )
    options = parser.parse_args(arguments)
    if options.output.exists():
        parser.error(f"{options.output} exists already")
    if options.link and options.game is None:
        parser.error("--link requires --game")
    try:
        if options.game is not None:
            failures = build(
                options.disc.resolve(),
                options.game.resolve(),
                options.output,
                options.link,
                options.jobs,
            )
        else:
            failures = build_standalone(
                options.disc.resolve(),
                options.output,
                options.jobs,
                game_source_dir=options.source.resolve() if options.source is not None else None,
            )
    except (
        OSError,
        disc.DiscError,
        models.ModelError,
        textures.TextureError,
        audio.AudioError,
        scripts.ScriptError,
        texts.TextError,
    ) as error:
        print(f"convert: {error}", file=sys.stderr)
        return 2
    for archive, failed in failures.items():
        for name, reason in failed.items():
            print(f"left out: {archive}/{name}: {reason}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
