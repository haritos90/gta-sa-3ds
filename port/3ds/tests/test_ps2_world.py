#!/usr/bin/env python3

import contextlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
# Worker processes import the converter's modules by name, so its folder stays on the path
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tools" / "ps2-world"))

import convert
import disc
import models
import textures

VERSION = 0x1803FFFF
SECTOR = 2048


def chunk(kind, *parts):
    data = b"".join(parts)
    return struct.pack("<III", kind, len(data), VERSION) + data


def struct_chunk(layout, *values):
    return chunk(models.STRUCT, struct.pack(layout, *values))


# A disc image


def disc_record(name, sector, size, folder=False):
    length = 33 + len(name) + (len(name) + 1) % 2
    record = bytearray(length)
    record[0] = length
    struct.pack_into("<I", record, 2, sector)
    struct.pack_into("<I", record, 10, size)
    record[25] = 2 if folder else 0
    record[32] = len(name)
    record[33 : 33 + len(name)] = name
    return bytes(record)


def disc_image(files):
    """Return an ISO 9660 image of files by path, with one directory sector for each folder."""
    folders = {""}
    for path in files:
        parts = path.split("/")[:-1]
        folders |= {"/".join(parts[: depth + 1]) for depth in range(len(parts))}
    folders = sorted(folders)
    sectors = {folder: 17 + number for number, folder in enumerate(folders)}
    next_sector = 17 + len(folders)
    records = {folder: disc_record(b"\0", 0, 0, True) + disc_record(b"\1", 0, 0, True) for folder in folders}
    for folder in folders[1:]:
        parent, _, name = folder.rpartition("/")
        records[parent] += disc_record(name.encode(), sectors[folder], SECTOR, True)
    body = b""
    for path, data in files.items():
        parent, _, name = path.rpartition("/")
        records[parent] += disc_record(name.encode() + b";1", next_sector, len(data))
        body += data.ljust((len(data) + SECTOR - 1) // SECTOR * SECTOR, b"\0")
        next_sector += (len(data) + SECTOR - 1) // SECTOR
    volume = bytearray(SECTOR)
    volume[:6] = b"\1CD001"
    root = disc_record(b"\0", sectors[""], SECTOR, True)
    volume[156 : 156 + len(root)] = root
    tables = b"".join(records[folder].ljust(SECTOR, b"\0") for folder in folders)
    return bytes(16 * SECTOR) + bytes(volume) + tables + body


def archive(entries):
    with tempfile.TemporaryDirectory() as folder:
        target = Path(folder) / "archive.img"
        writer = disc.ArchiveWriter(target, len(entries))
        for name, data in entries:
            writer.add(name, data)
        writer.close()
        return target.read_bytes()


# Pictures in the disc's form


def upload(across, down, data):
    registers = struct.pack("<6Q", 0, 0x51, down << 32 | across, 0x52, 0, 0x53)
    return struct.pack("<4I", 3, 0x10000000, 0xE, 0) + registers + struct.pack("<4I", len(data) // 16, 0, 0, 0) + data


def to_blocks(rows, width, height):
    """Put a row-ordered picture into the disc's order."""
    places = textures.block_order(width, height)(range(width * height))
    out = bytearray(width * height)
    for value, place in zip(rows, places):
        out[place] = value
    return bytes(out)


def join_nibbles(values):
    return bytes(values[i] | values[i + 1] << 4 for i in range(0, len(values), 2))


def grey_palette(depth, alpha=lambda index: 128):
    colours = [bytes((index, 255 - index, 7, alpha(index))) for index in range(1 << depth)]
    if depth == 8:
        colours = [colours[index & ~0x18 | (index & 8) << 1 | (index & 16) >> 1] for index in range(256)]
    return b"".join(colours)


def disc_texture(name, width, height, depth, levels, palette=b"", raster=0):
    """Return a texture chunk; levels are (width, height, rows) as uploaded."""
    data = b""
    for across, down, rows in levels:
        if depth == 32:
            data += upload(across, down, rows)
        else:
            blocks = to_blocks(rows, across, down)
            data += upload(across // 2, down // 2, join_nibbles(blocks) if depth == 4 else blocks)
    colours = upload(8 if depth == 4 else 16, 2 if depth == 4 else 16, palette) if palette else b""
    raster |= textures.RASTER_HAS_HEADERS | (textures.RASTER_MIPMAP if len(levels) > 1 else 0)
    head = struct.pack("<4I", width, height, depth, raster) + bytes(32) + struct.pack("<4I", len(data), len(colours), 0, 0)
    return chunk(
        textures.NATIVE_TEXTURE,
        chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
        chunk(2, name.ljust(4 * (len(name) // 4 + 1), b"\0")),
        chunk(2, bytes(4)),
        chunk(models.STRUCT, chunk(models.STRUCT, head), chunk(models.STRUCT, data, colours)),
        chunk(models.EXTENSION),
    )


def disc_dictionary(*members):
    head = struct_chunk("<HH", len(members), 6)
    return chunk(textures.DICTIONARY, head, *members, chunk(models.EXTENSION))


class PcTexture:
    """The fields and levels of one texture of a PC dictionary."""

    def __init__(self, data):
        fields = struct.unpack_from("<II32s32sIIHHBBBB", data, 0)
        self.platform, self.filtering, name, _, self.raster, self.format = fields[:6]
        self.width, self.height, self.depth, count, _, self.flags = fields[6:]
        self.name = name.split(b"\0")[0]
        size = 128 if self.raster & textures.RASTER_PALETTE_4 else 1024 if self.raster & textures.RASTER_PALETTE_8 else 0
        self.palette = data[88 : 88 + size]
        self.levels = []
        offset = 88 + size
        for _ in range(count):
            length = struct.unpack_from("<I", data, offset)[0]
            self.levels.append(data[offset + 4 : offset + 4 + length])
            offset += 4 + length
        assert offset == len(data)


def pc_textures(data):
    dictionary = models.parse_file(data, {textures.DICTIONARY, textures.NATIVE_TEXTURE})[0]
    return [PcTexture(native.child(models.STRUCT).data) for native in dictionary.all(textures.NATIVE_TEXTURE)]


# Models in the disc's form


def unpack_command(slot, kind, count, data):
    return struct.pack("<I", (0x60 | kind) << 24 | count << 16 | slot) + data.ljust((len(data) + 3) & ~3, b"\0")


def batch(positions, skipped=(), texcoords=None, colours=None, normals=None, weights=None):
    """Return the VIF commands of one batch of strip vertices."""
    count = len(positions)
    rows = [struct.pack("<3hH", *place, 0x8000 if i in skipped else 0) for i, place in enumerate(positions)]
    out = unpack_command(models.SLOT_POSITION, 0xD, count, b"".join(rows))
    if texcoords:
        out += unpack_command(models.SLOT_TEXCOORD, 0x5, count, b"".join(struct.pack("<2h", *pair) for pair in texcoords))
    if colours:
        out += unpack_command(models.SLOT_COLOUR, 0xD, count, b"".join(struct.pack("<4H", *values) for values in colours))
    if normals:
        out += unpack_command(models.SLOT_NORMAL, 0xA, count, b"".join(struct.pack("<3b", *values) for values in normals))
    if weights:
        out += unpack_command(models.SLOT_WEIGHT, 0xC, count, b"".join(weights))
    return out + struct.pack("<I", models.VIF_SET_COUNT << 24 | count)


def native_mesh(*batches):
    data = b"".join(batches)
    data = data.ljust((len(data) + 15) & ~15, b"\0")
    return struct.pack("<4I", 7 << 28 | len(data) // 16, 0, 0, 0) + data


def disc_geometry(meshes, flags, extra=b""):
    """Return a native geometry whose mesh i uses material i."""
    native = chunk(models.STRUCT, struct.pack("<I", 4), *(struct.pack("<II", len(mesh), 0) + mesh for mesh in meshes))
    mesh_list = struct.pack("<3I", 1, len(meshes), 0) + b"".join(struct.pack("<II", 0, i) for i in range(len(meshes)))
    material = chunk(
        models.MATERIAL,
        struct_chunk("<7I", 0, 0xFFFFFFFF, 0, 1, 0, 0, 0),
        chunk(
            models.TEXTURE,
            struct_chunk("<I", 0x12341106),
            chunk(2, b"wall"),
            chunk(2, bytes(4)),
            chunk(models.EXTENSION, chunk(models.SKY_MIPMAP, bytes(4))),
        ),
        chunk(models.EXTENSION),
    )
    head = struct_chunk("<4I4f2I", models.FLAG_NATIVE | flags | 1 << 16, 9, 9, 1, 1.0, 2.0, 3.0, 4.0, 0, 0)
    materials = chunk(models.MATERIAL_LIST, struct_chunk("<I", len(meshes)), material * len(meshes))
    extension = chunk(models.EXTENSION, chunk(models.MESH_LIST, mesh_list), chunk(models.NATIVE_DATA, native), extra)
    return chunk(models.GEOMETRY, head, materials, extension)


def disc_model(geometry, pipeline=0, clump_extra=b""):
    atomic_parts = chunk(models.RIGHT_TO_RENDER, struct.pack("<II", models.SKY_PIPELINE, pipeline))
    return chunk(
        models.CLUMP,
        struct_chunk("<3I", 1, 0, 0),
        chunk(models.GEOMETRY_LIST, struct_chunk("<I", 1), geometry),
        chunk(models.ATOMIC, struct_chunk("<4I", 0, 0, 5, 0), chunk(models.EXTENSION, atomic_parts)),
        chunk(models.EXTENSION, clump_extra),
    )


class PcGeometry:
    """The arrays of the first geometry of a PC model."""

    def __init__(self, data):
        clump = models.parse_file(data)[0]
        geometry = clump.child(models.GEOMETRY_LIST).child(models.GEOMETRY)
        body = geometry.child(models.STRUCT).data
        self.flags, triangles, count, _ = struct.unpack_from("<4I", body, 0)
        offset = 16
        if self.flags & models.FLAG_PRELIT:
            self.colours = list(struct.iter_unpack("<4B", body[offset : offset + 4 * count]))
            offset += 4 * count
        self.texcoords = list(struct.iter_unpack("<2f", body[offset : offset + 8 * count]))
        offset += 8 * count
        rows = struct.iter_unpack("<4H", body[offset : offset + 8 * triangles])
        self.triangles = [((a, b, c), material) for b, a, material, c in rows]
        offset += 8 * triangles
        self.sphere = struct.unpack_from("<4f", body, offset)
        offset += 24
        self.positions = list(struct.iter_unpack("<3f", body[offset : offset + 12 * count]))
        offset += 12 * count
        if self.flags & models.FLAG_NORMALS:
            self.normals = list(struct.iter_unpack("<3f", body[offset : offset + 12 * count]))
            offset += 12 * count
        assert offset == len(body)
        self.extension = geometry.child(models.EXTENSION)
        self.materials = geometry.child(models.MATERIAL_LIST)
        self.atomic = clump.child(models.ATOMIC).child(models.EXTENSION)
        self.strips = []
        mesh_list = self.extension.child(models.MESH_LIST).data
        _, meshes, self.strip_total = struct.unpack_from("<3I", mesh_list, 0)
        offset = 12
        for _ in range(meshes):
            length, material = struct.unpack_from("<II", mesh_list, offset)
            self.strips.append((list(struct.unpack_from(f"<{length}I", mesh_list, offset + 8)), material))
            offset += 8 + 4 * length

    def strip_triangles(self):
        """Return the triangles that the strips draw, turned as a strip turns them."""
        out = []
        for indices, material in self.strips:
            for i in range(len(indices) - 2):
                a, b, c = indices[i : i + 3]
                if a != b and b != c and a != c:
                    out.append(((b, a, c) if i & 1 else (a, b, c), material))
        return out


def turned(triangle):
    """Return a triangle that starts at its smallest index and keeps its turning."""
    first = triangle.index(min(triangle))
    return triangle[first:] + triangle[:first]


SQUARE = [(0, 0, 0), (1024, 0, 0), (0, 1024, 0), (1024, 1024, 0)]
FLAT = [(0, 0), (4096, 0), (0, 4096), (4096, 4096)]


class DiscTest(unittest.TestCase):
    def test_image_lists_files_of_folders(self):
        files = {"MODELS/A.IMG": b"first", "DATA/MAPS/B.IPL": b"x" * 3000, "TOP.TXT": b"top"}
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "disc.iso"
            target.write_bytes(disc_image(files))
            with disc.DiscImage(target) as image:
                self.assertEqual({name: image.read(name) for name in image.files}, files)
                self.assertEqual(image.read("data/maps/b.ipl"), files["DATA/MAPS/B.IPL"])
                with self.assertRaises(disc.DiscError):
                    image.span("NONE")

    def test_file_without_volume_descriptor_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "disc.iso"
            target.write_bytes(bytes(40000))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(target)

    def test_archive_returns_what_was_written(self):
        entries = [("a.dff", b"1" * 5000), ("b.txd", b"2"), ("empty.col", b"")]
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "archive.img"
            target.write_bytes(bytes(SECTOR) + archive(entries))
            with disc.Archive(target, SECTOR) as source:
                self.assertEqual([entry[0] for entry in source.entries], [name for name, _ in entries])
                for entry, (_, data) in zip(source.entries, entries):
                    self.assertEqual(source.read(entry).rstrip(b"\0"), data)

    def test_archive_checks_its_number_of_entries(self):
        with tempfile.TemporaryDirectory() as folder:
            out_path = Path(folder) / "archive.img"
            writer = disc.ArchiveWriter(out_path, 2)
            writer.add("a.dff", b"1")
            with self.assertRaises(disc.DiscError):
                writer.close()
            self.assertTrue(writer.file.closed)
            self.assertFalse(out_path.exists())
            with self.assertRaises(disc.DiscError):
                writer.add("a" * 24, b"1")

    def test_disc_image_rejects_corrupt_directory_records_and_cycles(self):
        with tempfile.TemporaryDirectory() as folder:
            base = bytearray(disc_image({"TOP.TXT": b"hello"}))
            root_off = 17 * SECTOR

            # Record length below ISO 9660 minimum (34 bytes).
            short_rec = bytearray(base)
            short_rec[root_off] = 20
            path = Path(folder) / "short_rec.iso"
            path.write_bytes(bytes(short_rec))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(path)

            # Record crossing a 2048-byte sector boundary inside a two-sector directory.
            two_sec_base = bytearray(base)
            # Extend image by one sector and point root directory to two sectors at sector 17.
            struct.pack_into("<I", two_sec_base, 16 * SECTOR + 156 + 10, 2 * SECTOR)
            two_sec_base.extend(bytes(SECTOR))
            pad_rec = bytearray(200)
            pad_rec[0] = 200
            pad_rec[32] = 1
            pad_rec[33] = 0
            cross_rec = bytearray(60)
            cross_rec[0] = 60
            cross_rec[32] = 1
            cross_rec[33] = 0
            two_sec_base[root_off : root_off + 2000] = bytes(pad_rec) * 10
            two_sec_base[root_off + 2000 : root_off + 2060] = bytes(cross_rec)
            path = Path(folder) / "cross_sec.iso"
            path.write_bytes(bytes(two_sec_base))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(path)

            # Record extending past directory byte size within the same sector.
            over_len = bytearray(base)
            struct.pack_into("<I", over_len, 16 * SECTOR + 156 + 10, 50)
            over_len[root_off] = 60
            path = Path(folder) / "over_len.iso"
            path.write_bytes(bytes(over_len))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(path)

            # Record whose file identifier length exceeds the record length.
            bad_name = bytearray(base)
            bad_name[root_off + 32] = 20
            path = Path(folder) / "bad_name.iso"
            path.write_bytes(bytes(bad_name))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(path)

            # Directory cycle where a subdirectory points back to the root sector.
            cyclic = bytearray(base)
            recs = (
                disc_record(b"\0", 17, SECTOR, True)
                + disc_record(b"\1", 17, SECTOR, True)
                + disc_record(b"LOOP", 17, SECTOR, True)
            )
            cyclic[root_off : root_off + SECTOR] = recs.ljust(SECTOR, b"\0")
            path = Path(folder) / "cycle.iso"
            path.write_bytes(bytes(cyclic))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(path)

    def test_archive_rejects_truncated_header_directory_and_entry(self):
        with tempfile.TemporaryDirectory() as folder:
            # Header shorter than 8 bytes.
            short_hdr = Path(folder) / "short_hdr.img"
            short_hdr.write_bytes(b"VER2\x01")
            with self.assertRaises(disc.DiscError):
                disc.Archive(short_hdr)

            # Directory declares more entries than the file can hold.
            short_dir = Path(folder) / "short_dir.img"
            short_dir.write_bytes(struct.pack("<4sI", disc.IMG_MAGIC, 10) + bytes(16))
            with self.assertRaises(disc.DiscError):
                disc.Archive(short_dir)

            # Entry payload truncated past EOF.
            full = archive([("a.dff", b"x" * 4096)])
            trunc_entry = Path(folder) / "trunc_entry.img"
            trunc_entry.write_bytes(full[:-512])
            with disc.Archive(trunc_entry) as source:
                with self.assertRaises(disc.DiscError):
                    source.read(source.entries[0])

    def test_disc_image_hardening_traversal_overlap_depth_pvd_dup_multi_extent(self):
        with tempfile.TemporaryDirectory() as folder:
            base = bytearray(disc_image({"TOP.TXT": b"hello"}))
            root_off = 17 * SECTOR

            # Path traversal and invalid ISO 9660 entry names.
            for idx, bad_name in enumerate(
                (b"..;1", b".;1", b"A/B;1", b"A\\B;1", b"C:X;1", b"BAD\x01NAME;1", b"...;1")
            ):
                mut = bytearray(base)
                recs = (
                    disc_record(b"\0", 17, SECTOR, True)
                    + disc_record(b"\1", 17, SECTOR, True)
                    + disc_record(bad_name, 18, 5, False)
                )
                mut[root_off : root_off + SECTOR] = recs.ljust(SECTOR, b"\0")
                p = Path(folder) / f"bad_name_{idx}.iso"
                p.write_bytes(bytes(mut))
                with self.subTest(bad_name=bad_name), self.assertRaises(disc.DiscError):
                    disc.DiscImage(p)

            # Corrupt PVD root record: short length, non-directory flag, sector < 17.
            for label, patch_fn in (
                ("short_root", lambda buf: buf.__setitem__(16 * SECTOR + 156, 20)),
                ("non_dir_root", lambda buf: buf.__setitem__(16 * SECTOR + 156 + 25, 0)),
                ("low_sector_root", lambda buf: struct.pack_into("<I", buf, 16 * SECTOR + 158, 16)),
            ):
                mut = bytearray(base)
                patch_fn(mut)
                p = Path(folder) / f"{label}.iso"
                p.write_bytes(bytes(mut))
                with self.subTest(pvd=label), self.assertRaises(disc.DiscError):
                    disc.DiscImage(p)

            # Multi-sector directory extent overlap (root covers 17..18, subdir points to 18).
            overlap = bytearray(19 * SECTOR)
            overlap[: 17 * SECTOR] = base[: 17 * SECTOR]
            struct.pack_into("<I", overlap, 16 * SECTOR + 156 + 10, 2 * SECTOR)
            recs = (
                disc_record(b"\0", 17, 2 * SECTOR, True)
                + disc_record(b"\1", 17, 2 * SECTOR, True)
                + disc_record(b"SUB", 18, SECTOR, True)
            )
            overlap[root_off : root_off + SECTOR] = recs.ljust(SECTOR, b"\0")
            p = Path(folder) / "overlap.iso"
            p.write_bytes(bytes(overlap))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(p)

            # Duplicate normalized paths in same directory.
            dup = bytearray(base)
            recs = (
                disc_record(b"\0", 17, SECTOR, True)
                + disc_record(b"\1", 17, SECTOR, True)
                + disc_record(b"SAME.TXT;1", 18, 5, False)
                + disc_record(b"SAME.TXT;2", 18, 5, False)
            )
            dup[root_off : root_off + SECTOR] = recs.ljust(SECTOR, b"\0")
            p = Path(folder) / "dup.iso"
            p.write_bytes(bytes(dup))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(p)

            # Multi-extent flag (0x80) rejected.
            multi = bytearray(base)
            rec = bytearray(disc_record(b"BIG.BIN;1", 18, 5, False))
            rec[25] |= disc.MULTI_EXTENT_FLAG
            recs = (
                disc_record(b"\0", 17, SECTOR, True)
                + disc_record(b"\1", 17, SECTOR, True)
                + bytes(rec)
            )
            multi[root_off : root_off + SECTOR] = recs.ljust(SECTOR, b"\0")
            p = Path(folder) / "multi.iso"
            p.write_bytes(bytes(multi))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(p)

            # Directory recursion depth exceeding MAX_DIR_DEPTH.
            depth_count = disc.MAX_DIR_DEPTH + 2
            deep = bytearray((17 + depth_count) * SECTOR)
            deep[: 17 * SECTOR] = base[: 17 * SECTOR]
            for d in range(depth_count):
                sec = 17 + d
                recs = disc_record(b"\0", sec, SECTOR, True) + disc_record(b"\1", max(17, sec - 1), SECTOR, True)
                if d + 1 < depth_count:
                    recs += disc_record(f"D{d}".encode(), sec + 1, SECTOR, True)
                deep[sec * SECTOR : (sec + 1) * SECTOR] = recs.ljust(SECTOR, b"\0")
            p = Path(folder) / "deep.iso"
            p.write_bytes(bytes(deep))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(p)

            # Corrupt huge directory size fails fast before allocating a sector set.
            huge_dir = bytearray(base)
            struct.pack_into("<I", huge_dir, 16 * SECTOR + 156 + 10, 0xFFFFFFFF)
            p = Path(folder) / "huge_dir.iso"
            p.write_bytes(bytes(huge_dir))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(p)

            # Regular file pointing into system/PVD sectors (< 17) is rejected.
            low_file = bytearray(base)
            recs = (
                disc_record(b"\0", 17, SECTOR, True)
                + disc_record(b"\1", 17, SECTOR, True)
                + disc_record(b"SYS.BIN;1", 16, 16, False)
            )
            low_file[root_off : root_off + SECTOR] = recs.ljust(SECTOR, b"\0")
            p = Path(folder) / "low_file.iso"
            p.write_bytes(bytes(low_file))
            with self.assertRaises(disc.DiscError):
                disc.DiscImage(p)

            # Embedded NUL in resolve_output_path raises DiscError.
            with self.assertRaises(disc.DiscError):
                disc.resolve_output_path(folder, "bad\0name")

            # Audio pack name validation rejects unsafe characters, length > 8, and duplicates.
            bad_pack = b"BAD/NAME\0" + bytes(disc.PAK_FILE_RECORD_SIZE - 9)
            with self.assertRaises(disc.DiscError):
                disc._parse_audio_pack_names(bad_pack, disc.PAK_FILE_RECORD_SIZE, "PAKFILES.DAT")
            dup_pack = (
                b"GENRL\0\0\0\0" + bytes(disc.PAK_FILE_RECORD_SIZE - 9)
            ) * 2
            with self.assertRaises(disc.DiscError):
                disc._parse_audio_pack_names(dup_pack, disc.PAK_FILE_RECORD_SIZE, "PAKFILES.DAT")
            long_pack = b"ABCDEFGHI" + bytes(disc.PAK_FILE_RECORD_SIZE - 9)
            with self.assertRaises(disc.DiscError):
                disc._parse_audio_pack_names(long_pack, disc.PAK_FILE_RECORD_SIZE, "PAKFILES.DAT")

    def test_archive_bounds_realsize_overlap_and_writer_guards(self):
        with tempfile.TemporaryDirectory() as folder:
            # Archive bounded by explicit size rejects entry reading past archive span even if file has trailing bytes.
            img = archive([("a.dff", b"A" * 4096)])
            padded = Path(folder) / "padded.img"
            padded.write_bytes(img + b"TRAILING" * 512)
            with disc.Archive(padded, 0, size=len(img) - 1024) as bounded:
                with self.assertRaises(disc.DiscError):
                    bounded.read(bounded.entries[0])
            with self.assertRaises(disc.DiscError):
                disc.Archive(padded, -1)
            with self.assertRaises(disc.DiscError):
                disc.Archive(padded, 0, size=-1)
            with self.assertRaises(disc.DiscError):
                disc.Archive(padded, 0, size=len(img) + 100000)

            # IMG v2 realSize override honored (streaming_size=1, real_size=2 -> reads 4096 bytes).
            real_buf = bytearray(3 * SECTOR)
            struct.pack_into("<4sI", real_buf, 0, disc.IMG_MAGIC, 1)
            disc.IMG_ENTRY.pack_into(real_buf, 8, 1, 1, 2, b"real.dff")
            real_buf[SECTOR : 2 * SECTOR] = b"X" * SECTOR
            real_buf[2 * SECTOR : 3 * SECTOR] = b"Y" * SECTOR
            real_path = Path(folder) / "realsize.img"
            real_path.write_bytes(bytes(real_buf))
            with disc.Archive(real_path) as arc:
                self.assertEqual(arc.entries[0], ("real.dff", 1, 2))
                self.assertEqual(arc.read(arc.entries[0]), b"X" * SECTOR + b"Y" * SECTOR)

            # Entry overlapping header/directory (sector 0) is rejected.
            overlap_buf = bytearray(2 * SECTOR)
            struct.pack_into("<4sI", overlap_buf, 0, disc.IMG_MAGIC, 1)
            disc.IMG_ENTRY.pack_into(overlap_buf, 8, 0, 1, 0, b"bad.dff")
            overlap_path = Path(folder) / "overlap.img"
            overlap_path.write_bytes(bytes(overlap_buf))
            with self.assertRaises(disc.DiscError):
                disc.Archive(overlap_path)

            # ArchiveWriter guards: negative count, NUL, non-latin1, overflow count, abort cleanup.
            with self.assertRaises(disc.DiscError):
                disc.ArchiveWriter(Path(folder) / "neg.img", -1)
            wpath = Path(folder) / "guard.img"
            with disc.ArchiveWriter(wpath, 1) as writer:
                with self.assertRaises(disc.DiscError):
                    writer.add("bad\0.dff", b"1")
                with self.assertRaises(disc.DiscError):
                    writer.add("bad\u2603.dff", b"1")
                writer.add("ok.dff", b"1")
                with self.assertRaises(disc.DiscError):
                    writer.add("extra.dff", b"2")
            self.assertTrue(wpath.is_file())
            abort_path = Path(folder) / "abort.img"
            with self.assertRaises(RuntimeError):
                with disc.ArchiveWriter(abort_path, 1):
                    raise RuntimeError("boom")
            self.assertFalse(abort_path.exists())


class TextureTest(unittest.TestCase):
    def test_block_order_matches_the_graphics_memory(self):
        # Bytes of a 16 x 4 column of 8-bit pixels, and words of an 8 x 2 column of 32-bit ones
        first = [0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54]
        third = [33, 37, 49, 53, 1, 5, 17, 21, 35, 39, 51, 55, 3, 7, 19, 23]
        words = [0, 1, 4, 5, 8, 9, 12, 13]
        sent = bytes((i * 7 + i // 256) & 255 for i in range(256))
        memory = bytearray(256)
        for y in range(8):
            for x in range(8):
                word = y // 2 * 16 + words[x] + (y & 1) * 2
                memory[word * 4 : word * 4 + 4] = sent[(y * 8 + x) * 4 : (y * 8 + x) * 4 + 4]
        expected = bytearray()
        for y in range(16):
            column, row = divmod(y, 4)
            for x in range(16):
                place = (third if row >= 2 else first)[x ^ (column & 1) * 4] + (row & 1) * 8
                expected.append(memory[column * 64 + place])
        self.assertEqual(bytes(textures.block_order(16, 16)(sent)), bytes(expected))

    def test_eight_bit_picture_keeps_indices_and_colours(self):
        rows = bytes((x * 3 + y * 5) & 255 for y in range(16) for x in range(32))
        data = disc_dictionary(disc_texture(b"wall", 32, 16, 8, [(32, 16, rows)], grey_palette(8)))
        report = models.Report()
        texture = pc_textures(textures.convert_dictionary(data, report))[0]
        self.assertEqual((texture.name, texture.width, texture.height, texture.depth), (b"wall", 32, 16, 8))
        self.assertEqual((texture.platform, texture.filtering, texture.flags), (9, 0x1106, 0))
        self.assertEqual(texture.raster, textures.RASTER_888 | textures.RASTER_PALETTE_8)
        self.assertEqual(texture.levels, [rows])
        self.assertEqual(texture.palette, b"".join(bytes((i, 255 - i, 7, 255)) for i in range(256)))
        self.assertEqual(report.counts["textures of 8 bits"], 1)

    def test_four_bit_picture_is_packed_low_pixel_first(self):
        rows = bytes((x + y) & 15 for y in range(16) for x in range(16))
        padded = b"".join(rows[y * 16 : (y + 1) * 16] + bytes(16) for y in range(16))
        data = disc_dictionary(disc_texture(b"wall", 16, 16, 4, [(32, 16, padded)], grey_palette(4)))
        texture = pc_textures(textures.convert_dictionary(data, models.Report()))[0]
        self.assertEqual(texture.raster, textures.RASTER_888 | textures.RASTER_PALETTE_4)
        self.assertEqual(texture.levels, [join_nibbles(rows)])
        self.assertEqual(texture.palette[:8], bytes((0, 255, 7, 255, 1, 254, 7, 255)))
        self.assertEqual(texture.palette[64:], bytes(64))

    def test_padded_picture_loses_its_padding(self):
        rows = bytes(x if x < 16 else 9 for y in range(16) for x in range(32))
        data = disc_dictionary(disc_texture(b"thin", 16, 8, 4, [(32, 16, rows)], grey_palette(4)))
        texture = pc_textures(textures.convert_dictionary(data, models.Report()))[0]
        self.assertEqual(texture.levels, [join_nibbles(bytes(range(16)) * 8)])

    def test_alpha_counts_only_when_a_pixel_uses_it(self):
        palette = grey_palette(4, lambda index: 64 if index == 5 else 128)
        without = bytes(32 * 16)
        with_alpha = bytes([5]) + bytes(32 * 16 - 1)
        data = disc_dictionary(
            disc_texture(b"a", 16, 16, 4, [(32, 16, without)], palette),
            disc_texture(b"b", 16, 16, 4, [(32, 16, with_alpha)], palette),
        )
        first, second = pc_textures(textures.convert_dictionary(data, models.Report()))
        self.assertEqual((first.flags, first.format), (0, textures.D3D_X8R8G8B8))
        self.assertEqual((second.flags, second.format), (1, textures.D3D_A8R8G8B8))
        self.assertEqual(second.palette[5 * 4 + 3], 128)

    def test_levels_of_the_disc_are_kept(self):
        levels = [(32, 32, bytes([1]) * 1024), (16, 16, bytes([2]) * 256)]
        data = disc_dictionary(disc_texture(b"wall", 32, 32, 8, levels, grey_palette(8)))
        texture = pc_textures(textures.convert_dictionary(data, models.Report()))[0]
        self.assertTrue(texture.raster & textures.RASTER_MIPMAP)
        self.assertEqual(texture.levels, [rows for _, _, rows in levels])

    def test_true_colours_swap_red_and_blue(self):
        rows = bytes((1, 2, 3, 128)) * 64
        data = disc_dictionary(disc_texture(b"sign", 8, 8, 32, [(8, 8, rows)]))
        texture = pc_textures(textures.convert_dictionary(data, models.Report()))[0]
        self.assertEqual((texture.depth, texture.raster), (32, textures.RASTER_888))
        self.assertEqual(texture.levels, [bytes((3, 2, 1, 255)) * 64])

    def test_plain_dictionary_has_no_palette_and_one_level(self):
        levels = [(32, 32, bytes([1]) * 1024), (16, 16, bytes([2]) * 256)]
        data = disc_dictionary(disc_texture(b"wall", 32, 32, 8, levels, grey_palette(8)))
        texture = pc_textures(textures.convert_dictionary(data, models.Report(), True))[0]
        self.assertEqual((texture.depth, texture.palette), (32, b""))
        self.assertEqual(texture.levels, [bytes((7, 254, 1, 255)) * 1024])

    def test_unknown_forms_are_refused(self):
        with self.assertRaises(textures.TextureError):
            textures.convert_dictionary(chunk(models.CLUMP), models.Report())
        short = disc_texture(b"wall", 64, 64, 8, [(16, 16, bytes(256))], grey_palette(8))
        with self.assertRaises(textures.TextureError):
            textures.convert_dictionary(disc_dictionary(short), models.Report())

    def test_texture_hardening_1555_odd_nibbles_crop32_mip_alpha_and_bounds(self):
        # Odd pixel count in pack_nibbles pads trailing 0 nibble instead of dropping pixel.
        self.assertEqual(textures.pack_nibbles(bytes([7])), bytes([7]))
        self.assertEqual(textures.pack_nibbles(bytes([1, 2, 3])), bytes([0x21, 0x03]))

        # Bounded lru_cache on block_order and alignment validation.
        self.assertEqual(textures.block_order.cache_info().maxsize, 32)
        for bad_w, bad_h in ((0, 4), (16, 0), (8, 4), (16, 2)):
            with self.assertRaises(textures.TextureError):
                textures.block_order(bad_w, bad_h)

        # convert_alpha guards length % 4 == 0.
        with self.assertRaises(textures.TextureError):
            textures.convert_alpha(b"\x01\x02\x03")

        # has_alpha inspects mipmap levels beyond level 0.
        pal = grey_palette(8, lambda idx: 64 if idx == 9 else 128)
        mip_alpha_tex = textures.Texture(
            b"mip", b"", 0, 16, 16, 8, textures.read_palette(pal, 8), [bytes(256), bytes([9]) * 64]
        )
        self.assertTrue(mip_alpha_tex.has_alpha())
        mip_alpha_32 = textures.Texture(
            b"mip32", b"", 0, 2, 2, 32, None, [b"\xff\xff\xff\xff" * 4, b"\xff\xff\xff\x80"]
        )
        self.assertTrue(mip_alpha_32.has_alpha())

        # 1555 palette decoding for 4-bit and 8-bit rasters; unknown raster format rejected.
        # Entry 0: transparent black (0x0000); Entry 1: opaque red (0x801F -> r=0xF8,g=0,b=0,a=255).
        pal1555_4 = struct.pack("<16H", 0x0000, 0x801F, *([0xFFFF] * 14))
        rows4 = bytes([0, 1] * 256)
        tex1555 = disc_dictionary(
            disc_texture(
                b"icon",
                32,
                16,
                4,
                [(32, 16, rows4)],
                pal1555_4.ljust(48, b"\0"),
                raster=textures.RASTER_PALETTE_4 | textures.RASTER_1555,
            )
        )
        decoded_1555 = pc_textures(textures.convert_dictionary(tex1555, models.Report()))[0]
        self.assertEqual(decoded_1555.palette[:8], bytes((0, 0, 0, 0, 0xF8, 0, 0, 255)))
        self.assertEqual(decoded_1555.flags, textures.FLAG_ALPHA)

        pal1555_8 = b"".join(struct.pack("<H", 0x8000 | (i & 31)) for i in range(256))
        pal8_rgba = textures.read_palette(pal1555_8, 8, textures.RASTER_1555)
        self.assertEqual(len(pal8_rgba), 1024)
        # Index 8 swaps with index 16 under CSM1.
        self.assertEqual(pal8_rgba[8 * 4 : 8 * 4 + 4], bytes(((16 << 3) & 0xF8, 0, 0, 255)))

        bad_fmt = disc_dictionary(
            disc_texture(b"bad", 32, 16, 4, [(32, 16, bytes(512))], grey_palette(4), raster=0x0200)
        )
        with self.assertRaises(textures.TextureError):
            textures.convert_dictionary(bad_fmt, models.Report())

        # 32-bit upload cropping when across > width.
        row_a = b"\x01\x02\x03\x80\x04\x05\x06\x80" + b"\xaa\xbb\xcc\x80\xdd\xee\xff\x80"
        row_b = b"\x07\x08\x09\x80\x0a\x0b\x0c\x80" + b"\x11\x22\x33\x80\x44\x55\x66\x80"
        cropped = textures.read_level(row_a + row_b, 4, 2, 2, 2, 32)
        self.assertEqual(
            cropped,
            b"\x01\x02\x03\xff\x04\x05\x06\xff\x07\x08\x09\xff\x0a\x0b\x0c\xff",
        )
        with self.assertRaises(textures.TextureError):
            textures.read_level(row_a, 1, 2, 2, 2, 32)

        # Untwiddled large 4-bit texture (((h * w * 4) >> 7) >= 0x7FFF) skips doubling and block_order.
        big_w, big_h = 992, 1057
        big_pixels = bytes([0x21]) * ((big_w * big_h) // 2)
        untwiddled = textures.read_level(big_pixels, big_w, big_h, big_w, big_h, 4)
        self.assertEqual(untwiddled[:4], bytes([1, 2, 1, 2]))
        self.assertEqual(len(untwiddled), big_w * big_h)

        # Truncated upload header and texel overrun into palette rejected cleanly.
        with self.assertRaises(textures.TextureError):
            textures.read_upload(bytes(40), 0)
        with self.assertRaises(textures.TextureError):
            textures.read_dictionary(struct.pack("<III", textures.DICTIONARY, 9999, VERSION))

        # pack_nibbles masks values above 15 instead of spilling into the high nibble.
        self.assertEqual(textures.pack_nibbles(bytes([16, 17])), bytes([0x10]))

        # write_texture validates uint16 dimensions and uint8 mip level count.
        with self.assertRaises(textures.TextureError):
            textures.write_texture(
                textures.Texture(b"wide", b"", 0, 70000, 1, 32, None, [bytes(4)]), True, VERSION
            )
        with self.assertRaises(textures.TextureError):
            textures.write_texture(
                textures.Texture(b"mips", b"", 0, 1, 1, 8, bytes(1024), [b"\x00"] * 256), False, VERSION
            )


class ModelTest(unittest.TestCase):
    def convert(self, *arguments, **options):
        self.report = models.Report()
        return PcGeometry(models.convert_model(disc_model(*arguments, **options), self.report))

    def test_strip_becomes_triangles_of_one_side(self):
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_POSITIONS | models.FLAG_TEXTURED | models.FLAG_STRIP))
        self.assertEqual(geometry.positions, [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)])
        self.assertEqual(geometry.texcoords, [(0, 0), (1, 0), (0, 1), (1, 1)])
        self.assertEqual([triangle for triangle, _ in geometry.triangles], [(0, 1, 2), (2, 1, 3)])
        self.assertEqual(geometry.sphere, (1, 2, 3, 4))
        self.assertFalse(geometry.flags & models.FLAG_NATIVE)
        self.assertIsNone(geometry.extension.child(models.NATIVE_DATA))

    def test_building_positions_have_coarser_steps(self):
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED), models.SKY_BUILDING_PIPES[0])
        self.assertEqual(geometry.positions[1], (8, 0, 0))

    def test_strips_draw_the_listed_triangles(self):
        far = [(x + 4096, y, z) for x, y, z in SQUARE]
        higher = [(x, y, 512) for x, y, _ in SQUARE] + [(0, 2048, 512)]
        first = native_mesh(batch(SQUARE, (0, 1), FLAT), batch(far, (0, 1), FLAT))
        # Leaving out triangle 3 starts a run at an odd place
        second = native_mesh(batch(higher, (0, 1, 3), FLAT + [(0, 8192)]))
        geometry = self.convert(disc_geometry([first, second], models.FLAG_TEXTURED))
        self.assertEqual(len(geometry.triangles), 6)
        listed = sorted((turned(triangle), material) for triangle, material in geometry.triangles)
        drawn = sorted((turned(triangle), material) for triangle, material in geometry.strip_triangles())
        self.assertEqual(drawn, listed)
        self.assertEqual({material for _, material in listed}, {0, 1})
        self.assertEqual(geometry.strip_total, sum(len(indices) for indices, _ in geometry.strips))

    def test_run_that_starts_at_an_odd_place_keeps_its_side(self):
        mesh = native_mesh(batch(SQUARE, (0, 1, 2), FLAT))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED))
        self.assertEqual([triangle for triangle, _ in geometry.triangles], [(2, 1, 3)])
        self.assertEqual([turned(t) for t, _ in geometry.strip_triangles()], [turned((2, 1, 3))])

    def test_equal_vertices_of_batches_are_joined(self):
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT), batch(SQUARE[2:] + SQUARE[:2], (0, 1), FLAT[2:] + FLAT[:2]))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED))
        self.assertEqual(len(geometry.positions), 4)
        self.assertEqual(self.report.counts["vertices"], 4)

    def test_day_and_night_colours_are_separated(self):
        colours = [(day | night << 8,) * 3 + (0x8080,) for day, night in ((1, 11), (2, 12), (3, 13), (4, 14))]
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT, colours))
        night = chunk(models.NIGHT_COLOURS, struct.pack("<I", 1))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED | models.FLAG_PRELIT, night))
        self.assertEqual([values[0] for values in geometry.colours], [1, 2, 3, 4])
        stored = geometry.extension.child(models.NIGHT_COLOURS).data
        self.assertEqual(list(stored[4::4]), [11, 12, 13, 14])

    def test_normals_are_made_unit_long(self):
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT, normals=[(0, 0, 127), (0, 0, -127), (127, 0, 0), (0, 64, 0)]))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED | models.FLAG_NORMALS))
        self.assertEqual(geometry.normals, [(0, 0, 1), (0, 0, -1), (1, 0, 0), (0, 1, 0)])

    def test_announced_normals_that_are_absent_are_dropped(self):
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED | models.FLAG_NORMALS))
        self.assertFalse(geometry.flags & models.FLAG_NORMALS)
        self.assertEqual(self.report.counts["geometries without the normals they announce"], 1)

    def test_skin_gets_bones_and_weights_per_vertex(self):
        def weight(value, bone):
            bits = struct.unpack("<I", struct.pack("<f", value))[0] & ~0x3FF
            return struct.pack("<I", bits | (bone + 1) * 4)

        rows = [weight(0.75, 1) + weight(0.25, 0) + bytes(8) for _ in SQUARE]
        matrices = struct.pack("<16f", *range(16)) * 2
        skin = chunk(models.SKIN, chunk(models.STRUCT, struct.pack("<I4B", 4, 2, 2, 2, 0) + b"\0\1" + matrices))
        mesh = native_mesh(batch(SQUARE, (0, 1), FLAT, weights=rows))
        geometry = self.convert(disc_geometry([mesh], models.FLAG_TEXTURED, skin))
        data = geometry.extension.child(models.SKIN).data
        self.assertEqual(data[:6], bytes((2, 2, 2, 0, 0, 1)))
        self.assertEqual(data[6:22], bytes((1, 0, 0, 0)) * 4)
        first, second, third, fourth = struct.unpack_from("<4f", data, 22)
        self.assertAlmostEqual(first, 0.75, 3)
        self.assertAlmostEqual(first + second, 1, 6)
        self.assertEqual((third, fourth), (0, 0))
        self.assertEqual(data[22 + 64 : 22 + 64 + len(matrices)], matrices)
        marks = [struct.unpack("<II", mark.data) for mark in geometry.atomic.all(models.RIGHT_TO_RENDER)]
        self.assertEqual(marks, [(models.SKIN, 1)])

    def test_reflective_map_model_is_marked_and_a_vehicle_is_not(self):
        geometry = disc_geometry([native_mesh(batch(SQUARE, (0, 1), FLAT))], models.FLAG_TEXTURED)
        part = self.convert(geometry, models.SKY_REFLECTIVE_PIPE)
        self.assertEqual(part.atomic.child(models.PIPELINE_ID).data, struct.pack("<I", models.PC_REFLECTIVE_PIPE))
        vehicle = self.convert(geometry, models.SKY_REFLECTIVE_PIPE, chunk(models.COLLISION, bytes(4)))
        self.assertIsNone(vehicle.atomic.child(models.PIPELINE_ID))
        self.assertIsNone(vehicle.atomic.child(models.RIGHT_TO_RENDER))

    def test_texture_reference_loses_the_disc_values(self):
        geometry = self.convert(disc_geometry([native_mesh(batch(SQUARE, (0, 1), FLAT))], models.FLAG_TEXTURED))
        texture = geometry.materials.child(models.MATERIAL).child(models.TEXTURE)
        self.assertEqual(texture.child(models.STRUCT).data, struct.pack("<I", 0x1106))
        self.assertEqual(texture.child(models.EXTENSION).children, [])

    def test_leftovers_after_the_model_are_ignored(self):
        data = disc_model(disc_geometry([native_mesh(batch(SQUARE, (0, 1), FLAT))], models.FLAG_TEXTURED))
        clean = models.convert_model(data, models.Report())
        self.assertEqual(models.convert_model(data + b"leftover of another file", models.Report()), clean)

    def test_unknown_models_are_refused(self):
        for data in (chunk(textures.DICTIONARY), disc_model(disc_geometry([struct.pack("<4I", 5 << 28, 0, 0, 0)], 0))):
            with self.assertRaises(models.ModelError):
                models.convert_model(data, models.Report())

    def test_model_hardening_dma_vif_mixed_positions_and_corrupt_chunks(self):
        # Recursion depth guard in parse_chunks.
        nested = chunk(models.STRUCT, b"")
        for _ in range(models.MAX_CHUNK_DEPTH + 3):
            nested = chunk(models.EXTENSION, nested)
        with self.assertRaises(models.ModelError):
            models.parse_chunks(nested, 0, len(nested))

        # REF without its own unpack after a previous CNT unpack must raise ModelError.
        pos_data = b"".join(struct.pack("<3hH", *p, 0) for p in SQUARE)
        cnt_payload = unpack_command(models.SLOT_POSITION, models.SHORT4, 4, pos_data)
        cnt_payload = cnt_payload.ljust((len(cnt_payload) + 15) & ~15, b"\0")
        bad_ref_mesh = (
            struct.pack("<4I", (models.DMA_CNT << 28) | (len(cnt_payload) // 16), 0, 0, 0)
            + cnt_payload
            + struct.pack("<4I", (models.DMA_REF << 28) | 1, 0, 0, 0)
        )
        with self.assertRaises(models.ModelError):
            models.mesh_batches(bad_ref_mesh)

        # REFS + REFE + MPG + DIRECT + ITOP-before-UNPACKs committed by MSCAL.
        ref_unpack = ((0x60 | models.SHORT4) << 24) | (4 << 16) | models.SLOT_POSITION
        mpg_cmd = struct.pack("<I", (models.VIF_MPG << 24) | (1 << 16)) + bytes(8)
        direct_cmd = struct.pack("<I", (models.VIF_DIRECT << 24) | 1) + bytes(16)
        itop_cmd = struct.pack("<I", (models.VIF_SET_COUNT << 24) | 4)
        mscal_cmd = struct.pack("<I", models.VIF_MSCAL << 24)
        inline_buf = (mpg_cmd + direct_cmd + itop_cmd).ljust(48, b"\0")
        # Layout: [0..16) CNT(3 qwc) + [16..64) inline(48B) + [64..80) REFS(qwc=2, addr=6) + [80..96) REFE(MSCAL) + [96..128) pos_data
        mesh_refs = (
            struct.pack("<4I", (models.DMA_CNT << 28) | 3, 0, 0, 0)
            + inline_buf
            + struct.pack("<4I", (models.DMA_REFS << 28) | 2, 6, 0, ref_unpack)
            + struct.pack("<4I", (models.DMA_REFE << 28) | 0, 0, struct.unpack("<I", mscal_cmd)[0], 0)
            + pos_data.ljust(32, b"\0")
        )
        parsed_batches = models.mesh_batches(mesh_refs)
        self.assertEqual(len(parsed_batches), 1)
        self.assertEqual(parsed_batches[0].count, 4)

        # Truncated VIF STMASK / STROW rejected.
        trunc_mask = struct.pack("<4I", (models.DMA_END << 28) | 0, 0, 0, models.VIF_MASK << 24)
        with self.assertRaises(models.ModelError):
            models.mesh_batches(trunc_mask)

        # Mixed SHORT4 and FLOAT3 batches scale only integer vertices.
        float_pos = b"".join(struct.pack("<3f", float(x), float(y), float(z)) for x, y, z in ((2, 0, 0), (3, 0, 0), (2, 1, 0), (3, 1, 0)))
        float_batch = unpack_command(models.SLOT_POSITION, models.FLOAT3, 4, float_pos) + struct.pack(
            "<I", models.VIF_SET_COUNT << 24 | 4
        )
        mixed_mesh = native_mesh(batch(SQUARE, (0, 1)), float_batch)
        geom = self.convert(disc_geometry([mixed_mesh], models.FLAG_POSITIONS))
        self.assertIn((1.0, 0.0, 0.0), geom.positions)
        self.assertIn((3.0, 1.0, 0.0), geom.positions)

        # Non-finite skin weight rejected.
        with self.assertRaises(models.ModelError):
            models.weights_and_bones((float("nan"), 0.0, 0.0, 0.0))
        with self.assertRaises(models.ModelError):
            models.weights_and_bones((float("inf"), 0.0, 0.0, 0.0))

        # DMA_REFE and DMA_REF with [UNPACK, ITOP] patch ref_start before committing.
        ref_pos = b"".join(struct.pack("<3hH", 10 + i, 20 + i, 30 + i, 0) for i in range(4))
        ref_unpack_pos = ((0x60 | models.SHORT4) << 24) | (4 << 16) | models.SLOT_POSITION
        ref_itop_4 = (models.VIF_SET_COUNT << 24) | 4
        refe_mesh = (
            struct.pack("<4I", (models.DMA_REFE << 28) | 2, 1, ref_unpack_pos, ref_itop_4)
            + ref_pos.ljust(32, b"\0")
        )
        refe_batches = models.mesh_batches(refe_mesh)
        self.assertEqual(len(refe_batches), 1)
        self.assertEqual(refe_batches[0].slots[models.SLOT_POSITION][1][0], (10, 20, 30, 0))

        ref_mesh = (
            struct.pack("<4I", (models.DMA_REF << 28) | 2, 2, ref_unpack_pos, ref_itop_4)
            + struct.pack("<4I", (models.DMA_END << 28) | 0, 0, 0, 0)
            + ref_pos.ljust(32, b"\0")
        )
        ref_batches = models.mesh_batches(ref_mesh)
        self.assertEqual(len(ref_batches), 1)
        self.assertEqual(ref_batches[0].slots[models.SLOT_POSITION][1][3], (13, 23, 33, 0))

        # DMA_REFE with [UNPACK, MSCAL] uses prior pending_count after patching ref_start.
        ref_mscal = models.VIF_MSCAL << 24
        refe_mscal_mesh = (
            struct.pack("<4I", (models.DMA_CNT << 28) | 0, 0, ref_itop_4, 0)
            + struct.pack("<4I", (models.DMA_REFE << 28) | 2, 2, ref_unpack_pos, ref_mscal)
            + ref_pos.ljust(32, b"\0")
        )
        refe_mscal_batches = models.mesh_batches(refe_mscal_mesh)
        self.assertEqual(len(refe_mscal_batches), 1)
        self.assertEqual(refe_mscal_batches[0].slots[models.SLOT_POSITION][1][1], (11, 21, 31, 0))

        # Back-to-back ITOP commits prior batch with pending_count and stores the next count.
        pos10 = b"".join(struct.pack("<3hH", i, 0, 0, 0) for i in range(10))
        pos6 = b"".join(struct.pack("<3hH", 100 + i, 0, 0, 0) for i in range(6))
        chained_stream = (
            struct.pack("<I", (models.VIF_SET_COUNT << 24) | 10)
            + unpack_command(models.SLOT_POSITION, models.SHORT4, 10, pos10)
            + struct.pack("<I", (models.VIF_SET_COUNT << 24) | 6)
            + struct.pack("<I", models.VIF_MSCAL << 24)
            + unpack_command(models.SLOT_POSITION, models.SHORT4, 6, pos6)
            + struct.pack("<I", models.VIF_MSCAL << 24)
        )
        chained_batches = models.mesh_batches(native_mesh(chained_stream))
        self.assertEqual([b.count for b in chained_batches], [10, 6])
        self.assertEqual(chained_batches[0].slots[models.SLOT_POSITION][1][9], (9, 0, 0, 0))
        self.assertEqual(chained_batches[1].slots[models.SLOT_POSITION][1][0], (100, 0, 0, 0))

        # Numerically equal int and float positions/texcoords stay distinct in Vertices.
        verts = models.Vertices(models.FLAG_POSITIONS | models.FLAG_TEXTURED, 1, False, False, 1024)
        int_batch = models.Batch(
            1,
            {
                models.SLOT_POSITION: (models.SHORT4, [(1024, 0, 0, 0)]),
                models.SLOT_TEXCOORD: (0x5, [(1, 0)]),
            },
        )
        flt_batch = models.Batch(
            1,
            {
                models.SLOT_POSITION: (models.FLOAT3, [(1024.0, 0.0, 0.0)]),
                models.SLOT_TEXCOORD: (0x4, [(1.0, 0.0)]),
            },
        )
        idx_i, _ = verts.add_batch(int_batch)
        idx_f, _ = verts.add_batch(flt_batch)
        self.assertEqual(idx_i, [0])
        self.assertEqual(idx_f, [1])
        self.assertEqual(verts.positions(), [(1.0, 0.0, 0.0), (1024.0, 0.0, 0.0)])
        self.assertEqual(verts.texcoords(0), [(1 / models.TEXCOORD_STEPS, 0.0), (1.0, 0.0)])

        # Invalid position format and missing geometry/atomic structs raise ModelError.
        bad_pos_batch = unpack_command(models.SLOT_POSITION, models.BYTE4, 4, bytes(16)) + struct.pack(
            "<I", models.VIF_SET_COUNT << 24 | 4
        )
        with self.assertRaises(models.ModelError):
            models.convert_model(disc_model(disc_geometry([native_mesh(bad_pos_batch)], 0)), models.Report())
        oob_atomic = chunk(
            models.CLUMP,
            struct_chunk("<3I", 1, 0, 0),
            chunk(models.GEOMETRY_LIST, struct_chunk("<I", 0)),
            chunk(models.ATOMIC, struct_chunk("<4I", 0, 5, 0, 0), chunk(models.EXTENSION)),
            chunk(models.EXTENSION),
        )
        with self.assertRaises(models.ModelError):
            models.convert_model(oob_atomic, models.Report())


class ConvertTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.work = Path(self.folder.name)
        self.game = self.work / "pc"
        self.model = disc_model(disc_geometry([native_mesh(batch(SQUARE, (0, 1), FLAT))], models.FLAG_TEXTURED))
        self.dictionary = disc_dictionary(
            disc_texture(b"wall", 16, 16, 4, [(32, 16, bytes(512))], grey_palette(4))
        )

    def build(self, world, *options):
        files = {
            "MODELS/GTA3.IMG": archive(world),
            "MODELS/GTA_INT.IMG": archive([]),
            "MODELS/CUTSCENE.IMG": archive([]),
            "MODELS/PLAYER.IMG": archive([("shirt.dff", b"plain model"), ("shirt.txd", self.dictionary)]),
            "MODELS/GENERIC/VEHICLE.TXD": self.dictionary,
            "DATA/MAPS/TOWN.IDE": b"disc objects",
            "DATA/MAPS/AUDIOZON.IPL": b"disc zones",
            "DATA/POPCYCLE.DAT": b"disc people",
        }
        (self.work / "disc.iso").write_bytes(disc_image(files))
        pc = {
            "models/gta3.img": b"pc",
            "models/gta_int.img": b"pc",
            "models/cutscene.img": b"pc",
            "models/player.img": b"pc",
            "models/generic/vehicle.txd": b"pc",
            "data/maps/Town.ide": b"pc objects",
            "data/maps/Audiozon.ipl": b"pc zones",
            "data/maps/old.ide": b"pc leftovers",
            "data/popcycle.dat": b"pc people",
            "data/main.jpb": b"backup",
            "text/american.gxt": b"pc text",
            "stream.ini": b"pc stream",
        }
        for name, data in pc.items():
            target = self.game / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        arguments = ["--disc", self.work / "disc.iso", "--game", self.game, "--output", self.work / "out", "--jobs", "1"]
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            status = convert.main([str(value) for value in (*arguments, *options)])
        return status, out.getvalue()

    def test_world_comes_from_the_disc_and_the_rest_from_the_pc(self):
        status, _ = self.build([("wall.dff", self.model), ("wall.txd", self.dictionary), ("town.col", b"boxes")])
        self.assertEqual(status, 0)
        out = self.work / "out"
        self.assertEqual((out / "data/maps/Town.ide").read_bytes(), b"disc objects")
        self.assertEqual((out / "data/maps/Audiozon.ipl").read_bytes(), b"pc zones")
        self.assertEqual((out / "data/popcycle.dat").read_bytes(), b"pc people")
        self.assertEqual((out / "stream.ini").read_bytes(), b"pc stream")
        self.assertFalse((out / "data/maps/old.ide").exists())
        self.assertFalse((out / "data/main.jpb").exists())
        with disc.Archive(out / "models/gta3.img") as source:
            entries = {entry[0]: source.read(entry) for entry in source.entries}
            self.assertEqual(entries["town.col"].rstrip(b"\0"), b"boxes")
            self.assertEqual(len(PcGeometry(entries["wall.dff"]).triangles), 2)
            self.assertEqual(pc_textures(entries["wall.txd"])[0].depth, 4)

    def test_the_players_clothes_get_true_colours_and_keep_their_models(self):
        self.build([])
        with disc.Archive(self.work / "out/models/player.img") as source:
            shirt, picture = (source.read(entry) for entry in source.entries)
            self.assertEqual(shirt.rstrip(b"\0"), b"plain model")
            self.assertEqual(pc_textures(picture)[0].depth, 32)
        vehicle = (self.work / "out/models/generic/vehicle.txd").read_bytes()
        self.assertEqual(pc_textures(vehicle)[0].depth, 32)

    def test_manifest_names_origin_and_size_of_each_file(self):
        self.build([], "--link")
        rows = [line.split("\t") for line in (self.work / "out-manifest.tsv").read_text().splitlines()]
        origins = {name: (origin, int(size)) for origin, size, name in rows}
        self.assertEqual(origins["data/maps/Town.ide"], ("disc", 12))
        self.assertEqual(origins["data/popcycle.dat"], ("pc", 9))
        self.assertEqual(origins["models/gta3.img"][0], "converted")
        out = self.work / "out"
        written = {path.relative_to(out).as_posix() for path in out.rglob("*") if path.is_file()}
        self.assertEqual(set(origins), written)
        self.assertTrue((out / "data/popcycle.dat").is_symlink())

    def test_entry_that_fails_is_left_out_and_reported(self):
        status, out = self.build([("bad.dff", b"no model"), ("wall.dff", self.model)])
        self.assertEqual(status, 1)
        self.assertIn("left out: models/gta3.img/bad.dff", out)
        report = json.loads((self.work / "out-report.json").read_text())
        self.assertEqual(list(report["failures"]["models/gta3.img"]), ["bad.dff"])
        with disc.Archive(self.work / "out/models/gta3.img") as source:
            self.assertEqual([entry[0] for entry in source.entries], ["wall.dff"])

    def test_present_output_is_not_touched(self):
        (self.work / "out").mkdir()
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.build([])

    def test_cli_rejects_bad_jobs_dangling_symlink_and_path_escape(self):
        with self.assertRaises(disc.DiscError):
            disc.resolve_output_path(self.work / "out", "../escape.txt")
        with self.assertRaises(disc.DiscError):
            disc.resolve_output_path(self.work / "out", "/etc/passwd")
        with self.assertRaises(disc.DiscError):
            convert._load_canonical_paths(self.work / "does-not-exist.list")

        dangling = self.work / "out"
        dangling.symlink_to(self.work / "missing-target")
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.build([])
        dangling.unlink()

        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            convert.main(
                ["--disc", str(self.work / "disc.iso"), "--output", str(self.work / "out2"), "--jobs", "0"]
            )

        # Pre-existing sidecar directory fails cleanly without masking the error or creating output.
        (self.work / "out_dirside-manifest.tsv").mkdir()
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            code = convert.main(
                [
                    "--disc",
                    str(self.work / "disc.iso"),
                    "--game",
                    str(self.game),
                    "--output",
                    str(self.work / "out_dirside"),
                    "--jobs",
                    "1",
                ]
            )
        self.assertEqual(code, 2)
        self.assertFalse((self.work / "out_dirside").exists())


if __name__ == "__main__":
    unittest.main()
