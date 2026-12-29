#!/usr/bin/env python3
"""Convert loose PlayStation 2 texture dictionaries and derived textures to PC form.

usage: loose.py --disc IMAGE --output DIR [--game-files LIST]

IMAGE is read in place and never written. All loose texture dictionaries under
MODELS/ are converted to RenderWare D3D9 form under OUTPUT, with renamed
dictionaries (effectsPC.txd, pcbtns.txd), PAL loading-screen aliasing
(LOADSUK.TXD -> LOADSCS.txd with loadscuk -> loadsc0), grass strips sliced into
models/grass/plant1.txd, and procedural mouse/crosshair sprites written to
models/fronten_pc.txd.
"""

import argparse
import json
import math
from pathlib import Path
import shutil
import struct
import sys

import disc
import models
import textures

DEFAULT_VERSION = 0x1803FFFF

# Dictionaries the 3DS port reads directly without the ETC1 texture cache.
PLAIN_DICTIONARIES = frozenset(
    {
        "models/fonts.txd",
        "models/generic/vehicle.txd",
        "models/particle.txd",
    }
)

RENAMED_DICTIONARIES = {
    "MODELS/EFFECTS.TXD": "models/effectsPC.txd",
    "MODELS/PS2BTNS.TXD": "models/pcbtns.txd",
}

LOADSCS_DISC = "MODELS/TXD/LOADSCS.TXD"
LOADSUK_DISC = "MODELS/TXD/LOADSUK.TXD"
LOADSCS_OUTPUT = "models/txd/LOADSCS.txd"
GRASS_OUTPUT = "models/grass/plant1.txd"
FRONTEND_PC_OUTPUT = "models/fronten_pc.txd"

GRASS_STRIPS = (("txgrassbig0", "txgrass0"), ("txgrassbig1", "txgrass1"))
GRASS_SLICES = 4
GRASS_GROUND_NAME = b"gras07Si"
GRASS_GROUND_TXDS = ("gta_procflowers.txd", "gta_proc_rushes.txd")
REQUIRED_BUTTON_NAMES = (b"up", b"down", b"left", b"right")

FRONTEND_PC_SIZE = 32
# Linear texture filtering with clamped addressing in both directions.
FRONTEND_PC_FILTERING = 0x3302

ARCHIVE_PATHS = frozenset(
    {
        "models/gta3.img",
        "models/gta_int.img",
        "models/cutscene.img",
        "models/player.img",
    }
)

OPTIONAL_LANGUAGES = frozenset(
    {
        "text/french.gxt",
        "text/german.gxt",
        "text/italian.gxt",
        "text/spanish.gxt",
    }
)


def read_loose_texture(native):
    """Decode one PS2 texture, tolerating trailing unused padding on single-level rasters."""
    parts = [chunk for chunk in native.children if chunk.kind != models.EXTENSION]
    if (
        len(parts) != 4
        or parts[0].kind != models.STRUCT
        or parts[3].kind != models.STRUCT
        or len(parts[0].data) < 8
        or parts[0].data[:4] != textures.PLATFORM_PS2
    ):
        raise textures.TextureError("the texture is not the PlayStation 2's")
    if parts[3].children is None or len(parts[3].children) != 2:
        child_count = "no" if parts[3].children is None else len(parts[3].children)
        raise textures.TextureError(
            f"PS2 texture body has {child_count} sub-chunks, expected 2"
        )
    head, pixels = parts[3].children
    if head.kind != models.STRUCT or pixels.kind != models.STRUCT:
        raise textures.TextureError("PS2 texture body sub-chunks must be structs")
    if len(head.data) < 56:
        raise textures.TextureError(f"PS2 texture header struct is too short ({len(head.data)} < 56)")
    width, height, depth, raster = struct.unpack_from("<4I", head.data, 0)
    texel_bytes, palette_bytes = struct.unpack_from("<2I", head.data, 48)
    data = pixels.data
    if (
        width == 0
        or height == 0
        or width > 0xFFFF
        or height > 0xFFFF
        or depth not in (4, 8, 32)
        or not (raster & textures.RASTER_HAS_HEADERS)
        or len(data) != texel_bytes + palette_bytes
    ):
        raise textures.TextureError(
            f"unknown picture form: {width}x{height}, {depth} bits, raster {raster:#x}"
        )
    if texel_bytes < textures.UPLOAD_HEADER:
        raise textures.TextureError(
            f"PS2 texture upload data is too short ({texel_bytes} < {textures.UPLOAD_HEADER})"
        )
    entry_bytes = textures.palette_entry_bytes(depth, raster)
    if depth <= 8:
        min_palette = textures.UPLOAD_HEADER + (16 if depth == 4 else 256) * entry_bytes
        if palette_bytes < min_palette:
            raise textures.TextureError(
                f"PS2 {depth}-bit palette is too short ({palette_bytes} < {min_palette})"
            )

    try:
        return textures.read_texture(native)
    except (textures.TextureError, struct.error) as err:
        if raster & textures.RASTER_MIPMAP:
            raise textures.TextureError(str(err)) from None
        filtering = struct.unpack_from("<I", parts[0].data, 4)[0]
        texel_data = data[:texel_bytes]
        across, down, upload, end = textures.read_upload(texel_data, 0)
        if end >= texel_bytes:
            raise textures.TextureError(str(err)) from None
        # Trailing bytes must not hold a second valid upload without the mipmap flag.
        if end + textures.UPLOAD_HEADER <= texel_bytes:
            registers = struct.unpack_from("<6Q", texel_data, end + 16)
            if registers[3] == textures.REGISTER_TRANSFER_SIZE:
                raise textures.TextureError(str(err)) from None
        level = textures.read_level(upload, across, down, width, height, depth)
        palette = (
            textures.read_palette(data[texel_bytes + textures.UPLOAD_HEADER :], depth, raster)
            if depth <= 8
            else None
        )
        return textures.Texture(
            textures.text(parts[1].data),
            textures.text(parts[2].data),
            filtering,
            width,
            height,
            depth,
            palette,
            [level],
        )


