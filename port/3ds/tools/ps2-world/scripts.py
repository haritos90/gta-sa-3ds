#!/usr/bin/env python3
"""Disassemble PlayStation 2 MAIN.SCM and SCRIPT.IMG and check engine opcode coverage."""

import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import struct
import sys

import disc

DEFAULT_SOURCE_DIR = Path(__file__).resolve().parents[4] / "src" / "Game" / "Control"

LIMIT_NAMES = (
    "SIZE_MAIN_SCRIPT",
    "SIZE_MISSION_SCRIPT",
    "NUM_MULTI_SCRIPTS",
    "NUM_MISSION_LOCAL_VARIABLES",
    "NUM_USED_OBJECTS",
)
NUM_STREAMED_SCRIPTS = 82

# Byte lengths after the argument-type tag for fixed-width script operands.
ARG_LENGTHS = {
    1: 4,
    2: 2,
    3: 2,
    4: 1,
    5: 2,
    6: 4,
    7: 6,
    8: 6,
    9: 8,
    10: 2,
    11: 2,
    12: 6,
    13: 6,
    15: 16,
    16: 2,
    17: 2,
    18: 6,
    19: 6,
}

# Helper methods in script*.cpp whose argument counts depend on 2D vs 3D suffix.
HELPER_ARG_COUNTS = {
    "LocateCharCommand": (6, 8),
    "LocateCharCharCommand": (5, 6),
    "LocateCharCarCommand": (5, 6),
    "LocateCharObjectCommand": (5, 6),
    "LocateCarCommand": (6, 8),
    "LocateObjectCommand": (6, 8),
    "CharInAngledAreaCheckCommand": (7, 9),
    "ObjectInAngledAreaCheckCommand": (7, 9),
    "FlameInAngledAreaCheckCommand": (6, 8),
    "CharInAreaCheckCommand": (6, 8),
    "CarInAreaCheckCommand": (6, 8),
    "ObjectInAreaCheckCommand": (6, 8),
}

# Commands whose handlers branch or read raw bytes instead of a flat parameter list.
EXPLICIT_ARG_COUNTS = {
    "DECLARE_MISSION_FLAG": 1,
    "GET_CLOSEST_CAR_NODE_WITH_HEADING": 7,
    "GET_NEAREST_TAG_POSITION": 6,
    "SWITCH_START": 18,
    "SWITCH_CONTINUED": 18,
    "SET_MENU_COLUMN": 15,
    "CREATE_MENU": 9,
    "ATTACH_ANIMS_TO_MODEL": 2,
    "SET_MENU_ITEM_WITH_NUMBER": 5,
    "SET_MENU_ITEM_WITH_2_NUMBERS": 6,
    "GET_NAME_OF_INFO_ZONE": 4,
    "DRAW_WINDOW": 6,
    "CREATE_CAR_GENERATOR_WITH_PLATE": 14,
}

VARARG_COMMANDS = ("START_NEW_SCRIPT", "START_NEW_STREAMED_SCRIPT")
DEBUG_STRING_COMMAND = "COMMAND_SAVE_STRING_TO_DEBUG_FILE"
DEBUG_STRING_BYTES = 128

# Zero-argument Xbox-only opcodes decoded only so dead-branch bounds can be verified.
DEAD_XBOX_OPCODES = {2638: 0, 2639: 0}

HANDLER_CALL_RE = re.compile(
    r"\b(CollectParameters|StoreParameters)\((\d+)\)"
    r"|\b(ReadTextLabelFromScript|GetPointerToScriptVariable|GetIndexOfGlobalVariable"
    r"|ReadParametersForNewlyStartedScript|CollectParameters|StoreParameters"
    r"|LocateCharCommand|LocateCharCharCommand|LocateCharCarCommand"
    r"|LocateCharObjectCommand|LocateCarCommand|LocateObjectCommand"
    r"|CharInAngledAreaCheckCommand|ObjectInAngledAreaCheckCommand"
    r"|FlameInAngledAreaCheckCommand|CharInAreaCheckCommand"
    r"|CarInAreaCheckCommand|ObjectInAreaCheckCommand"
    r"|PlayAnimScriptCommand|ScriptTaskPickUpObject)\("
    r"|(PCPointer|ReadInt\w+FromScript|ReadUInt\w+FromScript)"
)


class ScriptError(Exception):
    """A script header, operand, limit, or engine opcode check failed."""


@dataclass(frozen=True)
class Instruction:
    offset: int
    next_offset: int
    opcode: int
    negated: int
    args: tuple


@dataclass(frozen=True)
class DeadGuard:
    part: str
    offset: int
    opcode: int
    guard_offset: int
    target_offset: int


@dataclass(frozen=True)
class EngineSpec:
    names: dict
    by_opcode: dict
    implemented: frozenset
    arg_counts: dict
    limits: dict
    xbox_version_is_false: bool


_C_TOKEN_RE = re.compile(
    r'"(?:\\.|[^"\\])*"'
    r"|'(?:\\.|[^'\\])*'"
    r"|//[^\n]*"
    r"|/\*[\s\S]*?\*/"
)


