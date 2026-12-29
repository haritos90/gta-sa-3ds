#!/usr/bin/env python3

import contextlib
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tools" / "ps2-world"))

import scripts

USA_ISO = ROOT / "ps2" / "Grand Theft Auto - San Andreas (USA) (v3.00).iso"
EUR_ISO = (
    ROOT
    / "ps2"
    / "Grand Theft Auto - San Andreas (Europe, Australia) (En,Fr,De,Es,It) (v2.01).iso"
)


def encode_op(opcode, *args, negated=False):
    word = opcode | (0x8000 if negated else 0)
    return struct.pack("<H", word) + b"".join(args)


def arg_i32(value):
    return struct.pack("<Bi", 1, value)


def arg_global(offset):
    return struct.pack("<BH", 2, offset)


def arg_local(index):
    return struct.pack("<BH", 3, index)


def arg_i8(value):
    return struct.pack("<Bb", 4, value)


def arg_i16(value):
    return struct.pack("<Bh", 5, value)


def arg_f32(value):
    return struct.pack("<Bf", 6, value)


def arg_array(arg_type, base, index, size=4, flags=0):
    return struct.pack("<BHHBB", arg_type, base, index, size, flags)


def arg_label8(text):
    raw = text.encode("latin1")[:8].ljust(8, b"\0")
    return struct.pack("<B", 9) + raw


def arg_var_label(arg_type, slot):
    return struct.pack("<BH", arg_type, slot)


def arg_long_label(text):
    raw = text.encode("latin1")
    return struct.pack("<BB", 14, len(raw)) + raw


def arg_label16(text):
    raw = text.encode("latin1")[:16].ljust(16, b"\0")
    return struct.pack("<B", 15) + raw


def arg_end():
    return b"\x00"


def build_main_scm(
    main_code,
    missions=(),
    streamed=(),
    objects=(),
    globals_payload=b"\x00" * 16,
    mission_locals=32,
    largest_mission_override=None,
    seg5=b"\x08\xab\x00\x00\x38\x02\x00\x00",
):
    """Build a synthetic MAIN.SCM with all six header segments and exact offsets."""
    seg0_end = 8 + len(globals_payload)
    seg0 = struct.pack("<HBiB", 2, 1, seg0_end, ord("s")) + globals_payload

    obj_body = struct.pack("<I", len(objects)) + b"".join(
        name.encode("latin1")[:24].ljust(24, b"\0") for name in objects
    )
    seg1_end = seg0_end + 8 + len(obj_body)
    seg1 = struct.pack("<HBiB", 2, 1, seg1_end, 0) + obj_body

    seg2_size = 8 + 16 + 4 * len(missions)
    seg2_end = seg1_end + seg2_size

    streamed_body = struct.pack(
        "<II",
        max((len(blob) for _, blob in streamed), default=0),
        len(streamed),
    )
    for name, blob in streamed:
        stem = name.rsplit(".", 1)[0].encode("latin1")[:20].ljust(20, b"\0")
        streamed_body += stem + struct.pack("<II", 0, len(blob))
    seg3_end = seg2_end + 8 + len(streamed_body)
    seg3 = struct.pack("<HBiB", 2, 1, seg3_end, 2) + streamed_body

    seg4_body = b"\x00\x00\x00\x00"
    seg4_end = seg3_end + 8 + len(seg4_body)
    seg4 = struct.pack("<HBiB", 2, 1, seg4_end, 3) + seg4_body

    seg5_end = seg4_end + 8 + len(seg5)
    seg5_chunk = struct.pack("<HBiB", 2, 1, seg5_end, 4) + seg5

    main_size = seg5_end + len(main_code)
    mission_offsets = []
    cursor = main_size
    for mission in missions:
        mission_offsets.append(cursor)
        cursor += len(mission)

    largest_mission = (
        largest_mission_override
        if largest_mission_override is not None
        else max((len(mission) for mission in missions), default=0)
    )
    seg2_body = struct.pack(
        "<IIHHI",
        main_size,
        largest_mission,
        len(missions),
        0,
        mission_locals,
    )
    if mission_offsets:
        seg2_body += struct.pack(f"<{len(mission_offsets)}I", *mission_offsets)
    seg2 = struct.pack("<HBiB", 2, 1, seg2_end, 1) + seg2_body

    return seg0 + seg1 + seg2 + seg3 + seg4 + seg5_chunk + main_code + b"".join(missions)


