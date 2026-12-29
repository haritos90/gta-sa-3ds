#!/usr/bin/env python3
"""Synthetic tests for standalone PlayStation 2 ISO validation and full conversion."""

import contextlib
import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
# Worker processes import the converter's modules by name, so its folder stays on sys.path.
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tools" / "ps2-world"))
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tests"))

import audio
import convert
import disc
import loose
import models
import scripts
import texts
from test_ps2_audio import (
    build_synthetic_elf_and_overlay,
    make_adpcm_block,
    make_sfx_bank,
    make_track_header,
)
from test_ps2_loose import build_minimal_disc_files
from test_ps2_scripts import arg_i8, build_main_scm, encode_op
from test_ps2_world import (
    FLAT,
    SECTOR,
    SQUARE,
    archive,
    batch,
    disc_dictionary,
    disc_geometry,
    disc_model,
    disc_record,
    disc_texture,
    grey_palette,
    native_mesh,
    pc_textures,
    PcGeometry,
)


def pack_directory_sectors(record_list):
    """Pack ISO 9660 directory records across sectors without crossing 2048-byte boundaries."""
    out = bytearray()
    sector_used = 0
    for rec in record_list:
        if sector_used + len(rec) > SECTOR:
            out.extend(bytes(SECTOR - sector_used))
            sector_used = 0
        out.extend(rec)
        sector_used += len(rec)
    if sector_used or not out:
        out.extend(bytes(SECTOR - sector_used))
    return bytes(out)


