#!/usr/bin/env python3
"""Synthetic unit tests for PlayStation 2 GXT text conversion and port replacements."""

import contextlib
import io
import re
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tools" / "ps2-world"))

import disc
import texts

SECTOR = 2048


def _iso_record(name, sector, size, folder=False):
    length = 33 + len(name) + (len(name) + 1) % 2
    record = bytearray(length)
    record[0] = length
    struct.pack_into("<I", record, 2, sector)
    struct.pack_into("<I", record, 10, size)
    record[25] = 2 if folder else 0
    record[32] = len(name)
    record[33 : 33 + len(name)] = name
    return bytes(record)


def _build_synthetic_iso(files):
    """Build a minimal ISO 9660 image with one TEXT directory for CLI testing."""
    folders = {"": []}
    for path, content in sorted(files.items()):
        parts = path.split("/")
        for depth in range(1, len(parts)):
            parent = "/".join(parts[: depth - 1])
            folder = "/".join(parts[:depth])
            if folder not in folders:
                folders[folder] = []
                folders[parent].append((parts[depth - 1], folder, True))
        folders["/".join(parts[:-1])].append((parts[-1], content, False))

    sector = 17
    folder_sectors = {}
    for folder in folders:
        folder_sectors[folder] = sector
        sector += 1

    file_sectors = {}
    payloads = []
    for path, content in sorted(files.items()):
        file_sectors[path] = sector
        padded = content + bytes((-len(content)) % SECTOR)
        payloads.append(padded)
        sector += len(padded) // SECTOR

    image = bytearray(17 * SECTOR)
    volume = bytearray(SECTOR)
    volume[0] = 1
    volume[1:6] = b"CD001"
    root = _iso_record(b"\0", folder_sectors[""], SECTOR, True)
    volume[156 : 156 + len(root)] = root
    image[16 * SECTOR : 17 * SECTOR] = volume

    for folder, members in folders.items():
        directory = bytearray()
        directory.extend(_iso_record(b"\0", folder_sectors[folder], SECTOR, True))
        directory.extend(_iso_record(b"\1", folder_sectors[""], SECTOR, True))
        for name, item, is_folder in members:
            if is_folder:
                directory.extend(_iso_record(name.encode("ascii"), folder_sectors[item], SECTOR, True))
            else:
                full = f"{folder}/{name}" if folder else name
                directory.extend(_iso_record(f"{name};1".encode("ascii"), file_sectors[full], len(item)))
        directory.extend(bytes(SECTOR - len(directory)))
        image.extend(directory)

    for chunk in payloads:
        image.extend(chunk)
    return bytes(image)