def read_loose_dictionary(data):
    """Return the decoded textures and RenderWare version stamp of a PS2 dictionary."""
    try:
        chunks = models.parse_file(data, {textures.DICTIONARY, textures.NATIVE_TEXTURE})
    except models.ModelError as error:
        raise textures.TextureError(str(error)) from None
    if not chunks or chunks[0].kind != textures.DICTIONARY:
        raise textures.TextureError("the file holds no texture dictionary")
    dictionary = chunks[0]
    version = struct.unpack_from("<I", data, 8)[0]
    items = []
    for native in dictionary.all(textures.NATIVE_TEXTURE):
        structs = [chunk for chunk in (native.children or ()) if chunk.kind == models.STRUCT]
        if len(structs) < 2:
            raise textures.TextureError("native texture is missing required struct chunks")
        body = structs[-1]
        try:
            body.children = models.parse_chunks(body.data, 0, len(body.data), set())
        except models.ModelError as error:
            raise textures.TextureError(str(error)) from None
        items.append(read_loose_texture(native))
    return items, version


def pack_dictionary(items, version, report, plain=False):
    """Write decoded textures into a RenderWare D3D9 dictionary and update report counts."""
    if len(items) > 0xFFFF:
        raise textures.TextureError(f"texture dictionary holds {len(items)} textures, exceeding 65535")
    children = [models.Chunk(models.STRUCT, version, struct.pack("<HH", len(items), textures.DEVICE_D3D9))]
    for item in items:
        children.append(textures.write_texture(item, plain, version))
        report.add("textures")
        report.add(f"textures of {item.depth} bits")
        if item.has_alpha():
            report.add("textures with alpha")
        if len(item.levels) > 1:
            report.add("textures with levels of their own")
    children.append(models.Chunk(models.EXTENSION, version))
    report.add("dictionaries converted")
    return models.Chunk(textures.DICTIONARY, version, children=children).pack()