def build_iso(files):
    """Build a multi-sector ISO 9660 image from an upper-case relative path to bytes dict."""
    folders = {""}
    for path in files:
        parts = path.upper().split("/")[:-1]
        for depth in range(len(parts)):
            folders.add("/".join(parts[: depth + 1]))
    ordered_folders = sorted(folders)

    # First pass computes directory sector counts so file extents start after all directories.
    dir_entries = {folder: [] for folder in ordered_folders}
    for folder in ordered_folders[1:]:
        parent, _, name = folder.rpartition("/")
        dir_entries[parent].append((name, folder, True))
    for path in sorted(files):
        upper = path.upper()
        parent, _, name = upper.rpartition("/")
        dir_entries[parent].append((name, upper, False))

    dir_sizes = {}
    for folder in ordered_folders:
        dummy = [disc_record(b"\0", 0, 0, True), disc_record(b"\1", 0, 0, True)]
        for name, _, is_dir in dir_entries[folder]:
            rec_name = name.encode("latin1") if is_dir else name.encode("latin1") + b";1"
            dummy.append(disc_record(rec_name, 0, 0, is_dir))
        dir_sizes[folder] = len(pack_directory_sectors(dummy))

    next_sector = 17
    dir_sectors = {}
    for folder in ordered_folders:
        dir_sectors[folder] = next_sector
        next_sector += dir_sizes[folder] // SECTOR

    file_sectors = {}
    body_chunks = []
    upper_files = {path.upper(): data for path, data in files.items()}
    for path in sorted(upper_files):
        data = upper_files[path]
        file_sectors[path] = next_sector
        padded_len = ((len(data) + SECTOR - 1) // SECTOR) * SECTOR
        body_chunks.append(data + bytes(padded_len - len(data)))
        next_sector += padded_len // SECTOR

    dir_blobs = []
    for folder in ordered_folders:
        parent = folder.rpartition("/")[0] if folder else ""
        recs = [
            disc_record(b"\0", dir_sectors[folder], dir_sizes[folder], True),
            disc_record(b"\1", dir_sectors[parent], dir_sizes[parent], True),
        ]
        for name, target, is_dir in dir_entries[folder]:
            if is_dir:
                recs.append(disc_record(name.encode("latin1"), dir_sectors[target], dir_sizes[target], True))
            else:
                recs.append(disc_record(name.encode("latin1") + b";1", file_sectors[target], len(upper_files[target])))
        dir_blobs.append(pack_directory_sectors(recs))

    volume = bytearray(SECTOR)
    volume[:6] = b"\1CD001"
    struct.pack_into("<I", volume, 80, next_sector)
    struct.pack_into(">I", volume, 84, next_sector)
    root = disc_record(b"\0", dir_sectors[""], dir_sizes[""], True)
    volume[156 : 156 + len(root)] = root
    return bytes(16 * SECTOR) + bytes(volume) + b"".join(dir_blobs) + b"".join(body_chunks)


def build_synthetic_engine_source(src_dir):
    """Create minimal synthetic engine source headers for standalone audio and script checks."""
    (src_dir / "Audio" / "PC").mkdir(parents=True, exist_ok=True)
    (src_dir / "Animation").mkdir(parents=True, exist_ok=True)
    (src_dir / "Control").mkdir(parents=True, exist_ok=True)

    (src_dir / "Audio" / "AudioTracks.h").write_text(
        "enum {\n"
        "  AUDIO_TRACK_AMBIENCE_0,\n"
        "  AUDIO_TRACK_CUTSCENE_BCESAR_2,\n"
        "  AUDIO_TRACK_CUTSCENE_GARAGE1B,\n"
        "  AUDIO_TRACK_CUTSCENE_GARAGE1C,\n"
        "  AUDIO_TRACK_CUTSCENE_GARAGE_3A,\n"
        "};\n",
        encoding="utf-8",
    )
    (src_dir / "Animation" / "CutsceneMgr_overlay.cpp").write_text(
        'static AudioTrackNameIdAssoc musicNameIdAssoc[] = {\n'
        '  {"BCESAR2", AUDIO_TRACK_CUTSCENE_BCESAR_2},\n'
        '  {"GARAG1B", AUDIO_TRACK_CUTSCENE_GARAGE1B},\n'
        '  {"GARAG1C", AUDIO_TRACK_CUTSCENE_GARAGE1C},\n'
        '  {"GARAG3A", AUDIO_TRACK_CUTSCENE_GARAGE_3A},\n'
        '  {nullptr, 0},\n'
        '};\n',
        encoding="utf-8",
    )
    ctx_lines = ["0, -1, -1, -1, -1, -1, 7000, 0,"]
    ctx_lines.append("1, 10, -1, 106, -1, 115, 7000, 0,")
    for idx in range(2, 354):
        ctx_lines.append(f"{idx}, 0, -1, 0, -1, 0, 7000, 0,")
    ctx_lines.append("-1, -1, -1, -1, -1, -1, -1, 0,")
    (src_dir / "Audio" / "AEPedSpeechAudioEntityData.inl").write_text(
        "short gSpeechContextLookup[355][8] = {\n" + "\n".join(ctx_lines) + "\n};\n",
        encoding="utf-8",
    )
    (src_dir / "Audio" / "PC" / "GlobalSpeechContexts.h").write_text(
        "enum {\n  CONTEXT_GLOBAL_NONE,\n};\n",
        encoding="utf-8",
    )
    (src_dir / "Control" / "script.h").write_text(
        "#define SIZE_MAIN_SCRIPT 200000\n"
        "#define SIZE_MISSION_SCRIPT 69000\n"
        "#define NUM_MULTI_SCRIPTS 200\n"
        "#define NUM_MISSION_LOCAL_VARIABLES 1024\n"
        "#define NUM_USED_OBJECTS 395\n",
        encoding="utf-8",
    )


def build_synthetic_standalone_files(
    boot_name="SLUS_209.46",
    version="3.00",
    vmode="NTSC",
    pal=False,
    include_all_game_files=True,
    omit_files=(),
):
    """Build a complete synthetic PlayStation 2 disc file dictionary with zero game data."""
    files = build_minimal_disc_files(pal=pal)

    # Replace synthetic GTA3.IMG with world model, texture, collision, and grass ground texture.
    model = disc_model(disc_geometry([native_mesh(batch(SQUARE, (0, 1), FLAT))], models.FLAG_TEXTURED))
    tex = disc_dictionary(disc_texture(b"wall", 16, 16, 4, [(32, 16, bytes(512))], grey_palette(4)))
    gras07_txd = disc_dictionary(
        disc_texture(b"gras07Si", 32, 16, 8, [(32, 16, bytes([2]) * (32 * 16))], grey_palette(8))
    )
    files["MODELS/GTA3.IMG"] = archive([
        ("wall.dff", model),
        ("wall.txd", tex),
        ("town.col", b"COLL" + bytes(16)),
        ("gta_procflowers.txd", gras07_txd),
    ])
    files["MODELS/GTA_INT.IMG"] = archive([("room.dff", model), ("room.txd", tex)])
    files["MODELS/CUTSCENE.IMG"] = archive([("actor.dff", model), ("actor.txd", tex)])
    files["MODELS/PLAYER.IMG"] = archive([("shirt.dff", b"plain clothes model"), ("shirt.txd", tex)])

    # Build valid synthetic MAIN.SCM and SCRIPT.IMG with matching seg5 header.
    seg5 = b"\x01\x02\x03\x04\x05\x06\x07\x08"
    main_code = encode_op(1, arg_i8(0))
    mission_code = encode_op(78)
    streamed_code = encode_op(78)
    files["DATA/SCRIPT/MAIN.SCM"] = build_main_scm(
        main_code,
        missions=(mission_code,),
        streamed=(("demo.scm", streamed_code),),
        objects=("testobj",),
        seg5=seg5,
    )
    files["DATA/SCRIPT/SCRIPT.IMG"] = archive([
        ("aaa.scm", seg5 + bytes(16)),
        ("demo.scm", streamed_code),
    ])

    # Build synthetic GXT archives containing PS2 button codes for remapping verification.
    languages = texts.LANGUAGES if pal else ("AMERICAN",)
    for lang in languages:
        gxt_tables = {
            "MAIN": {
                texts.gxt_hash("TEST_RUN"): b"Press ~x~ to sprint and ~o~ to fire",
                texts.gxt_hash("TEST_CAR"): b"Press ~t~ to enter ~1~ cars",
                texts.gxt_hash("TEST_LBL"): b"Zone ~a~ ready",
            },
            "SUB": {
                texts.gxt_hash("SUB_MSG"): b"Tap ~q~ to jump",
            },
        }
        files[f"TEXT/{lang}.GXT"] = texts.write_gxt(gxt_tables)

    # Build synthetic boot ELF, cutscene overlay, SFX banks, and stream packs.
    script_banks = [
        323, 320, 281, 159, 310, 159, 302, 249, 159, 296,
        346, 295, 314, 258, 251, 159, 159, 317, 324, 298,
        306, 334, 321, 322, 285, 279, 325, 292, 344, 345,
    ]
    cut_entries = [
        ("BCESAR2", 1),
        ("GARAG1B", 3),
        ("GARAG1C", 4),
        ("GARAG3A", 2),
    ]
    elf_bytes, overlay_bytes, _ = build_synthetic_elf_and_overlay(
        script_banks=script_banks,
        script_null_bank=159,
        scanner_base=357,
        ply_rows=107,
        gfd_rows=116,
        ctx_rows=354,
        cutscene_entries=cut_entries,
    )

    sfx_names = ["FEET", "GENRL", "PAIN_A", "SCRIPT", "SPC_EA", "SPC_FA", "SPC_GA", "SPC_NA", "SPC_PA"]
    pak_bytes = {name: bytearray() for name in sfx_names}
    bank_entries = []
    silent_snd = (audio.SILENT_ADPCM_BLOCK, -1, 12000, 0)
    for bid in range(710):
        if bid < 7:
            pidx, ns = 0, 1
        elif bid < 144:
            pidx = 1
            ns = 26 if bid == 59 else 12 if bid == 74 else 85 if bid == 143 else 1
        elif bid < 147:
            pidx, ns = 2, 1
        elif bid < 365:
            pidx = 3
            ns = audio.SCANNER_BANK_SOUND_COUNTS[bid - 357] if 357 <= bid < 363 else 1
        elif bid < 411:
            pidx, ns = 4, 1
        elif bid < 429:
            pidx, ns = 5, 10
        elif bid < 638:
            pidx, ns = 6, 10
        elif bid < 690:
            pidx, ns = 7, 1
        else:
            pidx, ns = 8, 10
        buf = pak_bytes[sfx_names[pidx]]
        off = len(buf)
        hdr, pay = make_sfx_bank([silent_snd] * ns)
        buf.extend(hdr)
        buf.extend(pay)
        bank_entries.append((pidx, off, len(pay)))

    bankslot = bytearray(struct.pack("<H", 46))
    sram = 20496
    for _ in range(46):
        slot = bytearray(audio.BANK_SLOT_BYTES)
        audio.BANK_SLOT_HEADER.pack_into(slot, 0, sram, 2048, 0, 0, -1, 0)
        bankslot.extend(slot)
        sram += 2048
    eventvol = bytes(i & 0x7F for i in range(45403))

    strm_names = ["AA", "AMBIENCE", "CUTSCENE"]
    strm_buffers = {name: bytearray() for name in strm_names}
    trak_entries = []

    def append_track(pack_idx, pack_name, tid, num_streams):
        l_blk = make_adpcm_block(8, 1, 2, [tid + 1] * 28) * 2
        r_blk = make_adpcm_block(8, 2, 2, [-(tid + 1)] * 28) * 2
        if num_streams == 4:
            hdr = make_track_header(
                [(100 * (tid + 1), 1)],
                [(2048, 750, 0), (2048, 750, 0), (len(l_blk), 24000, 0), (len(r_blk), 24000, 0)],
                4,
            )
            frame = (
                b"\x55" * audio.DISC_EQ_SKIP
                + l_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                + r_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
            )
        else:
            hdr = make_track_header(
                [(100 * (tid + 1), 2)],
                [(len(l_blk), 24000, 0), (len(r_blk), 24000, 0)],
                2,
            )
            frame = (
                l_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                + r_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                + bytes(0x1000)
            )
        buf = strm_buffers[pack_name]
        trak_entries.append((pack_idx, len(buf), len(frame)))
        buf.extend(hdr)
        buf.extend(frame)

    append_track(0, "AA", 0, 4)
    append_track(1, "AMBIENCE", 1, 2)
    append_track(2, "CUTSCENE", 2, 2)
    append_track(2, "CUTSCENE", 3, 2)
    append_track(2, "CUTSCENE", 4, 2)

    cnf_lines = [f"BOOT2 = cdrom0:\\{boot_name};1"]
    if version is not None:
        cnf_lines.append(f"VER = {version}")
    if vmode:
        cnf_lines.append(f"VMODE = {vmode}")
    files["SYSTEM.CNF"] = ("\r\n".join(cnf_lines) + "\r\n").encode("latin1")
    files[boot_name.upper()] = elf_bytes
    files["CUTSCENE.PM" if pal else "CUTSCENE.NM"] = overlay_bytes

    files["AUDIO/CONFIG/PAKFILES.DAT"] = audio.serialize_pakfiles_dat(sfx_names)
    files["AUDIO/CONFIG/STRMPAKS.DAT"] = audio.serialize_strmpaks_dat(strm_names)
    files["AUDIO/CONFIG/BANKLKUP.DAT"] = audio.serialize_lookup_table(bank_entries)
    files["AUDIO/CONFIG/BANKSLOT.DAT"] = bytes(bankslot)
    files["AUDIO/CONFIG/TRAKLKUP.DAT"] = audio.serialize_lookup_table(trak_entries)
    files["AUDIO/CONFIG/EVENTVOL.DAT"] = eventvol
    for name, buf in pak_bytes.items():
        files[f"AUDIO/SFX/{name}01.PAK"] = bytes(buf)
    for name, buf in strm_buffers.items():
        files[f"AUDIO/STREAMS/{name}.PAK"] = bytes(buf)

    # Populate required direct-copy disc paths and extra PS2-only files that must be skipped.
    files["STREAM.INI"] = b"memory 13550\r\n"
    files["ANIM/CUTS.IMG"] = archive([])
    files["ANIM/PED.IFP"] = b"ANP3" + bytes(16)
    files["DATA/PATHS/CARREC.IMG"] = archive([])
    files["MODELS/COLL/PEDS.COL"] = b"COLL" + bytes(16)
    files["MODELS/COLL/WEAPONS.COL"] = b"COLL" + bytes(16)
    files["MODELS/EFFECTS.FXP"] = b"FX_PROJECT_DATA:\r\n"
    files["MODELS/GENERIC/ARROW.DFF"] = b"plain generic model"
    files["DATA/DECISION/ALLOWED/M_STEAL.PED"] = b"# extra mixed-case folder file\n"

    for req_path in loose.load_required_paths(convert.GAME_FILES_LIST):
        upper = req_path.upper()
        lower = req_path.lower()
        if lower.startswith(("audio/", "text/")) or lower.endswith(".txd") or lower in convert.ARCHIVES:
            continue
        if include_all_game_files or upper in disc.REQUIRED_DISC_FILES:
            files.setdefault(upper, f"stub:{req_path}\n".encode("ascii"))

    # Add PS2-only files and DVD padding that standalone conversion must exclude.
    files["AUDIO/PAD"] = bytes(4096)
    files["AUDIO/SFX/GENRL02.PAK"] = b"duplicate sfx pack"
    files["MOVIES/OPEN1.PSS"] = b"ps2 video"
    files["SYSTEM/IOPAUDIO.IRX"] = b"ps2 iop driver"
    files["FILELOAD.NM"] = b"ps2 overlay"
    files["MODELS/CINFO.BIN"] = b"ps2 col cache"
    files["MODELS/MINFO.BIN"] = b"ps2 model cache"
    files["MODELS/GTA3_1.IMG"] = b"duplicate dvd archive"

    for drop in omit_files:
        files.pop(drop.upper(), None)
    return files


def hash_tree(root):
    """Return {relative_posix_path: sha256_hex} for every file under root."""
    hashes = {}
    for path in sorted(root.rglob("*")):
        if path.is_file():
            rel = path.relative_to(root).as_posix()
            hashes[rel] = hashlib.sha256(path.read_bytes()).hexdigest()
    return hashes


class DiscValidationTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.work = Path(self.folder.name)

    def _write_iso(self, name, files):
        iso_path = self.work / name
        iso_path.write_bytes(build_iso(files))
        return iso_path

    def test_accepts_all_seven_official_serials_with_expected_verification_flags(self):
        cases = [
            ("SLUS_209.46", "3.00", "NTSC", "SLUS-20946", True),
            ("SLUS_209.46", "1.03", "NTSC", "SLUS-20946", False),
            ("SLES_525.41", "2.01", "PAL", "SLES-52541", True),
            ("SLES_529.27", "2.00", "PAL", "SLES-52927", False),
            ("SLPM_659.84", "1.00", "NTSC", "SLPM-65984", False),
            ("SLPM_667.88", "1.00", "NTSC", "SLPM-66788", False),
            ("SLPM_550.92", "1.00", "NTSC", "SLPM-55092", False),
            ("SLPM_552.92", "1.00", "NTSC", "SLPM-55292", False),
        ]
        for idx, (boot, ver, vmode, expected_serial, expected_verified) in enumerate(cases):
            files = build_synthetic_standalone_files(
                boot_name=boot,
                version=ver,
                vmode=vmode,
                pal=(vmode == "PAL"),
                include_all_game_files=False,
            )
            # Mutate file contents to prove acceptance uses serials rather than content hashes.
            files["STREAM.INI"] = f"memory {13000 + idx}\n".encode("ascii")
            iso_path = self._write_iso(f"disc_{idx}.iso", files)
            info = disc.validate_disc(iso_path)
            self.assertEqual(info.serial, expected_serial)
            self.assertEqual(info.version, ver)
            self.assertEqual(info.boot_file, boot.upper())
            self.assertEqual(info.verified, expected_verified)
            if expected_verified:
                self.assertIsNone(info.warning)
            else:
                self.assertIsNotNone(info.warning)
                self.assertIn(expected_serial, info.warning)

    def test_refuses_non_san_andreas_serial(self):
        files = build_synthetic_standalone_files(
            boot_name="SLUS_999.99",
            version="1.00",
            include_all_game_files=False,
        )
        iso_path = self._write_iso("foreign.iso", files)
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(iso_path)
        self.assertIn("not a GTA San Andreas PS2 disc image", str(ctx.exception))
        self.assertIn("SLUS-99999", str(ctx.exception))

        out_dir = self.work / "foreign_out"
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            status = convert.main(["--disc", str(iso_path), "--output", str(out_dir), "--jobs", "1"])
        self.assertEqual(status, 2)
        self.assertIn("SLUS-99999", err.getvalue())
        self.assertFalse(out_dir.exists())

    def test_refuses_missing_system_cnf_missing_boot2_and_non_iso(self):
        not_iso = self.work / "not.iso"
        not_iso.write_bytes(b"not an iso image" * 100)
        with self.assertRaises(disc.DiscError):
            disc.validate_disc(not_iso)

        no_cnf = self._write_iso("no_cnf.iso", {"STREAM.INI": b"memory 1\n"})
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(no_cnf)
        self.assertIn("SYSTEM.CNF", str(ctx.exception))

        no_boot = self._write_iso("no_boot.iso", {"SYSTEM.CNF": b"VER = 3.00\r\nVMODE = NTSC\r\n"})
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(no_boot)
        self.assertIn("BOOT2", str(ctx.exception))

    def test_refuses_truncated_iso_image(self):
        files = build_synthetic_standalone_files(include_all_game_files=False)
        raw_iso = build_iso(files)

        # Case 1: file payload cut short (even when volume space size is zeroed out).
        full_path = self.work / "full.iso"
        full_path.write_bytes(raw_iso)
        with disc.DiscImage(full_path) as full_disc:
            last_path, (last_off, last_size) = max(full_disc.files.items(), key=lambda kv: kv[1][0] + kv[1][1])
        mutated = bytearray(raw_iso[: last_off + last_size - 16])
        mutated[16 * SECTOR + 80 : 16 * SECTOR + 88] = bytes(8)
        mid_file = self.work / "truncated_file.iso"
        mid_file.write_bytes(bytes(mutated))
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(mid_file)
        self.assertIn("image is truncated", str(ctx.exception))
        self.assertIn(last_path, str(ctx.exception))

        # Case 2: image cut short before PVD declared volume space size.
        short_vol = self.work / "truncated_vol.iso"
        short_vol.write_bytes(raw_iso[:-512])
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(short_vol)
        self.assertIn("image is truncated", str(ctx.exception))

        # Case 3: directory table cut short before root extent completes.
        short_dir = self.work / "truncated_dir.iso"
        short_dir.write_bytes(raw_iso[: 17 * SECTOR + 512])
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(short_dir)
        self.assertIn("image is truncated", str(ctx.exception))

    def test_refuses_incomplete_iso_missing_required_files(self):
        required_drops = [
            ("MODELS/GTA3.IMG", "MODELS/GTA3.IMG"),
            ("CUTSCENE.NM", "CUTSCENE.NM"),
            ("AUDIO/SFX/GENRL01.PAK", "AUDIO/SFX/GENRL01.PAK"),
            ("SLUS_209.46", "SLUS_209.46"),
            ("MODELS/TXD/LOADSCS.TXD", "MODELS/TXD/LOADSCS.TXD"),
            ("TEXT/AMERICAN.GXT", "TEXT/AMERICAN.GXT"),
        ]
        for idx, (drop_path, expected_mention) in enumerate(required_drops):
            files = build_synthetic_standalone_files(
                include_all_game_files=False,
                omit_files=(drop_path,),
            )
            iso_path = self._write_iso(f"incomplete_{idx}.iso", files)
            with self.assertRaises(disc.DiscError) as ctx:
                disc.validate_disc(iso_path)
            self.assertIn("incomplete disc image: missing", str(ctx.exception))
            self.assertIn(expected_mention, str(ctx.exception))

        # PAL discs that carry non-English GXTs but omit TEXT/AMERICAN.GXT must still fail fast.
        pal_no_american = build_synthetic_standalone_files(
            boot_name="SLES_525.41",
            version="2.01",
            vmode="PAL",
            pal=True,
            include_all_game_files=False,
            omit_files=("TEXT/AMERICAN.GXT",),
        )
        pal_iso = self._write_iso("pal_missing_american.iso", pal_no_american)
        with self.assertRaises(disc.DiscError) as ctx:
            disc.validate_disc(pal_iso)
        self.assertIn("TEXT/AMERICAN.GXT", str(ctx.exception))


class StandaloneConvertTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.work = Path(self.folder.name)
        self.src_dir = self.work / "src"
        build_synthetic_engine_source(self.src_dir)

    def _run_standalone(self, iso_path, out_name):
        out_dir = self.work / out_name
        stdout = io.StringIO()
        stderr = io.StringIO()
        args = [
            "--disc",
            str(iso_path),
            "--output",
            str(out_dir),
            "--jobs",
            "1",
            "--source",
            str(self.src_dir),
        ]
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            status = convert.main(args)
        return status, out_dir, stdout.getvalue(), stderr.getvalue()

    def test_end_to_end_synthetic_usa_standalone_and_determinism(self):
        iso_path = self.work / "usa.iso"
        iso_path.write_bytes(build_iso(build_synthetic_standalone_files(pal=False)))

        status1, out1, _, err1 = self._run_standalone(iso_path, "usa_out1")
        status2, out2, _, err2 = self._run_standalone(iso_path, "usa_out2")

        self.assertEqual(status1, 0)
        self.assertEqual(status2, 0)
        self.assertEqual(err1, "")
        self.assertEqual(err2, "")

        # Verify every converted file category is present and structurally valid.
        self.assertEqual((out1 / "stream.ini").read_bytes(), b"memory 13550\r\n")
        self.assertTrue((out1 / "anim/cuts.img").is_file())
        self.assertTrue((out1 / "anim/ped.ifp").is_file())
        self.assertTrue((out1 / "data/Paths/carrec.img").is_file())
        self.assertTrue((out1 / "data/Decision/Allowed/Cop.ped").is_file())
        self.assertTrue((out1 / "data/Decision/Allowed/m_steal.ped").is_file())
        self.assertTrue((out1 / "data/maps/LA/LAe.ide").is_file())
        self.assertTrue((out1 / "data/maps/Audiozon.ipl").is_file())
        self.assertTrue((out1 / "models/coll/peds.col").is_file())
        self.assertTrue((out1 / "models/effects.fxp").is_file())
        self.assertTrue((out1 / "models/grass/grass0_1.dff").is_file())
        self.assertTrue((out1 / "models/generic/arrow.dff").is_file())

        # Verify archives converted with player clothes kept plain.
        gta3 = disc.Archive(out1 / "models/gta3.img")
        try:
            entries = {entry[0]: gta3.read(entry) for entry in gta3.entries}
            self.assertEqual(len(PcGeometry(entries["wall.dff"]).triangles), 2)
            self.assertEqual(pc_textures(entries["wall.txd"])[0].depth, 4)
            self.assertTrue(entries["town.col"].startswith(b"COLL"))
        finally:
            gta3.close()

        player = disc.Archive(out1 / "models/player.img")
        try:
            shirt, picture = (player.read(entry) for entry in player.entries)
            self.assertEqual(shirt.rstrip(b"\0"), b"plain clothes model")
            self.assertEqual(pc_textures(picture)[0].depth, 32)
        finally:
            player.close()

        # Verify loose TXDs including derived grass and procedural frontend sprites.
        self.assertEqual(len(pc_textures((out1 / "models/grass/plant1.txd").read_bytes())), 9)
        self.assertEqual(
            [tex.name for tex in pc_textures((out1 / "models/fronten_pc.txd").read_bytes())],
            [b"mouse", b"crosshair"],
        )
        self.assertEqual(pc_textures((out1 / "models/fonts.txd").read_bytes())[0].depth, 32)
        self.assertEqual(pc_textures((out1 / "models/generic/vehicle.txd").read_bytes())[0].depth, 32)
        self.assertTrue((out1 / "models/effectsPC.txd").is_file())
        self.assertTrue((out1 / "models/pcbtns.txd").is_file())
        self.assertTrue((out1 / "models/txd/LOADSCS.txd").is_file())
        self.assertTrue((out1 / "models/txd/LD_OTB.txd").is_file())

        # Verify GXT conversion remapped PS2 button tokens and injected port strings.
        _, gxt_tables = texts.read_gxt((out1 / "text/american.gxt").read_bytes())
        for entries in gxt_tables.values():
            for value in entries.values():
                self.assertEqual(texts.find_ps2_button_tokens(value), [])
        self.assertIn(texts.gxt_hash("FET_PAU"), gxt_tables["MAIN"])
        self.assertFalse((out1 / "text/french.gxt").exists())

        # Verify audio configs, PS2AUDIO.DAT, SFX packs, and compacted P2AD streams.
        ps2audio_bytes = (out1 / "audio/CONFIG/PS2AUDIO.DAT").read_bytes()
        self.assertEqual(ps2audio_bytes[:4], b"PS2A")
        self.assertEqual(len(ps2audio_bytes), 65814)
        self.assertTrue((out1 / "audio/sfx/GENRL").is_file())
        aa_stream = (out1 / "audio/streams/AA").read_bytes()
        self.assertEqual(aa_stream[audio.TRACK_HEADER_BYTES : audio.TRACK_HEADER_BYTES + 4], b"P2AD")

        # Verify DVD padding and PS2-only system binaries were excluded.
        written_lower = {p.relative_to(out1).as_posix().lower() for p in out1.rglob("*") if p.is_file()}
        for forbidden in (
            "audio/pad",
            "audio/sfx/genrl02.pak",
            "movies/open1.pss",
            "system/iopaudio.irx",
            "fileload.nm",
            "slus_209.46",
            "system.cnf",
            "models/cinfo.bin",
            "models/minfo.bin",
            "models/gta3_1.img",
        ):
            self.assertNotIn(forbidden, written_lower)

        # Verify report, game-files.list coverage (208/212 on USA), and manifest accuracy.
        report = json.loads((self.work / "usa_out1-report.json").read_text(encoding="utf-8"))
        self.assertEqual(report["mode"], "standalone")
        self.assertEqual(report["failures"], {})
        self.assertEqual(report["disc"]["serial"], "SLUS-20946")
        self.assertTrue(report["disc"]["verified"])
        self.assertEqual(report["game_files"]["present"], 208)
        self.assertEqual(report["game_files"]["required_total"], 212)
        self.assertEqual(report["game_files"]["missing"], [])
        self.assertEqual(len(report["game_files"]["missing_languages"]), 4)

        manifest_rows = [
            line.split("\t")
            for line in (self.work / "usa_out1-manifest.tsv").read_text(encoding="utf-8").splitlines()
        ]
        manifest_paths = {row[2] for row in manifest_rows}
        actual_paths = {p.relative_to(out1).as_posix() for p in out1.rglob("*") if p.is_file()}
        self.assertEqual(manifest_paths, actual_paths)
        for _, size_str, _ in manifest_rows:
            self.assertLessEqual(int(size_str), convert.LARGEST_FILE)

        # Verify repeat standalone runs produce byte-identical outputs, manifests, and reports.
        self.assertEqual(hash_tree(out1), hash_tree(out2))
        self.assertEqual(
            (self.work / "usa_out1-manifest.tsv").read_bytes(),
            (self.work / "usa_out2-manifest.tsv").read_bytes(),
        )
        self.assertEqual(
            (self.work / "usa_out1-report.json").read_bytes(),
            (self.work / "usa_out2-report.json").read_bytes(),
        )

    def test_end_to_end_synthetic_pal_standalone_reaches_full_212_coverage(self):
        iso_path = self.work / "pal.iso"
        iso_path.write_bytes(
            build_iso(
                build_synthetic_standalone_files(
                    boot_name="SLES_525.41",
                    version="2.01",
                    vmode="PAL",
                    pal=True,
                )
            )
        )
        status, out_dir, _, stderr = self._run_standalone(iso_path, "pal_out")
        self.assertEqual(status, 0)
        self.assertEqual(stderr, "")

        # Verify PAL LOADSUK -> LOADSCS alias and all five GXT languages.
        load_names = [tex.name for tex in pc_textures((out_dir / "models/txd/LOADSCS.txd").read_bytes())]
        self.assertIn(b"loadsc0", load_names)
        self.assertNotIn(b"loadscuk", load_names)
        for lang in ("american", "french", "german", "italian", "spanish"):
            gxt_path = out_dir / "text" / f"{lang}.gxt"
            self.assertTrue(gxt_path.is_file())
            _, parsed = texts.read_gxt(gxt_path.read_bytes())
            for entries in parsed.values():
                for value in entries.values():
                    self.assertEqual(texts.find_ps2_button_tokens(value), [])

        report = json.loads((self.work / "pal_out-report.json").read_text(encoding="utf-8"))
        self.assertEqual(report["failures"], {})
        self.assertEqual(report["disc"]["serial"], "SLES-52541")
        self.assertTrue(report["disc"]["verified"])
        self.assertEqual(report["game_files"]["present"], 212)
        self.assertEqual(report["game_files"]["required_total"], 212)
        self.assertEqual(report["game_files"]["missing"], [])
        self.assertEqual(report["game_files"]["missing_languages"], [])

    def test_unverified_serial_warns_on_stderr_and_still_converts(self):
        iso_path = self.work / "jp.iso"
        iso_path.write_bytes(
            build_iso(
                build_synthetic_standalone_files(
                    boot_name="SLPM_659.84",
                    version="1.00",
                    vmode="NTSC",
                    pal=False,
                )
            )
        )
        status, _, _, stderr = self._run_standalone(iso_path, "jp_out")
        self.assertEqual(status, 0)
        self.assertIn("warning:", stderr)
        self.assertIn("SLPM-65984", stderr)
        report = json.loads((self.work / "jp_out-report.json").read_text(encoding="utf-8"))
        self.assertFalse(report["disc"]["verified"])
        self.assertIn("SLPM-65984", report["disc"]["warning"])

    def test_cli_refuses_link_flag_without_game_folder(self):
        iso_path = self.work / "dummy.iso"
        iso_path.write_bytes(b"")
        err = io.StringIO()
        with contextlib.redirect_stderr(err), self.assertRaises(SystemExit) as ctx:
            convert.main(["--disc", str(iso_path), "--output", str(self.work / "out"), "--link"])
        self.assertNotEqual(ctx.exception.code, 0)
        self.assertIn("--link requires --game", err.getvalue())

    def test_validate_copied_scripts_rejects_duplicate_stems_and_missing_aaa(self):
        seg5 = b"\x01\x02\x03\x04\x05\x06\x07\x08"
        main_code = encode_op(1, arg_i8(0))
        streamed_code = encode_op(78)

        # Duplicate stem in SCRIPT.IMG rejected.
        out_dup = self.work / "dup_img"
        (out_dup / "data" / "script").mkdir(parents=True)
        (out_dup / "data" / "script" / "main.scm").write_bytes(
            build_main_scm(main_code, streamed=(("demo.scm", streamed_code),), seg5=seg5)
        )
        (out_dup / "data" / "script" / "script.img").write_bytes(
            archive([("demo.scm", streamed_code), ("DEMO.SCM", streamed_code)])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "duplicate streamed script"):
            convert._validate_copied_scripts(out_dup, game_source_dir=self.src_dir)

        # Missing aaa.scm when declared with 8-byte seg5 rejected.
        out_no_aaa = self.work / "no_aaa"
        (out_no_aaa / "data" / "script").mkdir(parents=True)
        (out_no_aaa / "data" / "script" / "main.scm").write_bytes(
            build_main_scm(main_code, streamed=(("aaa.scm", seg5), ("demo.scm", streamed_code)), seg5=seg5)
        )
        (out_no_aaa / "data" / "script" / "script.img").write_bytes(
            archive([("demo.scm", streamed_code)])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "aaa"):
            convert._validate_copied_scripts(out_no_aaa, game_source_dir=self.src_dir)


if __name__ == "__main__":
    unittest.main()