class GxtBinaryFormatTests(unittest.TestCase):
    """Verify GXT v2 binary parsing, serialization, sorting, and EFIGS encoding."""

    def test_round_trip_multiple_tables_and_efigs_accents(self):
        # Use unsorted CRC keys on input to verify write_gxt sorts every TKEY table.
        samples = {
            "SUB2": {
                texts.gxt_hash("Z_KEY"): texts.encode_gxt_text("¿Listo para acción y señal? ¡Sí!"),
                texts.gxt_hash("A_KEY"): texts.encode_gxt_text("Größe: Prüfung über Straße"),
            },
            "MAIN": {
                texts.gxt_hash("KEY_FR"): texts.encode_gxt_text("Réglage déjà contrôlé à côté"),
                texts.gxt_hash("KEY_IT"): texts.encode_gxt_text("Qualità più città e perché"),
                texts.gxt_hash("KEY_EN"): b"Synthetic menu entry 100%",
            },
            "MISS1": {
                texts.gxt_hash("M_ONE"): b"~r~Alert~s~ ~1~ targets",
                texts.gxt_hash("M_TWO"): b"Zone ~a~ cleared",
            },
        }
        binary = texts.write_gxt(samples)

        # Verify header and TABL ordering place MAIN first on four-byte boundaries.
        self.assertEqual(binary[:4], texts.GXT_HEADER)
        self.assertEqual(binary[4:8], b"TABL")
        tabl_size = struct.unpack_from("<I", binary, 8)[0]
        self.assertEqual(tabl_size, 3 * 12)

        table_offsets = []
        for idx in range(3):
            raw_name, offset = struct.unpack_from("<8sI", binary, 12 + 12 * idx)
            name = raw_name.split(b"\0", 1)[0].decode("ascii")
            self.assertEqual(offset % 4, 0)
            table_offsets.append((name, offset))
        self.assertEqual([name for name, _ in table_offsets], ["MAIN", "SUB2", "MISS1"])

        # Verify every TKEY table stores CRC32 hashes in strictly ascending order.
        for name, offset in table_offsets:
            tkey_pos = offset if name == "MAIN" else offset + 8
            self.assertEqual(binary[tkey_pos : tkey_pos + 4], b"TKEY")
            tkey_size = struct.unpack_from("<I", binary, tkey_pos + 4)[0]
            hashes = [crc for _, crc in struct.iter_unpack("<II", binary[tkey_pos + 8 : tkey_pos + 8 + tkey_size])]
            self.assertEqual(hashes, sorted(hashes))
            self.assertEqual(len(hashes), len(set(hashes)))

        header, parsed = texts.read_gxt(binary)
        self.assertEqual(header, texts.GXT_HEADER)
        self.assertEqual(list(parsed.keys()), ["MAIN", "SUB2", "MISS1"])
        for table_name, expected in samples.items():
            self.assertEqual(parsed[table_name], expected)

        # Verify EFIGS accented bytes decode back without mojibake.
        self.assertEqual(
            texts.decode_gxt_text(parsed["MAIN"][texts.gxt_hash("KEY_FR")]),
            "Réglage déjà contrôlé à côté",
        )
        self.assertEqual(
            texts.decode_gxt_text(parsed["SUB2"][texts.gxt_hash("A_KEY")]),
            "Größe: Prüfung über Straße",
        )
        self.assertEqual(
            texts.decode_gxt_text(parsed["MAIN"][texts.gxt_hash("KEY_IT")]),
            "Qualità più città e perché",
        )
        self.assertEqual(
            texts.decode_gxt_text(parsed["SUB2"][texts.gxt_hash("Z_KEY")]),
            "¿Listo para acción y señal? ¡Sí!",
        )

    def test_encode_rejects_unsupported_characters(self):
        with self.assertRaises(texts.TextError):
            texts.encode_gxt_text("Euro € sign")
        with self.assertRaises(texts.TextError):
            texts.encode_gxt_text("Smart quote \u2019")

    def test_read_and_write_reject_invalid_structures(self):
        with self.assertRaises(texts.TextError):
            texts.read_gxt(b"BAD")
        with self.assertRaises(texts.TextError):
            texts.write_gxt({"SUB": {1: b"no main"}})
        with self.assertRaises(texts.TextError):
            texts.write_gxt({"MAIN": {1: b"has\0nul"}})

        # Truncated TABL header after 4-byte version header.
        with self.assertRaises(texts.TextError):
            texts.read_gxt(texts.GXT_HEADER + b"TABL")

        # Non-ASCII table name in TABL must raise TextError.
        bad_tabl_name = texts.GXT_HEADER + b"TABL" + struct.pack("<I8sI", 12, b"\xffBAD\0\0\0\0", 24)
        with self.assertRaises(texts.TextError):
            texts.read_gxt(bad_tabl_name)

        # Truncated TKEY header at table cursor must raise TextError.
        short_tkey = (
            texts.GXT_HEADER
            + b"TABL"
            + struct.pack("<I8sI", 12, b"MAIN\0\0\0\0", 24)
            + b"TKEY"
        )
        with self.assertRaises(texts.TextError):
            texts.read_gxt(short_tkey)

        # Non-ASCII secondary table header must raise TextError.
        bad_sub_hdr = (
            texts.GXT_HEADER
            + b"TABL"
            + struct.pack("<I", 24)
            + struct.pack("<8sI", b"MAIN\0\0\0\0", 36)
            + struct.pack("<8sI", b"SUB1\0\0\0\0", 52)
            + b"TKEY"
            + struct.pack("<I", 0)
            + b"TDAT"
            + struct.pack("<I", 0)
            + b"\x80SUB\0\0\0\0"
        )
        with self.assertRaises(texts.TextError):
            texts.read_gxt(bad_sub_hdr)

        # Duplicate TKEY hash in a table must raise TextError.
        dup_tkey = (
            texts.GXT_HEADER
            + b"TABL"
            + struct.pack("<I8sI", 12, b"MAIN\0\0\0\0", 24)
            + b"TKEY"
            + struct.pack("<I", 16)
            + struct.pack("<IIII", 0, 0x12345678, 0, 0x12345678)
            + b"TDAT"
            + struct.pack("<I", 3)
            + b"hi\0"
        )
        with self.assertRaisesRegex(texts.TextError, "duplicate TKEY"):
            texts.read_gxt(dup_tkey)

        # Duplicate TABL entry name must raise TextError.
        dup_tabl = (
            texts.GXT_HEADER
            + b"TABL"
            + struct.pack("<I", 24)
            + struct.pack("<8sI", b"MAIN\0\0\0\0", 36)
            + struct.pack("<8sI", b"MAIN\0\0\0\0", 36)
            + b"TKEY"
            + struct.pack("<I", 0)
            + b"TDAT"
            + struct.pack("<I", 0)
        )
        with self.assertRaisesRegex(texts.TextError, "duplicate TABL"):
            texts.read_gxt(dup_tabl)

        # Table offset overlapping TABL (< tabl_end) must raise TextError.
        overlap_tabl = (
            texts.GXT_HEADER
            + b"TABL"
            + struct.pack("<I8sI", 12, b"MAIN\0\0\0\0", 4)
            + b"TKEY"
            + struct.pack("<I", 0)
            + b"TDAT"
            + struct.pack("<I", 0)
        )
        with self.assertRaisesRegex(texts.TextError, "overlaps TABL"):
            texts.read_gxt(overlap_tabl)

        # Empty or 8-char (> 7) table names in TABL must raise TextError.
        for bad_raw in (b"\0" * 8, b"ABCDEFGH"):
            bad_name_gxt = (
                texts.GXT_HEADER
                + b"TABL"
                + struct.pack("<I8sI", 12, bad_raw, 24)
                + b"TKEY"
                + struct.pack("<I", 0)
                + b"TDAT"
                + struct.pack("<I", 0)
            )
            with self.assertRaisesRegex(texts.TextError, "invalid table name"):
                texts.read_gxt(bad_name_gxt)

        # Non-ASCII table name in write_gxt raises TextError instead of UnicodeEncodeError.
        with self.assertRaisesRegex(texts.TextError, "non-ASCII"):
            texts.write_gxt({"MAIN": {}, "CAFÉ": {}})

        # Exceeding 32767 entries in one table raises TextError.
        too_many = {i: b"x" for i in range(texts.MAX_TABLE_ENTRIES + 1)}
        with self.assertRaisesRegex(texts.TextError, "32767"):
            texts.write_gxt({"MAIN": too_many})

        # Embedded NUL in table name rejected in write_gxt.
        with self.assertRaisesRegex(texts.TextError, "invalid GXT table name"):
            texts.write_gxt({"MAIN": {}, "A\0B": {}})

        # Exceeding MAX_TABLES or MAX_TABLE_ENTRIES rejected in read_gxt.
        too_many_tables = texts.GXT_HEADER + b"TABL" + struct.pack("<I", (texts.MAX_TABLES + 1) * 12)
        with self.assertRaisesRegex(texts.TextError, str(texts.MAX_TABLES)):
            texts.read_gxt(too_many_tables)
        too_many_tkey = (
            texts.GXT_HEADER
            + b"TABL"
            + struct.pack("<I8sI", 12, b"MAIN\0\0\0\0", 24)
            + b"TKEY"
            + struct.pack("<I", (texts.MAX_TABLE_ENTRIES + 1) * 8)
        )
        with self.assertRaisesRegex(texts.TextError, str(texts.MAX_TABLE_ENTRIES)):
            texts.read_gxt(too_many_tkey)