def strip_c_comments(text):
    """Remove C and C++ comments while preserving string and character literals."""

    def replace(match):
        token = match.group(0)
        if token.startswith("//"):
            return ""
        if token.startswith("/*"):
            return "\n" * token.count("\n") if "\n" in token else " "
        return token

    return _C_TOKEN_RE.sub(replace, text)


def parse_commands_enum(text):
    """Parse COMMAND_* entries strictly from the command enum up to its closing brace."""
    cleaned = strip_c_comments(text)
    match = re.search(r"\benum\s*\{", cleaned)
    if not match:
        raise ScriptError("commands.h does not contain a command enum")
    end = cleaned.find("};", match.end())
    if end == -1:
        raise ScriptError("commands.h command enum is missing closing '};'")
    body = cleaned[match.end() : end]

    names = {}
    value = 0
    for item in re.finditer(r"\b(COMMAND_\w+)\s*(?:=\s*(0x[0-9a-fA-F]+|\d+))?", body):
        if item.group(2) is not None:
            value = int(item.group(2), 0)
        names[item.group(1)] = value
        value += 1
    if not names:
        raise ScriptError("commands.h command enum parsed zero commands")
    return names


def parse_script_limits(text):
    """Parse the engine script size and array capacity macros from script.h."""
    cleaned = strip_c_comments(text).replace("\\\r\n", " ").replace("\\\n", " ")
    limits = {}
    for name in LIMIT_NAMES:
        match = re.search(rf"#define\s+{name}\s+(0x[0-9a-fA-F]+|\d+)\b", cleaned)
        if not match:
            raise ScriptError(f"script.h is missing limit macro {name}")
        limits[name] = int(match.group(1), 0)
    return limits


def _extract_case_blocks(source_text, filename):
    """Extract ProcessCommands* switch case bodies with their base indentation."""
    blocks = {}
    current = []
    body = []
    base = None
    inside = False

    def flush():
        if current:
            for name in current:
                blocks.setdefault(name, []).append((filename, base, list(body)))

    for code in strip_c_comments(source_text).splitlines():
        if re.match(r"\w.*\(", code):
            flush()
            current = []
            body = []
            base = None
            inside = "ProcessCommands" in code
        if not inside:
            continue

        case_match = re.match(r"(\s*)case\s+(COMMAND_\w+)\s*:", code)
        if case_match:
            indent = len(case_match.group(1))
            if body and base is not None and indent <= base:
                flush()
                current = []
                body = []
                base = None
            if base is None:
                base = indent
            if indent == base and not body:
                current.append(case_match.group(2))
            continue

        if current:
            default_match = re.match(r"(\s*)default\s*:", code)
            if (default_match and len(default_match.group(1)) <= base) or code.startswith("}"):
                flush()
                current = []
                body = []
                base = None
                continue
            if code.strip():
                body.append(code)

    flush()
    return blocks


def _is_xbox_version_always_false(handler_blocks):
    """Confirm COMMAND_IS_XBOX_VERSION unconditionally sets the compare flag to FALSE."""
    if len(handler_blocks) != 1:
        return False
    _, _, body = handler_blocks[0]
    joined = strip_c_comments("\n".join(body))
    statements = [part.strip() for part in joined.split(";") if part.strip()]
    if statements != ["UpdateCompareFlag(FALSE)", "return 0"]:
        return False
    return True


def _derive_arg_count(command_name, handler_blocks):
    """Compute the operand count for one command handler from its source body."""
    if command_name == DEBUG_STRING_COMMAND:
        return "debug_string"
    short_name = command_name[len("COMMAND_") :] if command_name.startswith("COMMAND_") else command_name
    if short_name in VARARG_COMMANDS:
        return "var"
    if short_name in EXPLICIT_ARG_COUNTS:
        return EXPLICIT_ARG_COUNTS[short_name]

    _, base, body = handler_blocks[0]
    count = 0
    for line in body:
        indent = len(line) - len(line.lstrip(" "))
        # Ignore nested branch reads; branching commands are listed in EXPLICIT_ARG_COUNTS.
        if indent > base + 2:
            continue
        for match in HANDLER_CALL_RE.finditer(line):
            what = match.group(1) or match.group(3) or match.group(4)
            literal = int(match.group(2)) if match.group(1) else None
            if what in HELPER_ARG_COUNTS:
                count += HELPER_ARG_COUNTS[what][command_name.endswith("3D")]
            elif what == "PlayAnimScriptCommand":
                count += 3 + (8 if command_name.endswith("WITH_FLAGS") else 6)
            elif what == "ScriptTaskPickUpObject":
                count += 10
            elif what == "ReadParametersForNewlyStartedScript":
                return "var"
            elif what in (
                "ReadTextLabelFromScript",
                "GetPointerToScriptVariable",
                "GetIndexOfGlobalVariable",
            ):
                count += 1
            elif literal is not None:
                count += literal
    return count


