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
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tools" / "ps2-world"))
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tests"))

import disc
import loose
import models
import textures
from test_ps2_world import (
    archive,
    chunk,
    disc_dictionary,
    disc_image,
    disc_texture,
    grey_palette,
    join_nibbles,
    pc_textures,
    to_blocks,
    upload,
)


def padded_single_level_texture(name, width, height, depth, rows, palette, extra_bytes):
    """Build a synthetic non-mipmapped PS2 texture with trailing unused buffer padding."""
    blocks = to_blocks(rows, width, height)
    texels = upload(width // 2, height // 2, join_nibbles(blocks) if depth == 4 else blocks)
    texels += b"\x00\x00\x00\x00" + b"\x00\x00\x00\xff" * (extra_bytes // 4 - 1)
    colours = upload(8 if depth == 4 else 16, 2 if depth == 4 else 16, palette)
    head = (
        struct.pack("<4I", width, height, depth, textures.RASTER_HAS_HEADERS)
        + bytes(32)
        + struct.pack("<4I", len(texels), len(colours), 0, 0)
    )
    return chunk(
        textures.NATIVE_TEXTURE,
        chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
        chunk(2, name.ljust(4 * (len(name) // 4 + 1), b"\0")),
        chunk(2, bytes(4)),
        chunk(models.STRUCT, chunk(models.STRUCT, head), chunk(models.STRUCT, texels, colours)),
        chunk(models.EXTENSION),
    )


def build_grass_strip(name, slice_indices):
    """Build a synthetic 16x64 8-bit grass strip whose 4 panels each use one solid index."""
    width = 16
    panel_height = 16
    rows = b"".join(bytes([index]) * (width * panel_height) for index in slice_indices)
    palette = grey_palette(8, lambda idx: 64 if idx % 2 else 128)
    return disc_texture(name, width, panel_height * 4, 8, [(width, panel_height * 4, rows)], palette)


def build_minimal_disc_files(pal=False):
    """Return a minimal synthetic PS2 disc file map covering all loose TXD converter paths."""
    pal4 = grey_palette(4, lambda idx: 64 if idx == 1 else 128)
    pal8 = grey_palette(8, lambda idx: 96 if idx == 2 else 128)
    white_font_pal = b"".join(bytes((255, 255, 255, 0 if i == 0 else 128)) for i in range(16))

    font_rows = bytes((x + y) & 1 for y in range(16) for x in range(32))
    fonts_txd = disc_dictionary(
        disc_texture(b"font1", 16, 16, 4, [(32, 16, font_rows)], white_font_pal),
        disc_texture(b"font2", 16, 16, 4, [(32, 16, font_rows)], white_font_pal),
    )
    hud_txd = disc_dictionary(disc_texture(b"radardisc", 16, 16, 4, [(32, 16, bytes(512))], pal4))
    vehicle_txd = disc_dictionary(disc_texture(b"plateback1", 16, 16, 8, [(16, 16, bytes(256))], pal8))
    fronten1_txd = disc_dictionary(disc_texture(b"arrow", 16, 16, 4, [(32, 16, bytes([1]) * 512)], pal4))
    fronten2_txd = disc_dictionary(disc_texture(b"back2", 16, 16, 4, [(32, 16, bytes(512))], pal4))
    fronten3_txd = disc_dictionary(disc_texture(b"back8_top", 16, 16, 4, [(32, 16, bytes(512))], pal4))

    rgba32 = bytes((10, 20, 30, 128)) * 64
    effects_txd = disc_dictionary(
        disc_texture(b"smoke5", 16, 16, 4, [(32, 16, bytes([1]) * 512)], pal4),
        disc_texture(b"fireball6", 16, 16, 8, [(16, 16, bytes([2]) * 256)], pal8),
        disc_texture(b"pointlight", 8, 8, 32, [(8, 8, rgba32)]),
    )
    ps2btns_txd = disc_dictionary(
        disc_texture(b"up", 16, 16, 4, [(32, 16, bytes([1]) * 512)], pal4),
        disc_texture(b"down", 16, 16, 4, [(32, 16, bytes([1]) * 512)], pal4),
        disc_texture(b"left", 16, 16, 4, [(32, 16, bytes([1]) * 512)], pal4),
        disc_texture(b"right", 16, 16, 4, [(32, 16, bytes([1]) * 512)], pal4),
        disc_texture(b"Circle", 16, 16, 8, [(16, 16, bytes([2]) * 256)], pal8),
    )
    particle_txd = disc_dictionary(
        disc_texture(b"cloud1", 16, 16, 8, [(16, 16, bytes([2]) * 256)], pal8),
        build_grass_strip(b"txgrassbig0", (10, 20, 30, 40)),
        build_grass_strip(b"txgrassbig1", (51, 61, 71, 80)),
    )
    gras07_rows = bytes([2]) * (32 * 16)
    gras07_txd = disc_dictionary(disc_texture(b"gras07Si", 32, 16, 8, [(32, 16, gras07_rows)], pal8))
    gta3_img = archive([("gta_procflowers.txd", gras07_txd)])

    load_names = ([b"loadscuk"] if pal else [b"loadsc0"]) + [f"loadsc{i}".encode() for i in range(1, 15)]
    loads_txd = disc_dictionary(
        *(disc_texture(name, 16, 16, 8, [(16, 16, bytes([i]) * 256)], grey_palette(8)) for i, name in enumerate(load_names))
    )
    otb_txd = disc_dictionary(
        disc_texture(b"hrs1", 16, 16, 4, [(32, 16, bytes(512))], pal4),
        padded_single_level_texture(b"blue", 32, 4, 4, bytes([3]) * 128, pal4, 128),
    )

    files = {
        "MODELS/FONTS.TXD": fonts_txd,
        "MODELS/HUD.TXD": hud_txd,
        "MODELS/GENERIC/VEHICLE.TXD": vehicle_txd,
        "MODELS/FRONTEN1.TXD": fronten1_txd,
        "MODELS/FRONTEN2.TXD": fronten2_txd,
        "MODELS/FRONTEN3.TXD": fronten3_txd,
        "MODELS/EFFECTS.TXD": effects_txd,
        "MODELS/PS2BTNS.TXD": ps2btns_txd,
        "MODELS/PARTICLE.TXD": particle_txd,
        "MODELS/GTA3.IMG": gta3_img,
        "MODELS/TXD/LD_OTB.TXD": otb_txd,
        ("MODELS/TXD/LOADSUK.TXD" if pal else "MODELS/TXD/LOADSCS.TXD"): loads_txd,
        "AUDIO/SFX/GENRL01.PAK": b"sfx",
        "AUDIO/STREAMS/AA.PAK": b"stream",
        "TEXT/AMERICAN.GXT": b"gxt",
        "DATA/GTA.DAT": b"dat",
    }
    if pal:
        for lang in ("FRENCH", "GERMAN", "ITALIAN", "SPANISH"):
            files[f"TEXT/{lang}.GXT"] = b"gxt"
    return files


class LooseConverterTest(unittest.TestCase):
    def test_effects_dictionary_preserves_mixed_depths(self):
        files = build_minimal_disc_files(pal=False)
        report = models.Report()
        converted = loose.convert_loose_dictionary(files["MODELS/EFFECTS.TXD"], report, plain=False)
        parsed = {tex.name: tex for tex in pc_textures(converted)}
        self.assertEqual(set(parsed), {b"smoke5", b"fireball6", b"pointlight"})
        self.assertEqual(parsed[b"smoke5"].depth, 4)
        self.assertEqual(parsed[b"fireball6"].depth, 8)
        self.assertEqual(parsed[b"pointlight"].depth, 32)
        self.assertEqual(parsed[b"pointlight"].levels[0][:4], bytes((30, 20, 10, 255)))
        self.assertEqual(report.counts["textures"], 3)

    def test_ps2btns_keeps_arrows_and_extra_glyphs_and_checks_required_arrows(self):
        files = build_minimal_disc_files(pal=False)
        report = models.Report()
        converted = loose.convert_loose_dictionary(
            files["MODELS/PS2BTNS.TXD"],
            report,
            plain=False,
            required_names=loose.REQUIRED_BUTTON_NAMES,
        )
        names = [tex.name for tex in pc_textures(converted)]
        self.assertEqual(names, [b"up", b"down", b"left", b"right", b"Circle"])

        incomplete = disc_dictionary(disc_texture(b"up", 16, 16, 4, [(32, 16, bytes(512))], grey_palette(4)))
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(incomplete, models.Report(), required_names=loose.REQUIRED_BUTTON_NAMES)

    def test_grass_dictionary_slices_both_strips_and_extracts_gras07si(self):
        files = build_minimal_disc_files(pal=False)
        with tempfile.TemporaryDirectory() as folder:
            img_path = Path(folder) / "gta3.img"
            img_path.write_bytes(files["MODELS/GTA3.IMG"])
            source = disc.Archive(img_path)
            try:
                report = models.Report()
                plant_bytes = loose.build_grass_dictionary(files["MODELS/PARTICLE.TXD"], source, report)
            finally:
                source.close()
        parsed = {tex.name: tex for tex in pc_textures(plant_bytes)}
        expected_names = {
            b"txgrass0_0",
            b"txgrass0_1",
            b"txgrass0_2",
            b"txgrass0_3",
            b"txgrass1_0",
            b"txgrass1_1",
            b"txgrass1_2",
            b"txgrass1_3",
            b"gras07Si",
        }
        self.assertEqual(set(parsed), expected_names)
        expected_indices = {
            b"txgrass0_0": 10,
            b"txgrass0_1": 20,
            b"txgrass0_2": 30,
            b"txgrass0_3": 40,
            b"txgrass1_0": 51,
            b"txgrass1_1": 61,
            b"txgrass1_2": 71,
            b"txgrass1_3": 80,
        }
        for name, index in expected_indices.items():
            tex = parsed[name]
            self.assertEqual((tex.width, tex.height, tex.depth), (16, 16, 8))
            self.assertEqual(tex.levels, [bytes([index]) * 256])
            self.assertEqual(bool(tex.flags & textures.FLAG_ALPHA), bool(index % 2))
        ground = parsed[b"gras07Si"]
        self.assertEqual((ground.width, ground.height, ground.depth), (32, 16, 8))
        self.assertEqual(ground.levels, [bytes([2]) * (32 * 16)])

    def test_grass_dictionary_falls_back_to_proc_rushes_and_refuses_bad_strip(self):
        pal8 = grey_palette(8)
        gras07 = disc_dictionary(disc_texture(b"gras07Si", 16, 16, 8, [(16, 16, bytes([5]) * 256)], pal8))
        particle = disc_dictionary(
            build_grass_strip(b"txgrassbig0", (0, 1, 2, 3)),
            build_grass_strip(b"txgrassbig1", (4, 5, 6, 7)),
        )
        with tempfile.TemporaryDirectory() as folder:
            img_path = Path(folder) / "gta3.img"
            img_path.write_bytes(archive([("gta_proc_rushes.txd", gras07)]))
            source = disc.Archive(img_path)
            try:
                out = loose.build_grass_dictionary(particle, source, models.Report())
            finally:
                source.close()
            self.assertEqual(len(pc_textures(out)), 9)

            bad_strip = textures.Texture(b"txgrassbig0", b"", 0x1101, 16, 15, 8, pal8, [bytes(240)])
            with self.assertRaises(textures.TextureError):
                loose.slice_grass_strip(bad_strip, "txgrass0")

            empty_path = Path(folder) / "empty.img"
            empty_path.write_bytes(archive([]))
            empty = disc.Archive(empty_path)
            try:
                with self.assertRaises(textures.TextureError):
                    loose.build_grass_dictionary(particle, empty, models.Report())
            finally:
                empty.close()

    def test_procedural_frontend_pc_dictionary_has_mouse_and_crosshair(self):
        report = models.Report()
        data = loose.build_frontend_pc_dictionary(report)
        self.assertLessEqual(len(data), 0x3000)
        parsed = pc_textures(data)
        self.assertEqual([tex.name for tex in parsed], [b"mouse", b"crosshair"])
        for tex in parsed:
            self.assertEqual((tex.width, tex.height, tex.depth), (32, 32, 32))
            self.assertEqual(tex.platform, textures.PLATFORM_D3D9)
            self.assertEqual(tex.raster, textures.RASTER_8888)
            self.assertEqual(tex.format, textures.D3D_A8R8G8B8)
            self.assertEqual(tex.flags, textures.FLAG_ALPHA)
            self.assertEqual(tex.palette, b"")
            pixels = tex.levels[0]
            self.assertEqual(len(pixels), 32 * 32 * 4)
            # Confirm transparent background, dark outline, and white foreground are all present.
            rgba = {tuple(pixels[i : i + 4]) for i in range(0, len(pixels), 4)}
            self.assertIn((0, 0, 0, 0), rgba)
            self.assertIn((16, 16, 16, 255), rgba)
            self.assertIn((255, 255, 255, 255), rgba)

    def test_trailing_padding_on_single_level_texture_is_tolerated_only_when_not_mipmap(self):
        pal4 = grey_palette(4)
        padded = disc_dictionary(padded_single_level_texture(b"blue", 32, 4, 4, bytes([3]) * 128, pal4, 128))
        parsed = pc_textures(loose.convert_loose_dictionary(padded, models.Report()))
        self.assertEqual(len(parsed), 1)
        self.assertEqual(parsed[0].name, b"blue")
        self.assertEqual(parsed[0].levels, [join_nibbles(bytes([3]) * 128)])

        # Two valid uploads without RASTER_MIPMAP must still fail.
        blocks = to_blocks(bytes(1024), 32, 32)
        two_uploads = upload(16, 16, blocks) + upload(8, 8, to_blocks(bytes(256), 16, 16))
        colours = upload(16, 16, grey_palette(8))
        head = (
            struct.pack("<4I", 32, 32, 8, textures.RASTER_HAS_HEADERS)
            + bytes(32)
            + struct.pack("<4I", len(two_uploads), len(colours), 0, 0)
        )
        bogus = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
                chunk(2, b"bad\0"),
                chunk(2, bytes(4)),
                chunk(models.STRUCT, chunk(models.STRUCT, head), chunk(models.STRUCT, two_uploads, colours)),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(bogus, models.Report())

    def test_corrupt_loose_txd_structures_raise_texture_error(self):
        # Missing body struct inside native texture.
        missing_body = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
                chunk(2, b"name\0\0\0\0"),
                chunk(2, bytes(4)),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(missing_body, models.Report())

        # Body struct with only one sub-chunk instead of (head, pixels).
        one_subchunk = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
                chunk(2, b"name\0\0\0\0"),
                chunk(2, bytes(4)),
                chunk(models.STRUCT, chunk(models.STRUCT, bytes(64))),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(one_subchunk, models.Report())

        # Header struct shorter than 56 bytes.
        short_head = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
                chunk(2, b"name\0\0\0\0"),
                chunk(2, bytes(4)),
                chunk(models.STRUCT, chunk(models.STRUCT, bytes(32)), chunk(models.STRUCT, bytes(80))),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(short_head, models.Report())

        # Platform struct shorter than 8 bytes.
        short_plat = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2),
                chunk(2, b"name\0\0\0\0"),
                chunk(2, bytes(4)),
                chunk(models.STRUCT, chunk(models.STRUCT, bytes(64)), chunk(models.STRUCT, bytes(80))),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(short_plat, models.Report())

        # 4-bit and 8-bit textures whose palette_bytes are shorter than UPLOAD_HEADER + palette.
        blocks4 = to_blocks(bytes(512), 32, 16)
        texels_4 = upload(16, 8, join_nibbles(blocks4))
        short_pal_4 = bytes(textures.UPLOAD_HEADER + 60)
        head_4 = (
            struct.pack("<4I", 32, 16, 4, textures.RASTER_HAS_HEADERS)
            + bytes(32)
            + struct.pack("<4I", len(texels_4), len(short_pal_4), 0, 0)
        )
        txd_short_4 = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
                chunk(2, b"pal4\0\0\0\0"),
                chunk(2, bytes(4)),
                chunk(models.STRUCT, chunk(models.STRUCT, head_4), chunk(models.STRUCT, texels_4, short_pal_4)),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(txd_short_4, models.Report())

        blocks = to_blocks(bytes(256), 16, 16)
        texels_8 = upload(8, 8, blocks)
        short_pal_8 = bytes(textures.UPLOAD_HEADER + 1020)
        head_8 = (
            struct.pack("<4I", 16, 16, 8, textures.RASTER_HAS_HEADERS)
            + bytes(32)
            + struct.pack("<4I", len(texels_8), len(short_pal_8), 0, 0)
        )
        txd_short_8 = disc_dictionary(
            chunk(
                textures.NATIVE_TEXTURE,
                chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
                chunk(2, b"pal8\0\0\0\0"),
                chunk(2, bytes(4)),
                chunk(models.STRUCT, chunk(models.STRUCT, head_8), chunk(models.STRUCT, texels_8, short_pal_8)),
                chunk(models.EXTENSION),
            )
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(txd_short_8, models.Report())

    def test_usa_and_pal_end_to_end_conversion_and_loading_alias(self):
        for pal in (False, True):
            with self.subTest(pal=pal), tempfile.TemporaryDirectory() as folder:
                work = Path(folder)
                iso = work / "disc.iso"
                iso.write_bytes(disc_image(build_minimal_disc_files(pal=pal)))
                out = work / "out"
                stdout = io.StringIO()
                with contextlib.redirect_stdout(stdout):
                    status = loose.main(["--disc", str(iso), "--output", str(out)])
                self.assertEqual(status, 0, stdout.getvalue())

                # Direct-read TXDs must be 32-bit plain BGRA without palettes.
                for plain_rel in ("models/fonts.txd", "models/particle.txd", "models/generic/vehicle.txd", "models/fronten_pc.txd"):
                    parsed = pc_textures((out / plain_rel).read_bytes())
                    for tex in parsed:
                        self.assertEqual(tex.depth, 32, f"{plain_rel}:{tex.name}")
                        self.assertEqual(tex.palette, b"", f"{plain_rel}:{tex.name}")

                # Cached loose TXDs keep their palettes.
                for pal_rel in ("models/hud.txd", "models/fronten1.txd", "models/fronten2.txd", "models/fronten3.txd", "models/pcbtns.txd", "models/grass/plant1.txd", "models/txd/LD_OTB.txd"):
                    self.assertTrue((out / pal_rel).is_file(), pal_rel)
                    self.assertGreater(len(pc_textures((out / pal_rel).read_bytes())), 0)

                # Renamed and aliased outputs exist with expected textures.
                effects = pc_textures((out / "models/effectsPC.txd").read_bytes())
                self.assertEqual(len(effects), 3)
                loads = pc_textures((out / "models/txd/LOADSCS.txd").read_bytes())
                self.assertEqual(len(loads), 15)
                self.assertEqual(loads[0].name, b"loadsc0")
                self.assertEqual([tex.name for tex in loads], [f"loadsc{i}".encode() for i in range(15)])
                self.assertFalse((out / "models/txd/loadsuk.txd").exists())
                self.assertFalse((out / "models/txd/LOADSUK.txd").exists())

                report = json.loads((work / "out-loose-report.json").read_text())
                self.assertEqual(report["failures"], {})
                if pal:
                    self.assertEqual(report["counts"]["models/txd/LOADSCS.txd"]["textures renamed"], 1)
                else:
                    self.assertNotIn("textures renamed", report["counts"]["models/txd/LOADSCS.txd"])

    def test_disc_without_loading_screens_is_refused(self):
        files = build_minimal_disc_files(pal=False)
        del files["MODELS/TXD/LOADSCS.TXD"]
        with tempfile.TemporaryDirectory() as folder:
            iso = Path(folder) / "disc.iso"
            iso.write_bytes(disc_image(files))
            with self.assertRaises(disc.DiscError):
                loose.convert_loose(iso, Path(folder) / "out")

    def test_audit_required_files_classifies_all_categories(self):
        sample_required = [
            "data/gta.dat",
            "models/gta3.img",
            "models/fonts.txd",
            "models/effectsPC.txd",
            "models/pcbtns.txd",
            "models/grass/plant1.txd",
            "models/fronten_pc.txd",
            "models/txd/LOADSCS.txd",
            "audio/sfx/GENRL",
            "audio/streams/AA",
            "text/american.gxt",
            "text/french.gxt",
            "data/nonexistent.dat",
        ]
        with tempfile.TemporaryDirectory() as folder:
            usa_iso = Path(folder) / "usa.iso"
            usa_iso.write_bytes(disc_image(build_minimal_disc_files(pal=False)))
            pal_iso = Path(folder) / "pal.iso"
            pal_iso.write_bytes(disc_image(build_minimal_disc_files(pal=True)))

            usa_src = disc.DiscImage(usa_iso)
            pal_src = disc.DiscImage(pal_iso)
            try:
                usa_audit = {path: (status, detail) for path, status, detail in loose.audit_required_files(usa_src, sample_required)}
                pal_audit = {path: (status, detail) for path, status, detail in loose.audit_required_files(pal_src, sample_required)}
            finally:
                usa_src.close()
                pal_src.close()

        self.assertEqual(usa_audit["data/gta.dat"][0], "disc_direct")
        self.assertEqual(usa_audit["models/gta3.img"][0], "converted_archive")
        self.assertEqual(usa_audit["models/fonts.txd"][0], "converted_loose")
        self.assertIn("plain 32-bit", usa_audit["models/fonts.txd"][1])
        self.assertEqual(usa_audit["models/effectsPC.txd"], ("converted_loose", "MODELS/EFFECTS.TXD"))
        self.assertEqual(usa_audit["models/pcbtns.txd"], ("converted_loose", "MODELS/PS2BTNS.TXD"))
        self.assertEqual(usa_audit["models/grass/plant1.txd"][0], "derived_loose")
        self.assertEqual(usa_audit["models/fronten_pc.txd"][0], "generated_loose")
        self.assertEqual(usa_audit["models/txd/LOADSCS.txd"], ("converted_loose", "MODELS/TXD/LOADSCS.TXD"))
        self.assertEqual(pal_audit["models/txd/LOADSCS.txd"], ("converted_loose", "MODELS/TXD/LOADSUK.TXD (loadscuk -> loadsc0)"))
        self.assertEqual(usa_audit["audio/sfx/GENRL"][0], "absent_audio_pak")
        self.assertEqual(usa_audit["audio/streams/AA"][0], "absent_audio_pak")
        self.assertEqual(usa_audit["text/american.gxt"][0], "disc_direct")
        self.assertEqual(usa_audit["text/french.gxt"][0], "absent_language")
        self.assertEqual(pal_audit["text/french.gxt"][0], "disc_direct")
        self.assertEqual(usa_audit["data/nonexistent.dat"][0], "missing")

    def test_existing_output_directory_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            iso = work / "disc.iso"
            iso.write_bytes(disc_image(build_minimal_disc_files(pal=False)))
            out = work / "out"
            out.mkdir()
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                loose.main(["--disc", str(iso), "--output", str(out)])

    def test_loose_1555_palette_collisions_pal_renames_and_cli_error_handling(self):
        # 1555 4-bit palette texture (matching LD_CHAT.TXD) converts cleanly in loose.py.
        pal1555 = struct.pack("<16H", 0x0000, 0x801F, *([0xFFFF] * 14)).ljust(48, b"\0")
        txd1555 = disc_dictionary(
            disc_texture(
                b"dpad_lr",
                32,
                32,
                4,
                [(32, 32, bytes([1]) * 1024)],
                pal1555,
                raster=textures.RASTER_PALETTE_4 | textures.RASTER_1555,
            )
        )
        parsed = pc_textures(loose.convert_loose_dictionary(txd1555, models.Report()))
        self.assertEqual(parsed[0].name, b"dpad_lr")
        self.assertEqual(parsed[0].palette[4:8], bytes((0xF8, 0, 0, 255)))

        # PAL LOADSUK.TXD missing loadscuk or already containing loadsc0 must fail.
        pal_missing = disc_dictionary(disc_texture(b"loadsc1", 16, 16, 8, [(16, 16, bytes(256))], grey_palette(8)))
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(pal_missing, models.Report(), renames={b"loadscuk": b"loadsc0"})
        pal_collision = disc_dictionary(
            disc_texture(b"loadscuk", 16, 16, 8, [(16, 16, bytes(256))], grey_palette(8)),
            disc_texture(b"loadsc0", 16, 16, 8, [(16, 16, bytes(256))], grey_palette(8)),
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(pal_collision, models.Report(), renames={b"loadscuk": b"loadsc0"})

        # Case-insensitive output collision in plan_loose_dictionaries raises DiscError.
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            files = build_minimal_disc_files(pal=False)
            files["MODELS/EFFECTSPC.TXD"] = files["MODELS/EFFECTS.TXD"]
            iso = work / "collide.iso"
            iso.write_bytes(disc_image(files))
            with self.assertRaises(disc.DiscError):
                loose.convert_loose(iso, work / "out")

            # Missing --game-files path returns exit code 2 instead of crashing with traceback.
            valid_iso = work / "valid.iso"
            valid_iso.write_bytes(disc_image(build_minimal_disc_files(pal=False)))
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                code = loose.main(
                    [
                        "--disc",
                        str(valid_iso),
                        "--output",
                        str(work / "out_ok"),
                        "--game-files",
                        str(work / "missing.list"),
                    ]
                )
            self.assertEqual(code, 2)
            self.assertIn("loose:", err.getvalue())
            self.assertFalse((work / "out_ok").exists())
            self.assertFalse((work / "out_ok-loose-manifest.tsv").exists())
            self.assertFalse((work / "out_ok-loose-report.json").exists())
            self.assertFalse((work / "out_ok-audit.tsv").exists())

        # Duplicate rename targets and body children=None raise TextureError cleanly.
        dup_target_txd = disc_dictionary(
            disc_texture(b"a", 16, 16, 8, [(16, 16, bytes(256))], grey_palette(8)),
            disc_texture(b"b", 16, 16, 8, [(16, 16, bytes(256))], grey_palette(8)),
        )
        with self.assertRaises(textures.TextureError):
            loose.convert_loose_dictionary(
                dup_target_txd, models.Report(), renames={b"a": b"same", b"b": b"SAME"}
            )
        none_body = chunk(
            textures.NATIVE_TEXTURE,
            chunk(models.STRUCT, textures.PLATFORM_PS2, struct.pack("<I", 0x1106)),
            chunk(2, b"n\0\0\0"),
            chunk(2, bytes(4)),
            chunk(models.STRUCT, b""),
        )
        parsed_none = models.parse_chunks(none_body, 0, len(none_body), {textures.NATIVE_TEXTURE})[0]
        with self.assertRaises(textures.TextureError):
            loose.read_loose_texture(parsed_none)

        # pack_dictionary enforces 16-bit texture count.
        with self.assertRaises(textures.TextureError):
            loose.pack_dictionary([None] * 0x10000, loose.DEFAULT_VERSION, models.Report())


if __name__ == "__main__":
    unittest.main()