def convert_loose_dictionary(data, report, plain=False, renames=None, required_names=()):
    """Convert one PS2 loose dictionary to PC D3D9 form with optional texture renames."""
    items, version = read_loose_dictionary(data)
    if renames:
        lower_renames = {}
        seen_targets = {}
        for old_name, new_name in renames.items():
            old_lower = old_name.lower()
            if old_lower in lower_renames:
                raise textures.TextureError(
                    f"duplicate rename source {old_name.decode('latin1')!r}"
                )
            new_lower = new_name.lower()
            if new_lower in seen_targets:
                raise textures.TextureError(
                    f"duplicate rename target {new_name.decode('latin1')!r}"
                )
            lower_renames[old_lower] = new_name
            seen_targets[new_lower] = old_lower
        present_lower = {item.name.lower() for item in items}
        missing_renames = [old.decode("latin1") for old in lower_renames if old not in present_lower]
        if missing_renames:
            raise textures.TextureError(
                f"dictionary lacks textures to rename: {', '.join(missing_renames)}"
            )
        source_counts = {}
        for item in items:
            key = item.name.lower()
            if key in lower_renames:
                source_counts[key] = source_counts.get(key, 0) + 1
                if source_counts[key] > 1:
                    raise textures.TextureError(
                        f"dictionary holds duplicate textures matching rename source "
                        f"{item.name.decode('latin1')!r}"
                    )
        for old_lower, new_name in lower_renames.items():
            new_lower = new_name.lower()
            if new_lower != old_lower and new_lower in present_lower and new_lower not in lower_renames:
                raise textures.TextureError(
                    f"rename target {new_name.decode('latin1')!r} collides with existing texture"
                )
        renamed = []
        for item in items:
            replacement = lower_renames.get(item.name.lower())
            if replacement is not None:
                item = textures.Texture(
                    replacement,
                    item.mask,
                    item.filtering,
                    item.width,
                    item.height,
                    item.depth,
                    item.palette,
                    item.levels,
                )
                report.add("textures renamed")
            renamed.append(item)
        items = renamed
    if required_names:
        present = {item.name.lower() for item in items}
        missing = [name.decode("latin1") for name in required_names if name.lower() not in present]
        if missing:
            raise textures.TextureError(f"dictionary lacks required textures: {', '.join(missing)}")
    return pack_dictionary(items, version, report, plain)


def slice_grass_strip(strip, prefix):
    """Cut a vertical 4-panel grass strip texture into four square textures."""
    if strip.height % GRASS_SLICES != 0 or strip.width <= 0 or strip.height <= 0:
        raise textures.TextureError(f"grass strip {strip.name!r} has unexpected size {strip.width}x{strip.height}")
    slice_height = strip.height // GRASS_SLICES
    row_bytes = strip.width * 4 if strip.palette is None else strip.width
    level = strip.levels[0]
    if len(level) < strip.height * row_bytes:
        raise textures.TextureError(f"grass strip {strip.name!r} is shorter than its dimensions")
    slices = []
    for index in range(GRASS_SLICES):
        start = index * slice_height * row_bytes
        end = (index + 1) * slice_height * row_bytes
        slices.append(
            textures.Texture(
                f"{prefix}_{index}".encode("ascii"),
                b"",
                strip.filtering,
                strip.width,
                slice_height,
                strip.depth,
                strip.palette,
                [level[start:end]],
            )
        )
    return slices


def find_grass_ground_texture(archive):
    """Locate and decode gras07Si inside the world archive."""
    by_name = {entry[0].lower(): entry for entry in archive.entries}
    for candidate in GRASS_GROUND_TXDS:
        entry = by_name.get(candidate)
        if entry is None:
            continue
        items, _ = read_loose_dictionary(archive.read(entry))
        for item in items:
            if item.name.lower() == GRASS_GROUND_NAME.lower():
                return textures.Texture(
                    GRASS_GROUND_NAME,
                    b"",
                    item.filtering,
                    item.width,
                    item.height,
                    item.depth,
                    item.palette,
                    item.levels[:1],
                )
    raise textures.TextureError("gras07Si was not found in GTA3.IMG")


def build_grass_dictionary(particle_data, archive, report, plain=False):
    """Build models/grass/plant1.txd from PARTICLE.TXD grass strips and GTA3.IMG gras07Si."""
    items, version = read_loose_dictionary(particle_data)
    by_name = {item.name.lower(): item for item in items}
    grass_textures = []
    for strip_name, prefix in GRASS_STRIPS:
        strip = by_name.get(strip_name.encode("ascii"))
        if strip is None:
            raise textures.TextureError(f"PARTICLE.TXD lacks {strip_name}")
        grass_textures.extend(slice_grass_strip(strip, prefix))
    grass_textures.append(find_grass_ground_texture(archive))
    return pack_dictionary(grass_textures, version, report, plain)


def _point_in_polygon(px, py, polygon):
    inside = False
    count = len(polygon)
    for index in range(count):
        x1, y1 = polygon[index]
        x2, y2 = polygon[(index + 1) % count]
        if (y1 > py) != (y2 > py):
            crossing = x1 + (py - y1) * (x2 - x1) / (y2 - y1)
            if px < crossing:
                inside = not inside
    return inside