def load_engine_spec(source_dir=None):
    """Load command enum, script limits, and handler argument counts from engine sources."""
    control_dir = Path(source_dir) if source_dir is not None else DEFAULT_SOURCE_DIR
    commands_path = control_dir / "commands.h"
    script_h_path = control_dir / "script.h"
    if not commands_path.is_file() or not script_h_path.is_file():
        raise ScriptError(f"missing engine script headers in {control_dir}")

    names = parse_commands_enum(commands_path.read_text(encoding="latin1"))
    by_opcode = {opcode: name for name, opcode in names.items()}
    limits = parse_script_limits(script_h_path.read_text(encoding="latin1"))

    all_blocks = {}
    for filename in sorted(os.listdir(control_dir)):
        if not re.fullmatch(r"script\d*\.cpp", filename):
            continue
        text = (control_dir / filename).read_text(encoding="latin1")
        for cmd_name, blocks in _extract_case_blocks(text, filename).items():
            all_blocks.setdefault(cmd_name, []).extend(blocks)

    implemented = set()
    arg_counts = {}
    for cmd_name, blocks in all_blocks.items():
        if cmd_name not in names:
            continue
        opcode = names[cmd_name]
        implemented.add(opcode)
        arg_counts[opcode] = _derive_arg_count(cmd_name, blocks)

    xbox_blocks = all_blocks.get("COMMAND_IS_XBOX_VERSION", [])
    xbox_version_is_false = _is_xbox_version_always_false(xbox_blocks)

    return EngineSpec(
        names=names,
        by_opcode=by_opcode,
        implemented=frozenset(implemented),
        arg_counts=arg_counts,
        limits=limits,
        xbox_version_is_false=xbox_version_is_false,
    )


def parse_main_header(data):
    """Parse the six header segments of MAIN.SCM and validate segment offsets."""
    size = len(data)
    pos = 0
    header = {}
    segments = []
    for seg_index in range(6):
        if pos + 8 > size:
            raise ScriptError(f"MAIN.SCM header segment {seg_index} truncated at 0x{pos:x}")
        opcode, arg_type, target, tag = struct.unpack_from("<HBiB", data, pos)
        if opcode != 2 or arg_type != 1:
            raise ScriptError(
                f"MAIN.SCM header segment {seg_index} at 0x{pos:x} is not GOTO int32 "
                f"(op={opcode}, type={arg_type})"
            )
        if target < pos + 8 or target > size:
            raise ScriptError(
                f"MAIN.SCM header segment {seg_index} target 0x{target:x} out of bounds"
            )
        segments.append((pos, target, tag))
        body = pos + 8
        if seg_index == 0:
            header["globals_start"] = body
            header["globals_end"] = target
            header["globals_size"] = target
        elif seg_index == 1:
            if body + 4 > target:
                raise ScriptError("MAIN.SCM object segment truncated")
            (object_count,) = struct.unpack_from("<I", data, body)
            if body + 4 + 24 * object_count != target:
                raise ScriptError("MAIN.SCM object segment size does not match object count")
            header["objects"] = [
                data[body + 4 + 24 * k : body + 28 + 24 * k].split(b"\0", 1)[0].decode("latin1")
                for k in range(object_count)
            ]
        elif seg_index == 2:
            if body + 16 > target:
                raise ScriptError("MAIN.SCM mission segment truncated")
            main_size, largest_mission, mission_count, exclusive, locals_count = struct.unpack_from(
                "<IIHHI", data, body
            )
            if body + 16 + 4 * mission_count != target:
                raise ScriptError("MAIN.SCM mission segment size does not match mission count")
            header["main_size"] = main_size
            header["largest_mission"] = largest_mission
            header["mission_count"] = mission_count
            header["exclusive_missions"] = exclusive
            header["mission_locals"] = locals_count
            header["mission_offsets"] = struct.unpack_from(f"<{mission_count}I", data, body + 16)
        elif seg_index == 3:
            if body + 8 > target:
                raise ScriptError("MAIN.SCM streamed script segment truncated")
            largest_streamed, streamed_count = struct.unpack_from("<II", data, body)
            if body + 8 + 28 * streamed_count != target:
                raise ScriptError("MAIN.SCM streamed segment size does not match entry count")
            header["largest_streamed"] = largest_streamed
            streamed = []
            for k in range(streamed_count):
                entry_pos = body + 8 + 28 * k
                name = data[entry_pos : entry_pos + 20].split(b"\0", 1)[0].decode("latin1")
                offset, length = struct.unpack_from("<II", data, entry_pos + 20)
                streamed.append((name, offset, length))
            header["streamed"] = streamed
        else:
            header[f"seg{seg_index}"] = bytes(data[body:target])
        pos = target

    header["segments"] = segments
    header["code_start"] = pos

    if header["main_size"] < pos or header["main_size"] > size:
        raise ScriptError(
            f"MAIN.SCM main_size {header['main_size']} out of range [{pos}, {size}]"
        )
    offsets = header["mission_offsets"]
    if offsets:
        if offsets[0] != header["main_size"]:
            raise ScriptError(
                f"MAIN.SCM first mission offset 0x{offsets[0]:x} != main_size 0x{header['main_size']:x}"
            )
        prev = offsets[0]
        for idx, offset in enumerate(offsets[1:], 1):
            if offset < prev or offset > size:
                raise ScriptError(f"MAIN.SCM mission {idx} offset 0x{offset:x} out of order")
            prev = offset
    return header