class ButtonTokenRemapTests(unittest.TestCase):
    """Verify PlayStation 2 button token remapping rules and token validation."""

    def test_fallback_remaps_all_ps2_button_codes(self):
        raw = b"Buttons: ~x~ ~X~ ~o~ ~O~ ~t~ ~T~ ~q~ ~Q~ ~u~ ~U~ ~d~ ~D~ ~<~ ~>~ ~k~ ~K~ ~m~ ~M~ ~A~ ~j~ ~J~ ~v~ ~V~ ~c~ ~C~"
        converted, replacements = texts.remap_ps2_tokens("MAIN", 0x12345678, raw)
        self.assertEqual(len(replacements), 25)
        self.assertEqual(texts.find_ps2_button_tokens(converted), [])
        actions = texts.find_action_tokens(converted)
        self.assertEqual(len(actions), 25)
        for action in actions:
            self.assertIn(action, texts.VALID_CONTROLLER_ACTIONS)

    def test_key_specific_multi_token_overrides(self):
        # Verify synthetic strings keyed by known multi-button override hashes.
        raw_boat = b"Throttle ~X~ and turn with ~J~."
        converted, replacements = texts.remap_ps2_tokens("BOAT", 0x9A845154, raw_boat)
        self.assertEqual(
            converted,
            b"Throttle ~k~~VEHICLE_ACCELERATE~ and turn with ~k~~VEHICLE_HANDBRAKE~.",
        )
        self.assertEqual(replacements, [("~X~", "VEHICLE_ACCELERATE"), ("~J~", "VEHICLE_HANDBRAKE")])

        # Verify back-to-back directional tokens map to group and dialogue actions.
        raw_dir = b"~u~~d~~<~~>~ Move"
        converted_dir, _ = texts.remap_ps2_tokens("MAIN", 0xD5BD2E16, raw_dir)
        self.assertEqual(
            converted_dir,
            b"~k~~GROUP_CONTROL_FWD~~k~~GROUP_CONTROL_BWD~~k~~CONVERSATION_NO~~k~~CONVERSATION_YES~ Move",
        )

        # Verify multi-button strings map by symbol even when languages swap order.
        raw_swap = b"~x~ First ~o~ Second ~t~ Third ~q~ Fourth ~V~ Fifth"
        converted_swap, _ = texts.remap_ps2_tokens("MAIN", 0x0FD77604, raw_swap)
        self.assertEqual(
            texts.find_action_tokens(converted_swap),
            [
                "PED_SPRINT",
                "PED_FIREWEAPON",
                "VEHICLE_ENTER_EXIT",
                "PED_JUMPING",
                "PED_CYCLE_WEAPON_RIGHT",
            ],
        )

    def test_preserves_placeholders_colors_and_adjacent_tokens(self):
        # Lowercase ~a~ is a string placeholder; uppercase ~A~ is L3.
        raw = b"~z~~r~Zone ~a~ score ~1~~n~Press ~A~~s~ or ~K~~w~ now"
        converted, replacements = texts.remap_ps2_tokens("MAIN", 0xAABBCCDD, raw)
        self.assertEqual(
            converted,
            b"~z~~r~Zone ~a~ score ~1~~n~Press ~k~~VEHICLE_HORN~~s~ or ~k~~PED_ANSWER_PHONE~~w~ now",
        )
        self.assertEqual(replacements, [("~A~", "VEHICLE_HORN"), ("~K~", "PED_ANSWER_PHONE")])
        self.assertEqual(texts.find_ps2_button_tokens(converted), [])

    def test_remapping_is_idempotent(self):
        raw = b"Hold ~M~ or ~V~ and tap ~K~ or ~o~."
        once, rep_once = texts.remap_ps2_tokens("MAIN", 0x7410FDEA, raw)
        twice, rep_twice = texts.remap_ps2_tokens("MAIN", 0x7410FDEA, once)
        self.assertEqual(len(rep_once), 4)
        self.assertEqual(once, twice)
        self.assertEqual(rep_twice, [])
        self.assertEqual(texts.find_ps2_button_tokens(twice), [])

    def test_uppercase_k_before_valid_action_is_normalized_to_lowercase(self):
        raw = b"Press ~K~~PED_SPRINT~ now."
        self.assertEqual(texts.find_ps2_button_tokens(raw), ["~K~"])
        converted, replacements = texts.remap_ps2_tokens("MAIN", 0x12345678, raw)
        self.assertEqual(converted, b"Press ~k~~PED_SPRINT~ now.")
        self.assertEqual(replacements, [("~K~", "PED_SPRINT")])
        self.assertEqual(texts.find_ps2_button_tokens(converted), [])
        again, rep_again = texts.remap_ps2_tokens("MAIN", 0x12345678, converted)
        self.assertEqual(again, converted)
        self.assertEqual(rep_again, [])

    def test_unknown_action_after_k_is_flagged_as_leftover_not_corrupted(self):
        for prefix in (b"~k~", b"~K~"):
            raw = b"Press " + prefix + b"~NOT_A_REAL_ACTION~ now."
            converted, replacements = texts.remap_ps2_tokens("MAIN", 0x12345678, raw)
            # Must not turn ~k~ into ~k~~PED_ANSWER_PHONE~ before the unrecognized action.
            self.assertEqual(converted, raw)
            self.assertEqual(replacements, [])
            leftovers = texts.find_ps2_button_tokens(converted)
            self.assertEqual(leftovers, [prefix.decode("ascii") + "~NOT_A_REAL_ACTION~"])

        src_gxt = texts.write_gxt({"MAIN": {texts.gxt_hash("BADACT"): b"Use ~k~~UNKNOWN_ACT~"}})
        _, stats = texts.convert_gxt(src_gxt, "AMERICAN")
        self.assertEqual(len(stats["leftover_ps2_tokens"]), 1)
        self.assertEqual(stats["leftover_ps2_tokens"][0][2], ["~k~~UNKNOWN_ACT~"])

        # Lowercase and hyphenated unknown actions after ~k~ are preserved and flagged verbatim.
        for bad_seq in (b"~k~~bad_act~", b"~k~~FOO-BAR~"):
            raw = b"Use " + bad_seq + b" now."
            converted, replacements = texts.remap_ps2_tokens("MAIN", 0x12345678, raw)
            self.assertEqual(converted, raw)
            self.assertEqual(replacements, [])
            self.assertEqual(texts.find_ps2_button_tokens(raw), [bad_seq.decode("ascii")])

        # Single-character tokens immediately after ~K~ are treated as separate adjacent tokens.
        for adj, expected_bytes, expected_reps, expected_leftovers in (
            (b"~K~~X~", b"~k~~PED_ANSWER_PHONE~~k~~PED_SPRINT~", [("~K~", "PED_ANSWER_PHONE"), ("~X~", "PED_SPRINT")], ["~K~", "~X~"]),
            (b"~K~~1~", b"~k~~PED_ANSWER_PHONE~~1~", [("~K~", "PED_ANSWER_PHONE")], ["~K~"]),
            (b"~K~~A~", b"~k~~PED_ANSWER_PHONE~~k~~VEHICLE_HORN~", [("~K~", "PED_ANSWER_PHONE"), ("~A~", "VEHICLE_HORN")], ["~K~", "~A~"]),
        ):
            self.assertEqual(texts.find_ps2_button_tokens(adj), expected_leftovers)
            self.assertEqual(texts.find_action_tokens(adj), [])
            converted, replacements = texts.remap_ps2_tokens("MAIN", 0x12345678, adj)
            self.assertEqual(converted, expected_bytes)
            self.assertEqual(replacements, expected_reps)

    def test_all_configured_actions_match_engine_controller_config(self):
        # Validate every configured action name against the engine action set.
        for action in texts.DEFAULT_BUTTON_ACTIONS.values():
            self.assertIn(action, texts.VALID_CONTROLLER_ACTIONS)
        for overrides in texts.ENTRY_BUTTON_OVERRIDES.values():
            for btn, action in overrides.items():
                self.assertIn(btn, texts.DEFAULT_BUTTON_ACTIONS)
                self.assertIn(action, texts.VALID_CONTROLLER_ACTIONS)

        # Cross-check the engine action set directly against ControllerConfig.cpp when present.
        controller_cpp = ROOT / "src" / "Game" / "Core" / "ControllerConfig.cpp"
        if controller_cpp.is_file():
            source = controller_cpp.read_text(encoding="utf-8", errors="replace")
            start = source.index("InitialiseControllerActionNameArray")
            end = source.index("StoreMouseButtonState", start)
            registered = set(re.findall(r'AsciiToGxtChar\("([^"]+)"', source[start:end]))
            self.assertEqual(texts.VALID_CONTROLLER_ACTIONS, registered)