class Ps2ScriptsSyntheticTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.engine = scripts.load_engine_spec()

    def test_commands_enum_stops_at_closing_brace(self):
        # Verify the real commands.h enum stops cleanly at COMMAND_IS_JAPANESE_VERSION.
        self.assertEqual(self.engine.names["COMMAND_NOP"], 0)
        self.assertEqual(self.engine.names["COMMAND_IS_JAPANESE_VERSION"], 2637)
        self.assertEqual(max(self.engine.names.values()), 2637)
        self.assertNotIn("COMMAND_NOT_FLAG", self.engine.names)
        self.assertNotIn("COMMAND_ID_MASK", self.engine.names)
        self.assertNotIn("COMMAND_DO_DEBUG_STUFF", self.engine.names)
        self.assertNotIn(2638, self.engine.implemented)
        self.assertNotIn(2639, self.engine.implemented)

        # Synthetic header with #define COMMAND_* macros after the closing brace.
        synthetic_header = """
        // header comment mentioning COMMAND_FAKE_IN_COMMENT
        enum {
          COMMAND_FIRST,
          COMMAND_SECOND,
          COMMAND_JUMPED = 10,
          COMMAND_AFTER_JUMP,
        };
        #define COMMAND_NOT_FLAG 0x8000
        #define COMMAND_ID_MASK 0x7fff
        #define COMMAND_DO_DEBUG_STUFF 2638
        """
        parsed = scripts.parse_commands_enum(synthetic_header)
        self.assertEqual(
            parsed,
            {
                "COMMAND_FIRST": 0,
                "COMMAND_SECOND": 1,
                "COMMAND_JUMPED": 10,
                "COMMAND_AFTER_JUMP": 11,
            },
        )

    def test_script_limits_and_xbox_version_false(self):
        self.assertEqual(self.engine.limits["SIZE_MAIN_SCRIPT"], 200000)
        self.assertEqual(self.engine.limits["SIZE_MISSION_SCRIPT"], 69000)
        self.assertEqual(self.engine.limits["NUM_MULTI_SCRIPTS"], 200)
        self.assertEqual(self.engine.limits["NUM_MISSION_LOCAL_VARIABLES"], 1024)
        self.assertEqual(self.engine.limits["NUM_USED_OBJECTS"], 395)
        self.assertTrue(self.engine.xbox_version_is_false)

    def test_synthetic_all_arg_types_varargs_and_dead_xbox_guards(self):
        n = self.engine.names

        # Exercise all 19 non-end argument types, varargs, debug string, and DECLARE_MISSION_FLAG.
        main_code = b"".join(
            [
                encode_op(n["COMMAND_DECLARE_MISSION_FLAG"], arg_global(0x0010)),
                encode_op(n["COMMAND_SET_VAR_INT"], arg_global(0x0020), arg_i32(123456)),
                encode_op(n["COMMAND_SET_LVAR_INT"], arg_local(1), arg_i8(7)),
                encode_op(n["COMMAND_SET_LVAR_INT"], arg_local(2), arg_i16(-320)),
                encode_op(n["COMMAND_SET_VAR_FLOAT"], arg_global(0x0024), arg_f32(1.5)),
                encode_op(n["COMMAND_SET_VAR_INT"], arg_array(7, 0x0040, 1), arg_array(8, 2, 1)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_label8("MAIN")),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_var_label(10, 0x0060)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_var_label(11, 4)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_array(12, 0x0070, 0)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_array(13, 6, 0)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_long_label("LONGTEXT")),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_label16("SIXTEEN_BYTES")),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_var_label(16, 0x0080)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_var_label(17, 8)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_array(18, 0x0090, 0)),
                encode_op(n["COMMAND_SCRIPT_NAME"], arg_array(19, 10, 0)),
                encode_op(n["COMMAND_SAVE_STRING_TO_DEBUG_FILE"], b"debug".ljust(128, b"\0")),
                encode_op(
                    n["COMMAND_START_NEW_SCRIPT"],
                    arg_i32(100),
                    arg_i8(1),
                    arg_local(3),
                    arg_end(),
                ),
                encode_op(
                    n["COMMAND_START_NEW_STREAMED_SCRIPT"],
                    arg_i8(0),
                    arg_end(),
                ),
                encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"]),
            ]
        )

        # Mission 0: dead 2638 behind IS_XBOX_VERSION -> GOTO_IF_FALSE -> AND_OR 0, plus dead 2639.
        part_prefix = encode_op(n["COMMAND_AND_OR"], arg_i8(0))
        xbox_ins = encode_op(n["COMMAND_IS_XBOX_VERSION"])
        dead_block_1 = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(0))
            + encode_op(2638)
            + encode_op(n["COMMAND_WAIT"], arg_i8(0))
        )
        target_1_rel = len(part_prefix) + len(xbox_ins) + 7 + len(dead_block_1)
        goto_1 = encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-target_1_rel))

        mid = encode_op(n["COMMAND_AND_OR"], arg_i8(0))
        dead_block_2 = encode_op(2639)
        target_2_rel = target_1_rel + len(mid) + len(xbox_ins) + 7 + len(dead_block_2)
        goto_2 = encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-target_2_rel))
        tail = encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])

        mission_0 = part_prefix + xbox_ins + goto_1 + dead_block_1 + mid + xbox_ins + goto_2 + dead_block_2 + tail

        streamed_0 = encode_op(n["COMMAND_WAIT"], arg_i8(0)) + encode_op(
            n["COMMAND_TERMINATE_THIS_SCRIPT"]
        )
        seg5 = b"\x08\xab\x00\x00\x38\x02\x00\x00"
        streamed_entries = [
            ("aaa.scm", seg5.ljust(2048, b"\0")),
            ("dummy.scm", streamed_0.ljust(2048, b"\0")),
        ]
        main_scm = build_main_scm(
            main_code,
            missions=[mission_0],
            streamed=[("aaa", seg5), ("dummy", streamed_0)],
            objects=["OBJ_ONE", "OBJ_TWO"],
            seg5=seg5,
        )

        summary = scripts.verify_scripts(main_scm, streamed_entries, engine=self.engine)
        self.assertEqual(summary["main_parts"], 2)
        self.assertEqual(summary["streamed_scripts"], 1)
        self.assertEqual(len(summary["dead_xbox_guards"]), 2)
        self.assertEqual([g.opcode for g in summary["dead_xbox_guards"]], [2638, 2639])

    def test_negative_truncated_and_unknown_operands(self):
        n = self.engine.names

        # Truncated fixed operand (WAIT expects 1 arg, missing payload byte).
        truncated_fixed = struct.pack("<HB", n["COMMAND_WAIT"], 1) + b"\x01\x02"
        with self.assertRaisesRegex(scripts.ScriptError, "truncated operand"):
            scripts.disassemble_slice(truncated_fixed, 0, len(truncated_fixed), self.engine)

        # Truncated long text label (type 14 declares 10 bytes, only 3 follow).
        truncated_long = struct.pack("<HBB", n["COMMAND_SCRIPT_NAME"], 14, 10) + b"abc"
        with self.assertRaisesRegex(scripts.ScriptError, "truncated long text label"):
            scripts.disassemble_slice(truncated_long, 0, len(truncated_long), self.engine)

        # Unknown argument type 0x14.
        bad_arg_type = struct.pack("<HB", n["COMMAND_WAIT"], 0x14) + b"\x00\x00"
        with self.assertRaisesRegex(scripts.ScriptError, "unknown argument type"):
            scripts.disassemble_slice(bad_arg_type, 0, len(bad_arg_type), self.engine)

        # Unexpected ARGLIST_END (0) in a fixed-argument command slot.
        premature_end = struct.pack("<HB", n["COMMAND_WAIT"], 0)
        with self.assertRaisesRegex(scripts.ScriptError, "unexpected ARGLIST_END"):
            scripts.disassemble_slice(premature_end, 0, len(premature_end), self.engine)

        # Vararg command missing terminating ARGLIST_END (0).
        missing_var_end = encode_op(n["COMMAND_START_NEW_SCRIPT"], arg_i32(10), arg_i8(1))
        with self.assertRaisesRegex(scripts.ScriptError, "truncated operand"):
            scripts.disassemble_slice(missing_var_end, 0, len(missing_var_end), self.engine)

    def test_negative_trailing_garbage(self):
        n = self.engine.names

        # Single non-zero trailing byte after a valid instruction.
        tail_one = encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"]) + b"\x7f"
        with self.assertRaisesRegex(scripts.ScriptError, "non-zero trailing bytes"):
            scripts.disassemble_slice(tail_one, 0, len(tail_one), self.engine)

        # Zero word followed by non-zero trailing byte must also fail.
        tail_after_zero = encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"]) + b"\x00\x00\x01"
        with self.assertRaisesRegex(scripts.ScriptError, "non-zero trailing bytes"):
            scripts.disassemble_slice(tail_after_zero, 0, len(tail_after_zero), self.engine)

        # Negated NOP (0x8000) followed by zeros must decode as an instruction, not zero padding.
        negated_nop_tail = struct.pack("<H", 0x8000) + b"\x00\x00"
        decoded = scripts.disassemble_slice(negated_nop_tail, 0, len(negated_nop_tail), self.engine)
        self.assertEqual(len(decoded), 1)
        self.assertEqual((decoded[0].opcode, decoded[0].negated), (0, 1))

    def test_negative_unguarded_or_unknown_opcodes(self):
        n = self.engine.names

        # Unguarded 2638 and 2639 must fail coverage verification.
        for dead_op in (2638, 2639):
            code = encode_op(dead_op) + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
            main_scm = build_main_scm(code)
            with self.assertRaisesRegex(scripts.ScriptError, "unguarded unimplemented opcode"):
                scripts.verify_scripts(main_scm, [], engine=self.engine)

        # Completely unknown opcode 2640 must fail disassembly.
        unknown = encode_op(2640)
        with self.assertRaisesRegex(scripts.ScriptError, "unimplemented or unknown opcode"):
            scripts.disassemble_slice(unknown, 0, len(unknown), self.engine)

        # Negated NOT IS_XBOX_VERSION guard must be rejected.
        negated_guard = (
            encode_op(n["COMMAND_IS_XBOX_VERSION"], negated=True)
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-11))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "negated IS_XBOX_VERSION"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[negated_guard]),
                [],
                engine=self.engine,
            )

        # OR-chained IS_XBOX_VERSION guard must be rejected.
        or_guard = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(21))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-15))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "OR chain"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[or_guard]),
                [],
                engine=self.engine,
            )

        # Multi-condition OR chain (AND_OR 21; cond_0; IS_XBOX_VERSION; GOTO_IF_FALSE) must fail.
        multi_or_guard = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(21))
            + encode_op(n["COMMAND_IS_JAPANESE_VERSION"])
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-17))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "OR chain"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[multi_or_guard]),
                [],
                engine=self.engine,
            )

        # AND_OR mode 7 (8-condition AND chain) is valid per script.cpp/script5.cpp.
        mode7_guard = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(7))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-15))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        mode7_summary = scripts.verify_scripts(
            build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[mode7_guard]),
            [],
            engine=self.engine,
        )
        self.assertEqual(len(mode7_summary["dead_xbox_guards"]), 1)

        # AND_OR mode 8 sets AndOrState = 9 (exceeds ANDOR_ALL_MAX) and must be rejected.
        for bad_mode in (8, 9):
            bad_mode_guard = (
                encode_op(n["COMMAND_AND_OR"], arg_i8(bad_mode))
                + encode_op(n["COMMAND_IS_XBOX_VERSION"])
                + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-15))
                + encode_op(2639)
                + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
            )
            with self.subTest(and_or_mode=bad_mode), self.assertRaisesRegex(
                scripts.ScriptError, "AND_OR mode"
            ):
                scripts.verify_scripts(
                    build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[bad_mode_guard]),
                    [],
                    engine=self.engine,
                )

        # Missing governing COMMAND_AND_OR must be rejected.
        no_and_or_guard = (
            encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-11))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "no governing COMMAND_AND_OR"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[no_and_or_guard]),
                [],
                engine=self.engine,
            )

        # External jump targeting IS_XBOX_VERSION or GOTO_IF_FALSE inside guard sequence must fail.
        jump_to_xbox = (
            encode_op(n["COMMAND_GOTO"], arg_i32(-11))
            + encode_op(n["COMMAND_AND_OR"], arg_i8(0))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-22))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "guard sequence"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[jump_to_xbox]),
                [],
                engine=self.engine,
            )

        jump_to_goto_false = (
            encode_op(n["COMMAND_GOTO"], arg_i32(-13))
            + encode_op(n["COMMAND_AND_OR"], arg_i8(0))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-22))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "guard sequence"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[jump_to_goto_false]),
                [],
                engine=self.engine,
            )

        # Valid AND chain (AND_OR 1; cond_0; IS_XBOX_VERSION; GOTO_IF_FALSE) is accepted.
        multi_and_guard = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(1))
            + encode_op(n["COMMAND_IS_JAPANESE_VERSION"])
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-17))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        and_summary = scripts.verify_scripts(
            build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[multi_and_guard]),
            [],
            engine=self.engine,
        )
        self.assertEqual(len(and_summary["dead_xbox_guards"]), 1)

        # Verify _collect_jump_targets includes GOTO_IF_TRUE and GOSUB_FILE.
        synthetic_edges = scripts._collect_jump_targets(
            [
                scripts.Instruction(0, 7, n["COMMAND_GOTO_IF_TRUE"], 0, ((1, struct.pack("<i", -20)),)),
                scripts.Instruction(
                    7,
                    23,
                    n["COMMAND_GOSUB_FILE"],
                    0,
                    ((1, struct.pack("<i", -40)), (9, b"FILE\x00\x00\x00\x00")),
                ),
            ],
            100,
            self.engine,
        )
        self.assertEqual(synthetic_edges, [(0, 120), (7, 140)])

        # GOTO_IF_FALSE whose target does not jump past the dead opcode must be rejected.
        short_jump_guard = (
            encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-9))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "does not skip dead opcode"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[short_jump_guard]),
                [],
                engine=self.engine,
            )

        # External jump entering the dead Xbox block must be rejected.
        jump_into_dead = (
            encode_op(n["COMMAND_GOTO"], arg_i32(-16))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-18))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "jumps to 0x"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[jump_into_dead]),
                [],
                engine=self.engine,
            )

        # If IS_XBOX_VERSION is not proven FALSE, even a properly guarded 2639 must fail.
        self.assertFalse(
            scripts._is_xbox_version_always_false(
                [("script13.cpp", 2, ["    UpdateCompareFlag(TRUE);", "    return 0;"])]
            )
        )
        false_engine = scripts.EngineSpec(
            names=self.engine.names,
            by_opcode=self.engine.by_opcode,
            implemented=self.engine.implemented,
            arg_counts=self.engine.arg_counts,
            limits=self.engine.limits,
            xbox_version_is_false=False,
        )
        valid_guard = (
            encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-11))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "not proven FALSE"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[valid_guard]),
                [],
                engine=false_engine,
            )

    def test_negative_header_exceeds_engine_limits(self):
        n = self.engine.names
        tiny = encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])

        # Exceed SIZE_MAIN_SCRIPT via large globals payload.
        too_big_main = build_main_scm(
            tiny,
            globals_payload=b"\x00" * (self.engine.limits["SIZE_MAIN_SCRIPT"] + 16),
        )
        with self.assertRaisesRegex(scripts.ScriptError, "SIZE_MAIN_SCRIPT"):
            scripts.verify_scripts(too_big_main, [], engine=self.engine)

        # Exceed SIZE_MISSION_SCRIPT.
        too_big_mission = build_main_scm(
            tiny,
            missions=[tiny],
            largest_mission_override=self.engine.limits["SIZE_MISSION_SCRIPT"] + 1,
        )
        with self.assertRaisesRegex(scripts.ScriptError, "SIZE_MISSION_SCRIPT"):
            scripts.verify_scripts(too_big_mission, [], engine=self.engine)

        # Exceed NUM_MULTI_SCRIPTS.
        too_many_missions = build_main_scm(
            tiny,
            missions=[tiny] * (self.engine.limits["NUM_MULTI_SCRIPTS"] + 1),
        )
        with self.assertRaisesRegex(scripts.ScriptError, "NUM_MULTI_SCRIPTS"):
            scripts.verify_scripts(too_many_missions, [], engine=self.engine)

        # Exceed NUM_MISSION_LOCAL_VARIABLES.
        too_many_locals = build_main_scm(
            tiny,
            mission_locals=self.engine.limits["NUM_MISSION_LOCAL_VARIABLES"] + 1,
        )
        with self.assertRaisesRegex(scripts.ScriptError, "NUM_MISSION_LOCAL_VARIABLES"):
            scripts.verify_scripts(too_many_locals, [], engine=self.engine)

        # Exceed NUM_USED_OBJECTS.
        too_many_objects = build_main_scm(
            tiny,
            objects=[f"OBJ_{i}" for i in range(self.engine.limits["NUM_USED_OBJECTS"] + 1)],
        )
        with self.assertRaisesRegex(scripts.ScriptError, "NUM_USED_OBJECTS"):
            scripts.verify_scripts(too_many_objects, [], engine=self.engine)

        # Exceed NUM_STREAMED_SCRIPTS (82).
        too_many_streamed = build_main_scm(
            tiny,
            streamed=[(f"s{i}", tiny) for i in range(scripts.NUM_STREAMED_SCRIPTS + 1)],
        )
        with self.assertRaisesRegex(scripts.ScriptError, "NUM_STREAMED_SCRIPTS"):
            scripts.verify_scripts(too_many_streamed, [], engine=self.engine)

        # Duplicate streamed stems in MAIN.SCM and SCRIPT.IMG are rejected.
        dup_main_streamed = build_main_scm(tiny, streamed=[("dup", tiny), ("DUP", tiny)])
        with self.assertRaisesRegex(scripts.ScriptError, "duplicate streamed script"):
            scripts.verify_scripts(dup_main_streamed, [("dup.scm", tiny)], engine=self.engine)

        single_streamed = build_main_scm(tiny, streamed=[("demo", tiny)])
        with self.assertRaisesRegex(scripts.ScriptError, "duplicate streamed script"):
            scripts.verify_scripts(
                single_streamed, [("demo.scm", tiny), ("DEMO.SCM", tiny)], engine=self.engine
            )

        # Zero-length declared streamed script is rejected.
        zero_streamed = build_main_scm(tiny, streamed=[("empty", b"")])
        with self.assertRaisesRegex(scripts.ScriptError, "out of range"):
            scripts.verify_scripts(zero_streamed, [("empty.scm", b"")], engine=self.engine)

        # Declared aaa.scm must be present in SCRIPT.IMG when seg5 is 8 bytes.
        seg5 = b"\x08\xab\x00\x00\x38\x02\x00\x00"
        with_aaa = build_main_scm(tiny, streamed=[("aaa", seg5), ("demo", tiny)], seg5=seg5)
        with self.assertRaisesRegex(scripts.ScriptError, "missing streamed scripts.*aaa"):
            scripts.verify_scripts(with_aaa, [("demo.scm", tiny)], engine=self.engine)

    def test_cross_part_dead_xbox_proof_nonliteral_targets_and_parser_hardening(self):
        n = self.engine.names

        # Build a valid dead guard in mission 0; then have main jump directly into its dead block.
        guarded_mission = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(0))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-15))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        # Compute exact file offset of mission 0's dead opcode 2639 (at +13 inside mission 0).
        probe_main = encode_op(n["COMMAND_GOTO"], arg_i32(0))
        probe_scm = build_main_scm(probe_main, missions=[guarded_mission])
        probe_hdr = scripts.parse_main_header(probe_scm)
        m0_start = probe_hdr["mission_offsets"][0]
        dead_abs = m0_start + 13
        guard_abs = m0_start + 4  # IS_XBOX_VERSION inside guard sequence

        # Cross-part GOTO from main into mission 0 dead block must fail.
        cross_dead_scm = build_main_scm(
            encode_op(n["COMMAND_GOTO"], arg_i32(dead_abs)),
            missions=[guarded_mission],
        )
        with self.assertRaisesRegex(scripts.ScriptError, "cross-part jump.*dead Xbox block"):
            scripts.verify_scripts(cross_dead_scm, [], engine=self.engine)

        # Cross-part LAUNCH_MISSION targeting inside mission 0 dead block must fail.
        cross_launch_scm = build_main_scm(
            encode_op(n["COMMAND_LAUNCH_MISSION"], arg_i32(dead_abs)),
            missions=[guarded_mission],
        )
        with self.assertRaisesRegex(scripts.ScriptError, "cross-part jump.*dead Xbox block"):
            scripts.verify_scripts(cross_launch_scm, [], engine=self.engine)

        # Cross-part jump targeting IS_XBOX_VERSION inside guard sequence must fail.
        cross_guard_scm = build_main_scm(
            encode_op(n["COMMAND_GOTO"], arg_i32(guard_abs)),
            missions=[guarded_mission],
        )
        with self.assertRaisesRegex(scripts.ScriptError, "cross-part jump.*guard sequence"):
            scripts.verify_scripts(cross_guard_scm, [], engine=self.engine)

        # COMMAND_LAUNCH_MISSION acts as a barrier breaking backward AND_OR scan.
        launch_barrier = (
            encode_op(n["COMMAND_AND_OR"], arg_i8(0))
            + encode_op(n["COMMAND_LAUNCH_MISSION"], arg_i32(0))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-22))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "no governing COMMAND_AND_OR"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[launch_barrier]),
                [],
                engine=self.engine,
            )

        # Non-literal jump target in a part containing a dead Xbox guard must fail closed.
        nonlit_mission = (
            encode_op(n["COMMAND_GOTO"], arg_local(0))
            + encode_op(n["COMMAND_AND_OR"], arg_i8(0))
            + encode_op(n["COMMAND_IS_XBOX_VERSION"])
            + encode_op(n["COMMAND_GOTO_IF_FALSE"], arg_i32(-20))
            + encode_op(2639)
            + encode_op(n["COMMAND_TERMINATE_THIS_SCRIPT"])
        )
        with self.assertRaisesRegex(scripts.ScriptError, "non-literal jump target"):
            scripts.verify_scripts(
                build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), missions=[nonlit_mission]),
                [],
                engine=self.engine,
            )

        # COMMAND_SWITCH_START always includes default target args[3] regardless of args[2].
        sw_no_default = scripts.Instruction(
            0,
            40,
            n["COMMAND_SWITCH_START"],
            0,
            (
                (4, b"\x00"),  # value
                (4, b"\x01"),  # 1 case
                (4, b"\x00"),  # has_default = 0 (ignored by engine)
                (1, struct.pack("<i", -99)),
                (4, b"\x01"),
                (1, struct.pack("<i", -20)),
                *((4, b"\x00"), (1, struct.pack("<i", 0))) * 6,
            ),
        )
        edges_no_def = scripts._collect_jump_targets([sw_no_default], 100, self.engine)
        self.assertIn((0, 199), edges_no_def)
        self.assertIn((0, 120), edges_no_def)

        # COMMAND_SKIP_CUTSCENE_START_INTERNAL target is collected as control flow.
        skip_cut = scripts.Instruction(
            0,
            7,
            n["COMMAND_SKIP_CUTSCENE_START_INTERNAL"],
            0,
            ((1, struct.pack("<i", -55)),),
        )
        self.assertEqual(scripts._collect_jump_targets([skip_cut], 100, self.engine), [(0, 155)])

        # Cross-part jump from streamed script and mission-base runtime offset are checked.
        probe_streamed_scm = build_main_scm(
            encode_op(n["COMMAND_WAIT"], arg_i8(0)),
            missions=[guarded_mission],
            streamed=[("jump", encode_op(n["COMMAND_GOTO"], arg_i32(0)))],
        )
        streamed_dead_abs = scripts.parse_main_header(probe_streamed_scm)["mission_offsets"][0] + 13
        streamed_cross = encode_op(n["COMMAND_GOTO"], arg_i32(streamed_dead_abs))
        with self.assertRaisesRegex(scripts.ScriptError, "cross-part jump.*dead Xbox block"):
            scripts.verify_scripts(
                build_main_scm(
                    encode_op(n["COMMAND_WAIT"], arg_i8(0)),
                    missions=[guarded_mission],
                    streamed=[("jump", streamed_cross)],
                ),
                [("jump.scm", streamed_cross)],
                engine=self.engine,
            )
        mission_base_target = self.engine.limits["SIZE_MAIN_SCRIPT"] + 13
        mission_base_scm = build_main_scm(
            encode_op(n["COMMAND_GOTO"], arg_i32(mission_base_target)),
            missions=[guarded_mission],
        )
        with self.assertRaisesRegex(scripts.ScriptError, "cross-part jump.*dead Xbox block"):
            scripts.verify_scripts(mission_base_scm, [], engine=self.engine)

        # Negative START_NEW_SCRIPT / LAUNCH_MISSION targets fail in strict mode.
        neg_start = scripts.Instruction(
            0,
            7,
            n["COMMAND_START_NEW_SCRIPT"],
            0,
            ((1, struct.pack("<i", -10)),),
        )
        with self.assertRaisesRegex(scripts.ScriptError, "negative target"):
            scripts._collect_jump_targets([neg_start], 0, self.engine, strict_literals=True)

        # Non-empty seg5 with wrong length fails explicitly.
        bad_seg5_scm = build_main_scm(encode_op(n["COMMAND_WAIT"], arg_i8(0)), seg5=b"\x01\x02\x03")
        with self.assertRaisesRegex(scripts.ScriptError, "seg5 length"):
            scripts.verify_scripts(bad_seg5_scm, [], engine=self.engine)

        # strip_c_comments preserves string literals and separates single-line block comments.
        self.assertEqual(
            scripts.strip_c_comments('const char *u = "http://x/*y*/"; int/*c*/z = 1; // tail'),
            'const char *u = "http://x/*y*/"; int z = 1; ',
        )

        sw_with_default = scripts.Instruction(
            0,
            40,
            n["COMMAND_SWITCH_START"],
            0,
            (
                (4, b"\x00"),
                (4, b"\x01"),
                (4, b"\x01"),  # has_default = 1
                (1, struct.pack("<i", -99)),
                (4, b"\x01"),
                (1, struct.pack("<i", -20)),
                *((4, b"\x00"), (1, struct.pack("<i", 0))) * 6,
            ),
        )
        edges_with_def = scripts._collect_jump_targets([sw_with_default], 100, self.engine)
        self.assertIn((0, 199), edges_with_def)

        # Block comments inside ProcessCommands must not produce fake cases, and duplicate handlers fail.
        sample_cpp = (
            "Int8 CRunningScript::ProcessCommands1(Int32 cmd) {\n"
            "  switch (cmd) {\n"
            "  /*\n"
            "  case COMMAND_FAKE_COMMENTED:\n"
            "    return 0;\n"
            "  */\n"
            "  case COMMAND_REAL_CASE:\n"
            "    UpdateCompareFlag(FALSE);\n"
            "    return 0;\n"
            "  }\n"
            "}\n"
        )
        extracted = scripts._extract_case_blocks(sample_cpp, "test.cpp")
        self.assertNotIn("COMMAND_FAKE_COMMENTED", extracted)
        self.assertIn("COMMAND_REAL_CASE", extracted)
        self.assertFalse(
            scripts._is_xbox_version_always_false(
                [
                    ("a.cpp", 2, ["    UpdateCompareFlag(FALSE);", "    return 0;"]),
                    ("b.cpp", 2, ["    UpdateCompareFlag(TRUE);", "    return 0;"]),
                ]
            )
        )

        # scripts.main catches OSError/DiscError/ScriptError and returns exit code 2.
        with tempfile.TemporaryDirectory() as tmp:
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                code = scripts.main(["--disc", str(Path(tmp) / "missing.iso")])
            self.assertEqual(code, 2)
            self.assertIn("scripts:", err.getvalue())


class Ps2ScriptsRealDiscTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.engine = scripts.load_engine_spec()

    def _check_iso(self, iso_path):
        summary = scripts.verify_disc(iso_path, engine=self.engine)
        self.assertEqual(summary["main_parts"], 152)
        self.assertEqual(summary["streamed_scripts"], 78)
        self.assertEqual(len(summary["dead_xbox_guards"]), 2)
        self.assertEqual(
            [(g.part, g.opcode) for g in summary["dead_xbox_guards"]],
            [("m008", 2638), ("m008", 2639)],
        )

    @unittest.skipUnless(USA_ISO.is_file(), "USA PS2 disc image not present")
    def test_usa_v300_disc_scripts(self):
        self._check_iso(USA_ISO)

    @unittest.skipUnless(EUR_ISO.is_file(), "Europe PS2 disc image not present")
    def test_europe_v201_disc_scripts(self):
        self._check_iso(EUR_ISO)


if __name__ == "__main__":
    unittest.main()