def check_header_limits(header, limits, total_size=None):
    """Verify MAIN.SCM header capacities stay within the engine's static limits."""
    checks = (
        ("main_size", header["main_size"], "SIZE_MAIN_SCRIPT"),
        ("largest_mission", header["largest_mission"], "SIZE_MISSION_SCRIPT"),
        ("mission_count", header["mission_count"], "NUM_MULTI_SCRIPTS"),
        ("mission_locals", header["mission_locals"], "NUM_MISSION_LOCAL_VARIABLES"),
        ("objects", len(header["objects"]), "NUM_USED_OBJECTS"),
    )
    for label, value, limit_name in checks:
        limit = limits[limit_name]
        if value > limit:
            raise ScriptError(f"MAIN.SCM {label}={value} exceeds {limit_name}={limit}")

    if len(header["streamed"]) > NUM_STREAMED_SCRIPTS:
        raise ScriptError(
            f"MAIN.SCM streamed count={len(header['streamed'])} exceeds "
            f"NUM_STREAMED_SCRIPTS={NUM_STREAMED_SCRIPTS}"
        )
    seen_stems = set()
    for name, _, declared_size in header["streamed"]:
        stem = name.lower()
        if stem in seen_stems:
            raise ScriptError(f"MAIN.SCM declares duplicate streamed script {name!r}")
        seen_stems.add(stem)
        if declared_size <= 0 or declared_size > header["largest_streamed"]:
            raise ScriptError(
                f"MAIN.SCM streamed script {name!r} size {declared_size} out of range "
                f"(1..{header['largest_streamed']})"
            )

    if total_size is not None and header["mission_offsets"]:
        spans = list(header["mission_offsets"]) + [total_size]
        max_mission = limits["SIZE_MISSION_SCRIPT"]
        for idx in range(len(header["mission_offsets"])):
            mission_size = spans[idx + 1] - spans[idx]
            if mission_size > max_mission:
                raise ScriptError(
                    f"MAIN.SCM mission m{idx:03d} size {mission_size} exceeds "
                    f"SIZE_MISSION_SCRIPT={max_mission}"
                )
            if mission_size > header["largest_mission"]:
                raise ScriptError(
                    f"MAIN.SCM mission m{idx:03d} size {mission_size} exceeds "
                    f"header largest_mission={header['largest_mission']}"
                )


def read_arg(data, pos, end):
    """Read one typed operand within [pos, end), failing on unknown or truncated data."""
    if pos >= end:
        raise ScriptError(f"truncated operand type at 0x{pos:x}")
    arg_type = data[pos]
    pos += 1
    if arg_type == 0:
        return (0, b""), pos
    if arg_type == 14:
        if pos >= end:
            raise ScriptError(f"truncated long text label length at 0x{pos:x}")
        length = data[pos]
        pos += 1
        if pos + length > end:
            raise ScriptError(f"truncated long text label payload at 0x{pos - 2:x}")
        return (14, bytes(data[pos : pos + length])), pos + length
    if arg_type not in ARG_LENGTHS:
        raise ScriptError(f"unknown argument type 0x{arg_type:02x} at 0x{pos - 1:x}")
    length = ARG_LENGTHS[arg_type]
    if pos + length > end:
        raise ScriptError(
            f"truncated operand for type {arg_type} at 0x{pos - 1:x} "
            f"(need {length} bytes, have {end - pos})"
        )
    return (arg_type, bytes(data[pos : pos + length])), pos + length


def disassemble_slice(data, start, end, engine):
    """Linearly disassemble one script part [start, end) to its exact last byte."""
    if start < 0 or end < start or end > len(data):
        raise ScriptError(f"invalid script slice [0x{start:x}, 0x{end:x}) for length {len(data)}")

    instructions = []
    pos = start
    while pos < end:
        if pos + 2 > end:
            tail = bytes(data[pos:end])
            if any(tail):
                raise ScriptError(f"non-zero trailing bytes at 0x{pos:x}: {tail.hex()}")
            break

        (word,) = struct.unpack_from("<H", data, pos)
        opcode = word & 0x7FFF
        negated = (word >> 15) & 1
        insn_start = pos
        pos += 2

        if word == 0 and not any(data[pos:end]):
            break

        spec = engine.arg_counts.get(opcode)
        if spec is None:
            spec = DEAD_XBOX_OPCODES.get(opcode)
        if spec is None:
            name = engine.by_opcode.get(opcode, "UNKNOWN")
            raise ScriptError(f"unimplemented or unknown opcode {opcode} ({name}) at 0x{insn_start:x}")

        args = []
        if spec == "debug_string":
            if pos + DEBUG_STRING_BYTES > end:
                raise ScriptError(f"truncated debug string operand at 0x{insn_start:x}")
            args.append((99, bytes(data[pos : pos + DEBUG_STRING_BYTES])))
            pos += DEBUG_STRING_BYTES
        elif spec == "var":
            lead, pos = read_arg(data, pos, end)
            if lead[0] == 0:
                raise ScriptError(f"unexpected ARGLIST_END in lead operand at 0x{insn_start:x}")
            args.append(lead)
            while True:
                item, pos = read_arg(data, pos, end)
                if item[0] == 0:
                    break
                args.append(item)
        else:
            for arg_idx in range(spec):
                item, pos = read_arg(data, pos, end)
                if item[0] == 0:
                    name = engine.by_opcode.get(opcode, str(opcode))
                    raise ScriptError(
                        f"unexpected ARGLIST_END in {name} arg {arg_idx} at 0x{insn_start:x}"
                    )
                args.append(item)

        instructions.append(Instruction(insn_start, pos, opcode, negated, tuple(args)))

    return instructions