class PortTextInjectionTests(unittest.TestCase):
    """Verify port-owned missing key table and non-destructive injection."""

    def test_port_texts_cover_all_five_languages_and_encode_cleanly(self):
        self.assertGreaterEqual(len(texts.PORT_TEXTS), 139)
        hashes = set()
        for key_name, translations in texts.PORT_TEXTS.items():
            self.assertEqual(len(translations), len(texts.LANGUAGES), key_name)
            key_crc = texts.gxt_hash(key_name)
            self.assertNotIn(key_crc, hashes, f"CRC collision on {key_name}")
            hashes.add(key_crc)

        for language in texts.LANGUAGES:
            encoded_map = texts.port_texts_for_language(language)
            self.assertEqual(len(encoded_map), len(texts.PORT_TEXTS))
            for key_name, (_, raw_bytes) in encoded_map.items():
                self.assertEqual(texts.find_ps2_button_tokens(raw_bytes), [], f"{language}:{key_name}")
                if key_name in ("FEC_NMN", "FEC_FNC", "FEC_JBO"):
                    self.assertIn(b"~1~", raw_bytes, f"{language}:{key_name} missing ~1~")

    def test_injection_preserves_existing_disc_keys(self):
        existing_hash = texts.gxt_hash("FET_OPT")
        custom_existing = b"Existing Disc Label"
        source = texts.write_gxt({
            "MAIN": {
                existing_hash: custom_existing,
                texts.gxt_hash("PROMPT1"): b"Tap ~x~ and ~A~ near ~a~.",
            }
        })

        converted, stats = texts.convert_gxt(source, "FRENCH")
        self.assertEqual(stats["leftover_ps2_tokens"], [])
        self.assertEqual(stats["remapped_count"], 1)
        self.assertIn("FET_OPT", stats["preserved_existing_keys"])
        self.assertNotIn("FET_OPT", stats["injected_keys"])
        self.assertEqual(stats["injected_count"], len(texts.PORT_TEXTS) - 1)

        _, parsed = texts.read_gxt(converted)
        self.assertEqual(parsed["MAIN"][existing_hash], custom_existing)
        self.assertEqual(
            parsed["MAIN"][texts.gxt_hash("PROMPT1")],
            b"Tap ~k~~PED_SPRINT~ and ~k~~VEHICLE_HORN~ near ~a~.",
        )
        self.assertEqual(
            parsed["MAIN"][texts.gxt_hash("FET_PAU")],
            texts.encode_gxt_text(texts.PORT_TEXTS["FET_PAU"][1]),
        )

        # Running conversion a second time is a no-op with zero leftover codes.
        converted_again, stats_again = texts.convert_gxt(converted, "FRENCH")
        self.assertEqual(stats_again["remapped_count"], 0)
        self.assertEqual(stats_again["injected_count"], 0)
        self.assertEqual(stats_again["leftover_ps2_tokens"], [])
        self.assertEqual(converted, converted_again)

    def test_convert_disc_texts_and_cli_across_multiple_languages(self):
        sample_gxt = texts.write_gxt({
            "MAIN": {
                texts.gxt_hash("H1"): b"~t~ Exit and ~x~ Go",
            },
            "BOAT": {
                0x9A845154: b"Throttle ~X~ turn ~J~",
            },
        })
        iso_bytes = _build_synthetic_iso({
            "TEXT/AMERICAN.GXT": sample_gxt,
            "TEXT/FRENCH.GXT": sample_gxt,
            "TEXT/GERMAN.GXT": sample_gxt,
            "TEXT/ITALIAN.GXT": sample_gxt,
            "TEXT/SPANISH.GXT": sample_gxt,
        })

        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            iso_path = tmp_path / "synthetic.iso"
            out_dir = tmp_path / "out"
            report_path = tmp_path / "report.txt"
            iso_path.write_bytes(iso_bytes)

            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                exit_code = texts.main(
                    ["--disc", str(iso_path), "--output", str(out_dir), "--report", str(report_path)]
                )
            self.assertEqual(exit_code, 0)
            self.assertIn("0 leftover PS2 codes", buf.getvalue())

            for language in texts.LANGUAGES:
                gxt_path = out_dir / "text" / f"{language.lower()}.gxt"
                self.assertTrue(gxt_path.is_file(), f"missing {gxt_path}")
                _, parsed = texts.read_gxt(gxt_path.read_bytes())
                self.assertEqual(
                    parsed["BOAT"][0x9A845154],
                    b"Throttle ~k~~VEHICLE_ACCELERATE~ turn ~k~~VEHICLE_HANDBRAKE~",
                )
                for key_name in texts.PORT_TEXTS:
                    self.assertIn(texts.gxt_hash(key_name), parsed["MAIN"])

            report = report_path.read_text(encoding="utf-8")
            self.assertIn("Leftover PS2 tokens: 0", report)
            self.assertIn("BOAT:9A845154", report)
            for language in texts.LANGUAGES:
                self.assertIn(f"=== {language}.GXT ===", report)

    def test_convert_disc_texts_handles_single_language_disc(self):
        sample_gxt = texts.write_gxt({
            "MAIN": {
                texts.gxt_hash("SINGLE"): b"Press ~o~ or ~K~ to fire.",
            }
        })
        iso_bytes = _build_synthetic_iso({"TEXT/AMERICAN.GXT": sample_gxt})

        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            iso_path = tmp_path / "usa.iso"
            out_dir = tmp_path / "out"
            iso_path.write_bytes(iso_bytes)

            image = disc.DiscImage(iso_path)
            try:
                self.assertEqual(texts.disc_languages(image), ["AMERICAN"])
                results = texts.convert_disc_texts(image, out_dir)
            finally:
                image.close()

            self.assertEqual(list(results.keys()), ["AMERICAN"])
            self.assertTrue((out_dir / "text" / "american.gxt").is_file())
            self.assertFalse((out_dir / "text" / "french.gxt").exists())
            self.assertEqual(results["AMERICAN"]["leftover_ps2_tokens"], [])
            self.assertEqual(results["AMERICAN"]["injected_count"], len(texts.PORT_TEXTS))

    def test_cli_returns_2_on_error_and_1_on_leftover_tokens(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                status = texts.main(
                    ["--disc", str(tmp_path / "missing.iso"), "--output", str(tmp_path / "out")]
                )
            self.assertEqual(status, 2)
            self.assertIn("texts:", err.getvalue())

            bad_iso = tmp_path / "bad.iso"
            bad_iso.write_bytes(_build_synthetic_iso({"TEXT/AMERICAN.GXT": b"CORRUPT"}))
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                status = texts.main(["--disc", str(bad_iso), "--output", str(tmp_path / "out2")])
            self.assertEqual(status, 2)
            self.assertIn("texts:", err.getvalue())

            # Return 1 when any converted language reports leftover PS2 tokens.
            good_gxt = texts.write_gxt({"MAIN": {texts.gxt_hash("OK"): b"Hello"}})
            good_iso = tmp_path / "good.iso"
            good_iso.write_bytes(_build_synthetic_iso({"TEXT/AMERICAN.GXT": good_gxt}))
            fake_results = {
                "AMERICAN": {
                    "tables": 1,
                    "entries": 1,
                    "remapped_count": 0,
                    "token_replacements": 0,
                    "leftover_ps2_tokens": [("MAIN", "00000001", ["~x~"])],
                    "injected_count": 0,
                    "injected_keys": [],
                    "remapped_entries": [],
                }
            }
            orig_convert = texts.convert_disc_texts
            texts.convert_disc_texts = lambda image, out_dir: fake_results
            try:
                with contextlib.redirect_stdout(io.StringIO()):
                    status = texts.main(["--disc", str(good_iso), "--output", str(tmp_path / "out3")])
            finally:
                texts.convert_disc_texts = orig_convert
            self.assertEqual(status, 1)


if __name__ == "__main__":
    unittest.main()