def _outlined_rgba(size, inside_fn):
    """Render an anti-aliased-free white glyph with a 1-pixel dark border on transparency."""
    mask = [[inside_fn(x, y) for x in range(size)] for y in range(size)]
    pixels = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            offset = (y * size + x) * 4
            if mask[y][x]:
                pixels[offset : offset + 4] = b"\xff\xff\xff\xff"
            else:
                bordered = any(
                    mask[ny][nx]
                    for ny in range(max(0, y - 1), min(size, y + 2))
                    for nx in range(max(0, x - 1), min(size, x + 2))
                )
                if bordered:
                    pixels[offset : offset + 4] = b"\x10\x10\x10\xff"
    return bytes(pixels)


def _procedural_mouse_rgba(size=FRONTEND_PC_SIZE):
    scale = size / 32.0
    vertices = [
        (3.0 * scale, 2.0 * scale),
        (3.0 * scale, 24.0 * scale),
        (9.0 * scale, 19.0 * scale),
        (13.0 * scale, 28.0 * scale),
        (16.0 * scale, 27.0 * scale),
        (12.0 * scale, 18.0 * scale),
        (20.0 * scale, 18.0 * scale),
    ]
    return _outlined_rgba(size, lambda x, y: _point_in_polygon(x + 0.5, y + 0.5, vertices))


def _procedural_crosshair_rgba(size=FRONTEND_PC_SIZE):
    center = (size - 1) / 2.0
    scale = size / 32.0

    def inside(x, y):
        dx = x - center
        dy = y - center
        distance = math.hypot(dx, dy)
        ring = 8.4 * scale <= distance <= 10.3 * scale
        vertical = abs(dx) <= 0.85 * scale and 3.5 * scale <= abs(dy) <= 13.5 * scale
        horizontal = abs(dy) <= 0.85 * scale and 3.5 * scale <= abs(dx) <= 13.5 * scale
        dot = distance <= 1.25 * scale
        return ring or vertical or horizontal or dot

    return _outlined_rgba(size, inside)


def build_frontend_pc_dictionary(report, version=DEFAULT_VERSION):
    """Synthesize models/fronten_pc.txd with original procedural mouse and crosshair icons."""
    mouse = textures.Texture(
        b"mouse",
        b"",
        FRONTEND_PC_FILTERING,
        FRONTEND_PC_SIZE,
        FRONTEND_PC_SIZE,
        32,
        None,
        [_procedural_mouse_rgba(FRONTEND_PC_SIZE)],
    )
    crosshair = textures.Texture(
        b"crosshair",
        b"",
        FRONTEND_PC_FILTERING,
        FRONTEND_PC_SIZE,
        FRONTEND_PC_SIZE,
        32,
        None,
        [_procedural_crosshair_rgba(FRONTEND_PC_SIZE)],
    )
    return pack_dictionary([mouse, crosshair], version, report, plain=True)


def target_path_for(disc_path):
    """Return the PC-relative output path for a loose disc TXD path."""
    upper = disc_path.upper()
    if upper in RENAMED_DICTIONARIES:
        return RENAMED_DICTIONARIES[upper]
    if upper in (LOADSCS_DISC, LOADSUK_DISC):
        return LOADSCS_OUTPUT
    if upper.startswith("MODELS/TXD/LD_") and upper.endswith(".TXD"):
        stem = upper[len("MODELS/TXD/") : -4]
        return f"models/txd/{stem}.txd"
    return upper.lower()