def _decode_int_arg(arg):
    """Return signed integer value of an immediate integer operand, or None."""
    arg_type, raw = arg
    if arg_type in (1, 4, 5):
        return int.from_bytes(raw, "little", signed=True)
    return None


def _resolve_jump_target(raw_target, part_start):
    """Resolve a script jump offset using CRunningScript::UpdatePC semantics."""
    if raw_target >= 0:
        return raw_target
    return part_start - raw_target


def _iter_jump_targets(instructions, engine, strict_literals=False, part_name=""):
    """Yield (source_offset, raw_target) for every control-flow instruction."""
    single_target_ops = {
        op
        for op in (
            engine.names.get("COMMAND_GOTO"),
            engine.names.get("COMMAND_GOTO_IF_TRUE"),
            engine.names.get("COMMAND_GOTO_IF_FALSE"),
            engine.names.get("COMMAND_GOSUB"),
            engine.names.get("COMMAND_GOSUB_FILE"),
            engine.names.get("COMMAND_START_NEW_SCRIPT"),
            engine.names.get("COMMAND_LAUNCH_MISSION"),
            engine.names.get("COMMAND_SKIP_CUTSCENE_START_INTERNAL"),
        )
        if op is not None
    }
    non_negative_ops = {
        op
        for op in (
            engine.names.get("COMMAND_START_NEW_SCRIPT"),
            engine.names.get("COMMAND_LAUNCH_MISSION"),
        )
        if op is not None
    }
    switch_start_op = engine.names.get("COMMAND_SWITCH_START")
    switch_cont_op = engine.names.get("COMMAND_SWITCH_CONTINUED")
    prefix = f"{part_name}: " if part_name else ""

    for ins in instructions:
        if ins.opcode in single_target_ops and ins.args:
            val = _decode_int_arg(ins.args[0])
            if val is None:
                if strict_literals:
                    op_name = engine.by_opcode.get(ins.opcode, str(ins.opcode))
                    raise ScriptError(
                        f"{prefix}{op_name} at 0x{ins.offset:x} has non-literal jump target"
                    )
                continue
            if val < 0 and strict_literals and ins.opcode in non_negative_ops:
                op_name = engine.by_opcode.get(ins.opcode, str(ins.opcode))
                raise ScriptError(
                    f"{prefix}{op_name} at 0x{ins.offset:x} has negative target {val}"
                )
            yield ins.offset, val
        elif ins.opcode == switch_start_op and len(ins.args) == 18:
            # Always inspect index 3 because SwitchDefaultAddress is used unconditionally.
            for arg_idx in (3, 5, 7, 9, 11, 13, 15, 17):
                val = _decode_int_arg(ins.args[arg_idx])
                if val is None:
                    if strict_literals:
                        raise ScriptError(
                            f"{prefix}COMMAND_SWITCH_START at 0x{ins.offset:x} arg {arg_idx} "
                            f"has non-literal jump target"
                        )
                    continue
                yield ins.offset, val
        elif ins.opcode == switch_cont_op and len(ins.args) == 18:
            for arg_idx in (1, 3, 5, 7, 9, 11, 13, 15, 17):
                val = _decode_int_arg(ins.args[arg_idx])
                if val is None:
                    if strict_literals:
                        raise ScriptError(
                            f"{prefix}COMMAND_SWITCH_CONTINUED at 0x{ins.offset:x} arg {arg_idx} "
                            f"has non-literal jump target"
                        )
                    continue
                yield ins.offset, val


def _collect_jump_targets(instructions, part_start, engine, strict_literals=False, part_name=""):
    """Collect (source_offset, target_offset) pairs for control-flow instructions."""
    return [
        (src_offset, _resolve_jump_target(raw_target, part_start))
        for src_offset, raw_target in _iter_jump_targets(
            instructions, engine, strict_literals=strict_literals, part_name=part_name
        )
    ]


def _collect_absolute_jump_targets(part_name, instructions, engine, strict_literals=False):
    """Collect non-negative absolute (part_name, source_offset, target_offset) targets."""
    return [
        (part_name, src_offset, raw_target)
        for src_offset, raw_target in _iter_jump_targets(
            instructions, engine, strict_literals=strict_literals, part_name=part_name
        )
        if raw_target >= 0
    ]


def _mapped_edge_targets(dst_offset, part_start, runtime_base):
    """Map an absolute jump target into a part's file offset space."""
    if runtime_base:
        return (dst_offset, part_start + (dst_offset - runtime_base))
    return (dst_offset,)


