#!/usr/bin/env python3
"""Unit tests for port/3ds/tools/input_script_validate.py and C++ parser drift checks."""

import contextlib
import importlib.util
import io
from pathlib import Path
import re
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
TOOLS_DIR = ROOT / "port" / "3ds" / "tools"
SOURCE_DIR = ROOT / "port" / "3ds" / "source"
VALIDATOR_PATH = TOOLS_DIR / "input_script_validate.py"

SPEC = importlib.util.spec_from_file_location("input_script_validate", VALIDATOR_PATH)
validator = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(validator)


def _extract_c_enum_int(text: str, name: str) -> int:
    match = re.search(rf"\b{re.escape(name)}\s*=\s*([0-9]+)\s*,", text)
    if not match:
        raise AssertionError(f"missing enum constant {name}")
    return int(match.group(1), 10)


def _extract_quoted_array(text: str, marker: str) -> list[str]:
    start = text.index(marker)
    brace_open = text.index("{", start)
    brace_close = text.index("};", brace_open)
    block = text[brace_open + 1:brace_close]
    return re.findall(r'"([^"]+)"', block)


class ParserDriftTests(unittest.TestCase):
    def setUp(self):
        self.header = (SOURCE_DIR / "input_script_3ds.h").read_text(encoding="utf-8")
        self.cpp = (SOURCE_DIR / "input_script_3ds.cpp").read_text(encoding="utf-8")
        self.fx_cpp = (SOURCE_DIR / "fx_fill_3ds.cpp").read_text(encoding="utf-8")

    def test_limits_match_header(self):
        self.assertEqual(validator.SCRIPT_MAX_TEXT, _extract_c_enum_int(self.header, "PORT3DS_SCRIPT_MAX_TEXT"))
        self.assertEqual(validator.SCRIPT_MAX_STEPS, _extract_c_enum_int(self.header, "PORT3DS_SCRIPT_MAX_STEPS"))
        self.assertEqual(validator.SCRIPT_MAX_LINE, _extract_c_enum_int(self.header, "PORT3DS_SCRIPT_MAX_LINE"))
        self.assertEqual(validator.SCRIPT_NAME_MAX, _extract_c_enum_int(self.header, "PORT3DS_SCRIPT_NAME_MAX"))
        self.assertEqual(validator.SCRIPT_LABEL_MAX, _extract_c_enum_int(self.header, "PORT3DS_SCRIPT_LABEL"))
        self.assertEqual(validator.SCRIPT_CUE_TEXT_MAX, _extract_c_enum_int(self.header, "PORT3DS_SCRIPT_CUE_TEXT"))
        self.assertEqual(validator.CUTSCENE_NAME_MAX, _extract_c_enum_int(self.header, "PORT3DS_CUTSCENE_NAME"))
        self.assertEqual(validator.CLOTHES_TEXTURE_MAX, _extract_c_enum_int(self.header, "PORT3DS_CLOTHES_TEXTURE"))
        self.assertEqual(validator.SAVE_SLOTS, _extract_c_enum_int(self.header, "PORT3DS_SAVE_SLOTS"))

    def test_commands_and_buttons_match_cpp_tables(self):
        start = self.cpp.index("const CommandName commandNames[] = {")
        end = self.cpp.index("};", start)
        cpp_commands = set(re.findall(r'\{"([^"]+)"\s*,', self.cpp[start:end]))
        self.assertEqual(validator.COMMANDS, cpp_commands)

        start = self.cpp.index("const ButtonName buttonNames[] = {")
        end = self.cpp.index("};", start)
        cpp_buttons = tuple(re.findall(r'\{"([^"]+)"\s*,', self.cpp[start:end]))
        self.assertEqual(validator.BUTTON_NAMES, cpp_buttons)

    def test_subcommand_tables_match_cpp(self):
        self.assertEqual(
            validator.PASS_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const passNames[")),
        )
        self.assertEqual(
            validator.VERTEX_PATH_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const vertexPathNames[")),
        )
        self.assertEqual(
            validator.VFX_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const vfxScriptNames[")),
        )
        self.assertEqual(
            validator.POST_FX_NAMES,
            set(_extract_quoted_array(self.cpp, "static const char *const postFxNames[]")),
        )
        self.assertEqual(
            validator.CLOSE_PLACE_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const closePlaceNames[")),
        )
        self.assertEqual(
            validator.PROBE_KIND_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const probeKindNames[")),
        )
        self.assertEqual(
            validator.CLOTHES_PART_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const clothesPartNames[")),
        )
        self.assertEqual(
            validator.TRAIN_KIND_NAMES,
            set(_extract_quoted_array(self.cpp, "const char *const trainKindNames[]")),
        )
        all_fx = set(_extract_quoted_array(self.fx_cpp, "const char *const PORT_FX_CLASS_NAMES["))
        self.assertEqual(validator.FX_CLASS_NAMES, all_fx - {"hud", "world", "unclassed"})

    def test_bottom_screen_modes_match_cpp(self):
        start = self.cpp.index("bool ParseBottomScreenArg(")
        end = self.cpp.index("bool ParseTopHudArg(", start)
        body = self.cpp[start:end]
        cpp_names = set(re.findall(r'strcasecmp\(field,\s*"([^"]+)"\)', body))
        self.assertEqual(validator.BOTTOM_SCREEN_NAMES, cpp_names)
        values = [int(v) for v in re.findall(r"\*value\s*=\s*(\d+);", body)]
        max_val = max(values)
        self.assertTrue(validator._parse_bottom_arg(str(max_val)))
        self.assertFalse(validator._parse_bottom_arg(str(max_val + 1)))


class TrackedScriptsTests(unittest.TestCase):
    def test_all_tracked_input_scripts_validate(self):
        scripts = sorted(TOOLS_DIR.glob("*.input"))
        self.assertTrue(scripts)
        failures = []
        for path in scripts:
            errors = validator.validate_script_text(path.read_text(encoding="utf-8"), require_exit=False)
            if errors:
                failures.append((path.name, errors))
        self.assertEqual(failures, [])


class HistoricalFailureModeTests(unittest.TestCase):
    def assertInvalid(self, text: str, needle: str, *, line: int | None = None, **kwargs):
        errors = validator.validate_script_text(text, **kwargs)
        self.assertTrue(errors, f"expected failure for {text!r}")
        joined = "\n".join(errors)
        if line is not None:
            self.assertIn(f"line {line}:", joined)
        self.assertIn(needle, joined)

    def test_unknown_command_car_492(self):
        self.assertInvalid("0 -\n100 car 492 100,200 90\n", "unknown command", line=2)

    def test_name_length_and_charset(self):
        self.assertInvalid("0 name longscript\n", "1..7", line=1)
        self.assertInvalid("0 name BadCase\n", "1..7", line=1)
        self.assertInvalid("0 name bad_chr\n", "1..7", line=1)
        self.assertEqual(validator.validate_script_text("0 name sevench\n"), [])

    def test_terminal_exit_requirement(self):
        self.assertInvalid("0 name ok\n100 A\n", "terminal exit", require_exit=True)
        self.assertInvalid("0 name ok\n100 restart new\n", "terminal exit", require_exit=True)
        self.assertFalse(validator.script_has_terminal_exit("0 name ok\n100 restart new\n"))
        for ending in ("quit", "closegame play 5"):
            self.assertEqual(validator.validate_script_text(f"0 name ok\n100 {ending}\n", require_exit=True), [])

    def test_size_and_step_limits_and_empty(self):
        self.assertInvalid("", "0 steps")
        self.assertInvalid("# only comment\n   \n", "0 steps")
        self.assertInvalid("0 -\n" + ("# " + "a" * 100 + "\n") * 200, "bytes", max_text=16383)
        too_many_custom = "".join(f"{i} -\n" for i in range(257))
        self.assertInvalid(too_many_custom, "maximum of 256 steps", max_steps=256)
        self.assertEqual(validator.validate_script_text("".join(f"{i} -\n" for i in range(256)), max_steps=256), [])
        too_many_default = "".join(f"{i} -\n" for i in range(validator.SCRIPT_MAX_STEPS + 1))
        self.assertInvalid(too_many_default, f"maximum of {validator.SCRIPT_MAX_STEPS} steps")
        self.assertInvalid("0 -\n10 A #" + "a" * 122 + "\n", "maximum line length", line=2)

    def test_timestamps_and_loadsave_position(self):
        self.assertInvalid("-5 A\n", "invalid timestamp", line=1)
        self.assertInvalid("100 A\n50 B\n", "strictly greater", line=2)
        self.assertInvalid("100 A\n100 B\n", "strictly greater", line=2)
        self.assertInvalid("0 -\n100 loadsave 1\n", "first step", line=2)
        self.assertInvalid("0 loadsave 0\n", "SLOT(1..8)", line=1)
        self.assertInvalid("0 loadsave 9\n", "SLOT(1..8)", line=1)

    def test_invalid_arguments_and_trailing_junk(self):
        bad_cases = [
            ("0 A+NOPE\n", "invalid button"),
            ("0 A+\n", "invalid button"),
            ("0 time 24:00\n", "invalid time"),
            ("0 time 12:60\n", "invalid time"),
            ("0 time 12:00:00\n", "invalid time"),
            ("0 bottom bogus\n", "bottom expects"),
            ("0 bottom 7\n", "bottom expects"),
            ("0 vfx bottom 7\n", "vfx bottom expects"),
            ("0 tophud bogus\n", "tophud expects"),
            ("0 old3ds 1\n", "unknown command"),
            ("0 vfx old3ds 1\n", "invalid vfx"),
            ("0 fxclass hud 0\n", "fxclass expects"),
            ("0 fxclass world 0\n", "fxclass expects"),
            ("0 fxclass unclassed 0\n", "fxclass expects"),
            ("0 place 1 2 3\n", "place expects"),
            ("0 vehicle 492 100 90\n", "vehicle expects"),
            ("0 vehicle 492 100,200 90 10 6\n", "vehicle expects"),
            ("0 train sedan 100,200 90\n", "train expects"),
            ("0 train freight 100,200 90 41\n", "train expects"),
            ("0 quit extra\n", "takes no arguments"),
            ("0 A 1 2 3 4 5\n", "unknown command"),
            ("0 @9999,0\n", "unknown command"),
            ("0 A @9999,0\n", "steering target"),
            ("0 A 200\n", "stick axis"),
            ("0 roadblock 10 20 10 20\n", "distinct"),
            ("0 greach 50 50\n", "START < END"),
            ("0 camtrack 0 0 0 1000\n", "non-zero"),
            ("0 camorbit 10 2 100 1000\n", "camorbit expects"),
            ("0 hud 1 all\n", "second argument"),
            ("0 rhythm 1 10 DPAD\n", "dpad"),
            ("0 shopmenu 0 2\n", "no extra arguments"),
            ("0 fpslimit 45\n", "20, 30, or 60"),
            ("0 wanted 4 2\n", "MAX"),
            ("0 probe unknown\n", "probe expects"),
            ("0\n", "timestamp and command"),
            ("0 -\x0010 A\n", "NUL byte"),
        ]
        for text, needle in bad_cases:
            with self.subTest(text=text):
                self.assertInvalid(text, needle)

    def test_valid_special_syntax(self):
        script = (
            "0 loadsave 3\n"
            "10 name valid-7\n"
            "20 vfx bottom old3ds\n"
            "21 vfx bottom shoulders\n"
            "22 vfx bottom shouldermap\n"
            "23 vfx bottom 6\n"
            "24 bottom shoulders\n"
            "25 bottom shouldermap\n"
            "26 bottom 6\n"
            "30 vfx tophud minimal\n"
            "40 vfx wide 2\n"
            "50 vehicle 492 100,200,15 90 20 2\n"
            "60 train passenger -100,200 180 30\n"
            "70 place 10 20 30 40\n"
            "80 time 07:59\n"
            "90 fxclass particle 1\n"
            "100 A+DUP @100,-200 10 20 30\n"
            "110 cue hold Press A now\n"
            "120 quit\n"
        )
        self.assertEqual(validator.validate_script_text(script, require_exit=True), [])
        self.assertEqual(validator.script_loadsave_slot(script), 3)
        self.assertTrue(validator.script_has_terminal_exit(script))

    def test_loadsave_slot_extraction(self):
        self.assertEqual(validator.script_loadsave_slot("# note\n\n0 loadsave 8\n10 quit\n"), 8)
        self.assertIsNone(validator.script_loadsave_slot("0 name run\n10 loadsave 1\n"))
        self.assertIsNone(validator.script_loadsave_slot("0 -\n10 quit\n"))

    def test_savegame_slots_extraction(self):
        script = "# 0 savegame 1\n0 savegame 4\n10 savegame 9\n20 SAVEGAME 2 # keep\n30 quit\n"
        self.assertEqual(validator.script_savegame_slots(script), {2, 4})
        self.assertEqual(validator.script_savegame_slots("0 -\n10 quit\n"), set())

    def test_cli_exit_codes(self):
        with tempfile.TemporaryDirectory() as tmp:
            good = Path(tmp) / "good.input"
            no_exit = Path(tmp) / "noexit.input"
            bad = Path(tmp) / "bad.input"
            good.write_text("0 name ok\n100 quit\n", encoding="utf-8")
            no_exit.write_text("0 name ok\n100 A\n", encoding="utf-8")
            bad.write_text("0 car 492 100,200 90\n", encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(validator.main(["--require-exit", str(good)]), 0)
                self.assertEqual(validator.main([str(no_exit)]), 0)
                self.assertEqual(validator.main(["--require-exit", str(no_exit)]), 1)
                self.assertEqual(validator.main([str(bad)]), 1)


if __name__ == "__main__":
    unittest.main()