def plan_loose_dictionaries(source):
    """Return the ordered conversion plan for all loose TXDs on a disc image."""
    has_loadscs = LOADSCS_DISC in source.files
    has_loadsuk = LOADSUK_DISC in source.files
    if not has_loadscs and not has_loadsuk:
        raise disc.DiscError(f"disc lacks {LOADSCS_DISC} and {LOADSUK_DISC}")

    plan = []
    seen_outputs = {}

    def add_job(job):
        key = job["output"].lower()
        if key in seen_outputs:
            raise disc.DiscError(
                f"loose output path collision for {job['output']}: {seen_outputs[key]} and {job['source']}"
            )
        seen_outputs[key] = job["source"]
        plan.append(job)

    for disc_path in sorted(source.files):
        if not disc_path.startswith("MODELS/") or not disc_path.endswith(".TXD"):
            continue
        if disc_path == LOADSUK_DISC and has_loadscs:
            continue
        output_path = target_path_for(disc_path)
        plain = output_path.lower() in PLAIN_DICTIONARIES
        renames = {b"loadscuk": b"loadsc0"} if disc_path == LOADSUK_DISC else None
        required = REQUIRED_BUTTON_NAMES if disc_path == "MODELS/PS2BTNS.TXD" else ()
        add_job(
            {
                "kind": "disc_txd",
                "source": disc_path,
                "output": output_path,
                "plain": plain,
                "renames": renames,
                "required_names": required,
            }
        )

    add_job(
        {
            "kind": "grass",
            "source": "MODELS/PARTICLE.TXD+MODELS/GTA3.IMG",
            "output": GRASS_OUTPUT,
            "plain": False,
        }
    )
    add_job(
        {
            "kind": "frontend_pc",
            "source": "procedural",
            "output": FRONTEND_PC_OUTPUT,
            "plain": True,
        }
    )
    return plan


def convert_loose(image_path, output_dir):
    """Convert all loose TXDs from image_path into output_dir and return counts, failures, and rows."""
    image_path = Path(image_path)
    output_dir = Path(output_dir)
    created_output = False
    created_files = []
    with disc.DiscImage(image_path) as source:
        plan = plan_loose_dictionaries(source)
        if not output_dir.exists():
            output_dir.mkdir(parents=True)
            created_output = True
        counts = {}
        failures = {}
        rows = []
        try:
            for job in plan:
                target = disc.resolve_output_path(output_dir, job["output"])
                report = models.Report()
                try:
                    if job["kind"] == "disc_txd":
                        data = convert_loose_dictionary(
                            source.read(job["source"]),
                            report,
                            plain=job["plain"],
                            renames=job["renames"],
                            required_names=job["required_names"],
                        )
                        origin = "converted"
                    elif job["kind"] == "grass":
                        offset, arc_size = source.span("MODELS/GTA3.IMG")
                        with disc.Archive(image_path, offset, arc_size) as archive:
                            data = build_grass_dictionary(
                                source.read("MODELS/PARTICLE.TXD"), archive, report, job["plain"]
                            )
                        origin = "derived"
                    elif job["kind"] == "frontend_pc":
                        data = build_frontend_pc_dictionary(report)
                        origin = "generated"
                    else:
                        raise disc.DiscError(f"unknown job kind: {job['kind']}")
                except (disc.DiscError, models.ModelError, textures.TextureError) as error:
                    failures[job["output"]] = str(error)
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                try:
                    target.write_bytes(data)
                except BaseException:
                    target.unlink(missing_ok=True)
                    raise
                created_files.append(target)
                counts[job["output"]] = report.counts
                rows.append((origin, len(data), job["output"], job["source"]))
        except BaseException:
            if created_output:
                shutil.rmtree(output_dir, ignore_errors=True)
            else:
                for path in created_files:
                    try:
                        path.unlink(missing_ok=True)
                    except OSError:
                        pass
            raise
        return counts, failures, rows


def load_required_paths(list_path):
    """Parse all required relative paths from game-files.list."""
    paths = []
    for line in Path(list_path).read_text(encoding="utf-8").splitlines():
        stripped = line.strip()
        if stripped.startswith("required "):
            paths.append(stripped.split(None, 1)[1].strip())
    return paths