def _prove_dead_xbox_guard(
    part_name,
    instructions,
    idx,
    part_start,
    part_end,
    valid_offsets,
    jump_edges,
    engine,
    cross_part_edges=(),
    runtime_base=None,
):
    """Prove instructions[idx] sits inside a dead IS_XBOX_VERSION + GOTO_IF_FALSE branch."""
    ins = instructions[idx]
    if not engine.xbox_version_is_false:
        raise ScriptError(
            f"{part_name}: opcode {ins.opcode} at 0x{ins.offset:x} cannot be accepted "
            f"because COMMAND_IS_XBOX_VERSION is not proven FALSE in engine script handlers"
        )

    xbox_op = engine.names.get("COMMAND_IS_XBOX_VERSION")
    goto_false_op = engine.names.get("COMMAND_GOTO_IF_FALSE")
    and_or_op = engine.names.get("COMMAND_AND_OR")

    guard_idx = None
    if idx >= 2 and instructions[idx - 2].opcode == xbox_op:
        guard_idx = idx - 2
    elif (
        idx >= 3
        and instructions[idx - 3].opcode == xbox_op
        and instructions[idx - 1].opcode == and_or_op
        and instructions[idx - 1].negated == 0
        and len(instructions[idx - 1].args) == 1
        and _decode_int_arg(instructions[idx - 1].args[0]) == 0
    ):
        guard_idx = idx - 3

    if guard_idx is None:
        raise ScriptError(
            f"{part_name}: unguarded unimplemented opcode {ins.opcode} at 0x{ins.offset:x}"
        )

    xbox_ins = instructions[guard_idx]
    goto_ins = instructions[guard_idx + 1]
    if xbox_ins.negated != 0:
        raise ScriptError(
            f"{part_name}: negated IS_XBOX_VERSION cannot guard opcode {ins.opcode} at 0x{ins.offset:x}"
        )
    if goto_ins.opcode != goto_false_op or goto_ins.negated != 0 or len(goto_ins.args) != 1:
        raise ScriptError(
            f"{part_name}: IS_XBOX_VERSION at 0x{xbox_ins.offset:x} is not followed by GOTO_IF_FALSE"
        )

    raw_target = _decode_int_arg(goto_ins.args[0])
    if raw_target is None:
        raise ScriptError(
            f"{part_name}: GOTO_IF_FALSE at 0x{goto_ins.offset:x} has non-literal jump target"
        )
    target_offset = _resolve_jump_target(raw_target, part_start)
    dead_start = instructions[guard_idx + 2].offset

    if not (dead_start <= ins.offset < target_offset <= part_end) or target_offset not in valid_offsets:
        raise ScriptError(
            f"{part_name}: GOTO_IF_FALSE target 0x{target_offset:x} does not skip dead opcode "
            f"{ins.opcode} at 0x{ins.offset:x}"
        )

    for src_offset, dst_offset in jump_edges:
        if dead_start <= dst_offset <= ins.offset:
            raise ScriptError(
                f"{part_name}: control flow at 0x{src_offset:x} jumps to 0x{dst_offset:x} "
                f"inside dead Xbox guard for opcode {ins.opcode} at 0x{ins.offset:x}"
            )
        if not (dead_start <= src_offset < target_offset) and (dead_start <= dst_offset < target_offset):
            raise ScriptError(
                f"{part_name}: external jump at 0x{src_offset:x} enters dead Xbox block "
                f"[0x{dead_start:x}, 0x{target_offset:x})"
            )

    for src_part, src_offset, dst_offset in cross_part_edges:
        for mapped in _mapped_edge_targets(dst_offset, part_start, runtime_base):
            if dead_start <= mapped < target_offset:
                raise ScriptError(
                    f"{src_part}: cross-part jump at 0x{src_offset:x} enters dead Xbox block "
                    f"[0x{dead_start:x}, 0x{target_offset:x}) in {part_name}"
                )

    barrier_ops = {
        op
        for op in (
            engine.names.get("COMMAND_GOTO"),
            engine.names.get("COMMAND_GOTO_IF_TRUE"),
            engine.names.get("COMMAND_GOTO_IF_FALSE"),
            engine.names.get("COMMAND_GOSUB"),
            engine.names.get("COMMAND_GOSUB_FILE"),
            engine.names.get("COMMAND_LAUNCH_MISSION"),
            engine.names.get("COMMAND_RETURN"),
            engine.names.get("COMMAND_SWITCH_START"),
            engine.names.get("COMMAND_SWITCH_CONTINUED"),
            engine.names.get("COMMAND_TERMINATE_THIS_SCRIPT"),
        )
        if op is not None
    }
    external_edges = [
        (src_offset, dst_offset)
        for src_offset, dst_offset in jump_edges
        if not (dead_start <= src_offset < target_offset)
    ]
    external_targets = {dst_offset for _, dst_offset in external_edges}
    for _, _, dst_offset in cross_part_edges:
        external_targets.update(_mapped_edge_targets(dst_offset, part_start, runtime_base))

    # Walk backward across up to eight preceding conditions to locate the governing AND_OR.
    and_or_idx = None
    scan_idx = guard_idx - 1
    preceding = 0
    while scan_idx >= 0 and preceding <= 8:
        cand = instructions[scan_idx]
        if cand.opcode == and_or_op:
            and_or_idx = scan_idx
            break
        if cand.opcode in barrier_ops or cand.offset in external_targets:
            break
        preceding += 1
        scan_idx -= 1

    if and_or_idx is None:
        raise ScriptError(
            f"{part_name}: IS_XBOX_VERSION at 0x{xbox_ins.offset:x} has no governing COMMAND_AND_OR"
        )
    and_or_ins = instructions[and_or_idx]
    if and_or_ins.negated != 0 or len(and_or_ins.args) != 1:
        raise ScriptError(
            f"{part_name}: invalid COMMAND_AND_OR at 0x{and_or_ins.offset:x} "
            f"governing IS_XBOX_VERSION at 0x{xbox_ins.offset:x}"
        )
    and_or_mode = _decode_int_arg(and_or_ins.args[0])
    # COMMAND_AND_OR increments modes 1..8 by 1 and UpdateCompareFlag checks <= 8.
    if and_or_mode is None or not (0 <= and_or_mode <= 7):
        raise ScriptError(
            f"{part_name}: IS_XBOX_VERSION at 0x{xbox_ins.offset:x} is inside an OR chain "
            f"or invalid AND_OR mode ({and_or_mode})"
        )

    guard_offsets = {
        instructions[k].offset for k in range(and_or_idx + 1, guard_idx + 2)
    }
    for src_offset, dst_offset in external_edges:
        if dst_offset in guard_offsets:
            raise ScriptError(
                f"{part_name}: external jump at 0x{src_offset:x} targets 0x{dst_offset:x} "
                f"inside IS_XBOX_VERSION guard sequence"
            )
    for src_part, src_offset, dst_offset in cross_part_edges:
        for mapped in _mapped_edge_targets(dst_offset, part_start, runtime_base):
            if mapped in guard_offsets:
                raise ScriptError(
                    f"{src_part}: cross-part jump at 0x{src_offset:x} targets 0x{dst_offset:x} "
                    f"inside IS_XBOX_VERSION guard sequence in {part_name}"
                )

    return DeadGuard(
        part=part_name,
        offset=ins.offset,
        opcode=ins.opcode,
        guard_offset=xbox_ins.offset,
        target_offset=target_offset,
    )


def verify_part_coverage(
    part_name, instructions, part_start, part_end, engine, cross_part_edges=(), runtime_base=None
):
    """Verify every instruction in one part is implemented or proven dead behind IS_XBOX_VERSION."""
    valid_offsets = {ins.offset for ins in instructions}
    valid_offsets.add(part_end)
    jump_edges = None
    dead_guards = []

    for idx, ins in enumerate(instructions):
        if ins.opcode in engine.implemented:
            continue
        if jump_edges is None:
            jump_edges = _collect_jump_targets(
                instructions, part_start, engine, strict_literals=True, part_name=part_name
            )
        dead_guards.append(
            _prove_dead_xbox_guard(
                part_name,
                instructions,
                idx,
                part_start,
                part_end,
                valid_offsets,
                jump_edges,
                engine,
                cross_part_edges=cross_part_edges,
                runtime_base=runtime_base,
            )
        )
    return dead_guards


def verify_scripts(main_bytes, streamed_entries, engine=None):
    """Disassemble and verify all MAIN.SCM parts and non-aaa SCRIPT.IMG scripts."""
    if engine is None:
        engine = load_engine_spec()

    header = parse_main_header(main_bytes)
    check_header_limits(header, engine.limits, total_size=len(main_bytes))
    seg5 = header.get("seg5", b"")
    if seg5 and len(seg5) != 8:
        raise ScriptError(f"MAIN.SCM seg5 length {len(seg5)} != 8")

    offsets = list(header["mission_offsets"]) + [len(main_bytes)]
    main_spans = [("main", header["code_start"], header["main_size"])]
    for idx in range(header["mission_count"]):
        main_spans.append((f"m{idx:03d}", offsets[idx], offsets[idx + 1]))

    total_instructions = 0
    unique_opcodes = set()
    dead_guards = []

    main_parts = []
    any_unimplemented_main = False
    for part_name, start, end in main_spans:
        instructions = disassemble_slice(main_bytes, start, end, engine)
        if any(ins.opcode not in engine.implemented for ins in instructions):
            any_unimplemented_main = True
        main_parts.append((part_name, start, end, instructions))
        total_instructions += len(instructions)
        unique_opcodes.update(ins.opcode for ins in instructions)

    streamed_sizes = {}
    for name, _, length in header["streamed"]:
        stem = name.lower()
        if stem in streamed_sizes:
            raise ScriptError(f"MAIN.SCM declares duplicate streamed script {name!r}")
        streamed_sizes[stem] = length

    seen_streamed = set()
    streamed_parts = []
    any_unimplemented_streamed = False
    for entry_name, entry_bytes in streamed_entries:
        stem = entry_name.rsplit(".", 1)[0].lower()
        if stem in seen_streamed:
            raise ScriptError(f"SCRIPT.IMG contains duplicate streamed script {entry_name!r}")
        seen_streamed.add(stem)
        if stem == "aaa":
            if len(seg5) != 8:
                raise ScriptError(
                    f"MAIN.SCM seg5 length {len(seg5)} != 8 for SCRIPT.IMG entry {entry_name}"
                )
            if entry_bytes[:8] != seg5:
                raise ScriptError("SCRIPT.IMG aaa.scm version header does not match MAIN.SCM")
            continue
        if stem not in streamed_sizes:
            raise ScriptError(f"SCRIPT.IMG entry {entry_name} is missing from MAIN.SCM streamed table")
        declared_size = streamed_sizes[stem]
        if declared_size > len(entry_bytes):
            raise ScriptError(
                f"SCRIPT.IMG entry {entry_name} truncated ({len(entry_bytes)} < {declared_size})"
            )
        instructions = disassemble_slice(entry_bytes, 0, declared_size, engine)
        if any(ins.opcode not in engine.implemented for ins in instructions):
            any_unimplemented_streamed = True
        streamed_parts.append((f"streamed:{entry_name}", declared_size, instructions))
        total_instructions += len(instructions)
        unique_opcodes.update(ins.opcode for ins in instructions)

    excluded = set() if len(seg5) == 8 else {"aaa"}
    missing_streamed = sorted(set(streamed_sizes) - seen_streamed - excluded)
    if missing_streamed:
        raise ScriptError(
            f"SCRIPT.IMG is missing streamed scripts declared in MAIN.SCM: {', '.join(missing_streamed)}"
        )

    # Collect absolute jump targets across MAIN.SCM and streamed scripts whenever a dead guard exists.
    abs_edges_by_part = {}
    need_cross_edges = any_unimplemented_main or any_unimplemented_streamed
    if need_cross_edges:
        for part_name, _, _, instructions in main_parts:
            abs_edges_by_part[part_name] = _collect_absolute_jump_targets(
                part_name, instructions, engine, strict_literals=True
            )
        for part_name, _, instructions in streamed_parts:
            abs_edges_by_part[part_name] = _collect_absolute_jump_targets(
                part_name, instructions, engine, strict_literals=True
            )

    mission_base = engine.limits["SIZE_MAIN_SCRIPT"]
    for part_name, start, end, instructions in main_parts:
        cross_edges = []
        if need_cross_edges:
            for other_part, edges in abs_edges_by_part.items():
                if other_part != part_name:
                    cross_edges.extend(edges)
        runtime_base = 0 if part_name == "main" else mission_base
        dead_guards.extend(
            verify_part_coverage(
                part_name,
                instructions,
                start,
                end,
                engine,
                cross_part_edges=cross_edges,
                runtime_base=runtime_base,
            )
        )

    for part_name, declared_size, instructions in streamed_parts:
        cross_edges = []
        if need_cross_edges:
            for other_part, edges in abs_edges_by_part.items():
                if other_part != part_name:
                    cross_edges.extend(edges)
        dead_guards.extend(
            verify_part_coverage(
                part_name,
                instructions,
                0,
                declared_size,
                engine,
                cross_part_edges=cross_edges,
            )
        )

    return {
        "header": header,
        "limits": engine.limits,
        "main_parts": len(main_spans),
        "streamed_scripts": len(streamed_parts),
        "total_instructions": total_instructions,
        "unique_opcodes": len(unique_opcodes),
        "dead_xbox_guards": dead_guards,
    }