def audit_required_files(source, required_paths):
    """Classify every required game path against a PS2 disc image."""
    renamed_by_target = {target.lower(): disc_path for disc_path, target in RENAMED_DICTIONARIES.items()}
    rows = []
    for path in required_paths:
        lower = path.lower()
        upper = path.upper()
        if lower == FRONTEND_PC_OUTPUT.lower():
            rows.append((path, "generated_loose", "procedural mouse + crosshair"))
        elif lower == GRASS_OUTPUT.lower():
            if "MODELS/PARTICLE.TXD" in source.files and "MODELS/GTA3.IMG" in source.files:
                rows.append((path, "derived_loose", "MODELS/PARTICLE.TXD + MODELS/GTA3.IMG"))
            else:
                rows.append((path, "missing", "PARTICLE.TXD or GTA3.IMG absent"))
        elif lower == LOADSCS_OUTPUT.lower():
            if LOADSCS_DISC in source.files:
                rows.append((path, "converted_loose", LOADSCS_DISC))
            elif LOADSUK_DISC in source.files:
                rows.append((path, "converted_loose", f"{LOADSUK_DISC} (loadscuk -> loadsc0)"))
            else:
                rows.append((path, "missing", "LOADSCS.TXD and LOADSUK.TXD absent"))
        elif lower in renamed_by_target:
            disc_name = renamed_by_target[lower]
            if disc_name in source.files:
                rows.append((path, "converted_loose", disc_name))
            else:
                rows.append((path, "missing", f"{disc_name} absent"))
        elif lower.endswith(".txd"):
            if upper in source.files:
                mode = "plain 32-bit" if lower in PLAIN_DICTIONARIES else "palettised"
                rows.append((path, "converted_loose", f"{upper} ({mode})"))
            else:
                rows.append((path, "missing", "texture dictionary absent"))
        elif lower in ARCHIVE_PATHS:
            if upper in source.files:
                rows.append((path, "converted_archive", upper))
            else:
                rows.append((path, "missing", "archive absent"))
        elif upper in source.files:
            rows.append((path, "disc_direct", upper))
        elif lower.startswith("audio/sfx/"):
            pak = f"{upper}01.PAK"
            if pak in source.files:
                rows.append((path, "absent_audio_pak", f"{pak} (PS2 ADPCM SFX pack)"))
            else:
                rows.append((path, "missing", f"{pak} absent"))
        elif lower.startswith("audio/streams/"):
            pak = f"{upper}.PAK"
            if pak in source.files:
                rows.append((path, "absent_audio_pak", f"{pak} (PS2 ADPCM stream pack)"))
            else:
                rows.append((path, "missing", f"{pak} absent"))
        elif lower in OPTIONAL_LANGUAGES:
            rows.append((path, "absent_language", "English only (TEXT/AMERICAN.GXT)"))
        else:
            rows.append((path, "missing", "absent from disc"))
    return rows


def main(arguments=None):
    parser = argparse.ArgumentParser(description="Convert loose PS2 texture dictionaries to PC form.")
    parser.add_argument("--disc", type=Path, required=True, help="disc image, read in place")
    parser.add_argument("--output", type=Path, required=True, help="output folder to create; must not exist")
    parser.add_argument("--game-files", type=Path, default=None, help="optional game-files.list for coverage audit")
    options = parser.parse_args(arguments)
    if options.output.exists() or options.output.is_symlink():
        parser.error(f"{options.output} exists already")
    created_output = False
    created_sidecars = []
    try:
        disc_path = options.disc.resolve()
        audit_rows = None
        if options.game_files is not None:
            required_paths = load_required_paths(options.game_files)
            with disc.DiscImage(disc_path) as source:
                audit_rows = audit_required_files(source, required_paths)
        beside = options.output.parent
        manifest_path = beside / f"{options.output.name}-loose-manifest.tsv"
        report_path = beside / f"{options.output.name}-loose-report.json"
        audit_path = beside / f"{options.output.name}-audit.tsv"
        sidecars = [manifest_path, report_path]
        if audit_rows is not None:
            sidecars.append(audit_path)
        for sidecar in sidecars:
            if sidecar.is_dir():
                raise disc.DiscError(f"sidecar path is a directory: {sidecar}")
        try:
            counts, failures, rows = convert_loose(disc_path, options.output)
            created_output = True
            manifest_lines = [f"{origin}\t{size}\t{path}\t{source}\n" for origin, size, path, source in rows]
            created_sidecars.append(manifest_path)
            manifest_path.write_text("".join(manifest_lines), encoding="utf-8")
            report = {"counts": counts, "failures": failures}
            created_sidecars.append(report_path)
            report_path.write_text(
                json.dumps(report, indent=1, sort_keys=True) + "\n", encoding="utf-8"
            )
            if audit_rows is not None:
                audit_lines = [f"{status}\t{path}\t{detail}\n" for path, status, detail in audit_rows]
                created_sidecars.append(audit_path)
                audit_path.write_text("".join(audit_lines), encoding="utf-8")
        except BaseException:
            for sidecar in created_sidecars:
                try:
                    sidecar.unlink(missing_ok=True)
                except OSError:
                    pass
            if created_output:
                shutil.rmtree(options.output, ignore_errors=True)
            raise
    except (OSError, disc.DiscError, models.ModelError, textures.TextureError) as error:
        print(f"loose: {error}", file=sys.stderr)
        return 2
    for path, reason in failures.items():
        print(f"failed: {path}: {reason}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