def verify_disc(iso_path, engine=None):
    """Read MAIN.SCM and SCRIPT.IMG read-only from an ISO 9660 image and verify coverage."""
    with disc.DiscImage(iso_path) as image:
        main_bytes = image.read("DATA/SCRIPT/MAIN.SCM")
        img_offset, img_size = image.span("DATA/SCRIPT/SCRIPT.IMG")
        with disc.Archive(iso_path, img_offset, img_size) as archive:
            streamed_entries = [(entry[0], archive.read(entry)) for entry in archive.entries]

    return verify_scripts(main_bytes, streamed_entries, engine=engine)


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Disassemble PS2 MAIN.SCM + SCRIPT.IMG and verify engine opcode coverage."
    )
    parser.add_argument("--disc", required=True, help="Path to PS2 ISO 9660 disc image")
    parser.add_argument("--source", default=None, help="Path to src/Game/Control")
    args = parser.parse_args(argv)

    try:
        engine = load_engine_spec(args.source)
        summary = verify_disc(args.disc, engine=engine)
    except (OSError, disc.DiscError, ScriptError) as error:
        print(f"scripts: {error}", file=sys.stderr)
        return 2
    print(
        f"verified {args.disc}: {summary['main_parts']} MAIN.SCM parts, "
        f"{summary['streamed_scripts']} SCRIPT.IMG scripts, "
        f"{summary['total_instructions']} instructions, "
        f"{summary['unique_opcodes']} unique opcodes, "
        f"{len(summary['dead_xbox_guards'])} dead IS_XBOX_VERSION guards"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
