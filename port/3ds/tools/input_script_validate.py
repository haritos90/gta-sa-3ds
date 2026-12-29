#!/usr/bin/env python3
"""Validate 3DS test harness input scripts against parser syntax and limits."""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys
from typing import Optional

# Limits matching port/3ds/source/input_script_3ds.h and test_harness_3ds.cpp.
SCRIPT_MAX_TEXT = 32768
DEFAULT_MAX_TEXT = SCRIPT_MAX_TEXT - 2
SCRIPT_MAX_STEPS = 1024
SCRIPT_MAX_LINE = 128
DEFAULT_MAX_LINE = SCRIPT_MAX_LINE - 1
SCRIPT_NAME_MAX = 8
SCRIPT_LABEL_MAX = 16
SCRIPT_CUE_TEXT_MAX = 24
CUTSCENE_NAME_MAX = 8
CLOTHES_TEXTURE_MAX = 16

MIN_FIELDS = 2
MAX_FIELDS = 7
STICK_MAX = 156
TIME_MAX = 0x7FFFFFFF
MAP_MAX = 4000
HEADING_MAX = 360
HEIGHT_MAX = 1000
INTERIOR_HEIGHT_MAX = 2000
WEATHER_MAX = 22
VEHICLE_LOD_MIN = 300
VEHICLE_LOD_MAX = 1000
SWEEP_SPEED_MAX = 60
DRIVE_SPEED_MAX = 60
CHASE_SPEED_MAX = 40
CHASE_RIGHT_MAX = 50
CHASE_FRONT_MAX = 200
SCALE_MIN = 300
SCALE_MAX = 1000
FILL_MAX = 16
WORLD_PROGRAM_MAX = 2
VERTEX_PATH_MAX = 200
GRASS_REACH_MAX = 300
HAZE_PATCHES_MAX = 180
TEX_REFUSE_MAX_MS = 600000
MISSION_MAX = 199
WEAPON_MAX = 46
SHOP_PRICE_MAX = 99999
HEALTH_MAX = 100
FLAME_SHARE_MAX = 88
GYRO_RATE_MAX = 1000
CAMERA_MS_MAX = 600000
CAMERA_REACH_MAX = 500
CAMERA_PERIOD_MIN = 500
MISSION_GLOBAL_MAX = 65532
MISSION_LOCAL_MAX = 1023
MISSION_VALUE_MAX = 1000000
LOAD_NUMBER_MAX = 9
LOAD_READ_MAX = 100000
HOME_VISIT_MS_MAX = 60000
AIM_JET_RANGE_MAX = 500
FLIGHT_PLACE_MAX = 10000
FLIGHT_SPEED_MAX = 100
VEHICLE_SPEED_MAX = 100
VEHICLE_EXTRA_MAX = 5
TRAIN_SPEED_MAX = 40
TOP_2D_MAX = 2
GYRO_CAPTURE_MAX_SECONDS = 150
GYRO_LOCK_BREAK_MAX = 3
GYRO_AIM_MAX = 2
CSTICK_SENS_MIN = 25
CSTICK_SENS_MAX = 300
VEHICLE_CAMERA_MAX = 2
AIM_TILT_MAX = 20
CAR_FIRES_MAX = 12
COUNTERS_MAX = 4
SHOP_ROWS_MAX = 12
SHOP_LINES_MAX = 8
SAVE_SLOTS = 8
CUTSCENE_AREA_MAX = 18
BODY_STAT_MAX = 1000
AIM_GYRO_SPEED_MAX = 300

BUTTON_NAMES = (
    "A", "B", "X", "Y", "L", "R", "ZL", "ZR",
    "SELECT", "START", "DUP", "DDOWN", "DLEFT", "DRIGHT",
)
BUTTON_SET = frozenset(name.lower() for name in BUTTON_NAMES)

PASS_NAMES = frozenset({"far", "alpha", "grass", "fx", "fog", "fogtex", "blend"})
VERTEX_PATH_NAMES = frozenset({
    "attr", "fields", "pack", "vram", "index", "list", "cull", "clip", "tris", "four",
})
VFX_NAMES = frozenset({
    "bloom", "shadow", "fraglight", "stencil", "matfx", "gpuskin", "shadows", "ps2light", "heathaze",
})
FX_CLASS_NAMES = frozenset({
    "particle", "light", "cloud", "weather", "water", "ground", "beam", "post", "other",
})
POST_FX_NAMES = frozenset({
    "off", "nocolor", "speed", "heat", "night", "infrared", "cctv", "underwater",
})
CLOSE_PLACE_NAMES = frozenset({"menu", "play", "frame", "wait"})
PROBE_KIND_NAMES = frozenset({
    "door", "heli_door", "prompt", "wheel_start", "wheel", "adrenaline",
    "cheats", "gfx", "savenames", "mem", "retry", "retry_tap",
})
CLOTHES_PART_NAMES = frozenset({
    "torso", "head", "legs", "feet", "necklace", "watch", "glasses", "hat", "extra1",
})
TRAIN_KIND_NAMES = frozenset({"passenger", "freight"})
FIRE_TEST_NAMES = frozenset({"clear", "corridor", "cjburn", "crate", "bottle", "fires"})
BOTTOM_SCREEN_NAMES = frozenset({
    "full", "split", "panorama", "off", "sticks", "old", "old3ds", "shoulders", "shouldermap",
})
TOP_HUD_NAMES = frozenset({"auto", "full", "minimal"})
LOCAL_LIGHT_NAMES = frozenset({"point", "spot", "soft"})

ZERO_ARG_COMMANDS = frozenset({
    "quit", "localclear", "endmission", "foot", "photo", "heapfree", "tally", "halt", "rebuild",
})
BOOL_COMMANDS = frozenset({
    "vwheels", "wsets", "parts", "cmdsum", "farverify", "ptail", "order",
    "aspect", "layout", "pause", "traffic", "im2dlines", "camcopy", "vramtex",
    "vehbatch", "opaque_sort", "early_depth", "remap", "maproads", "mapupscale",
    "softshadow", "cutscenes", "footcam", "gyrosensor", "doors", "player",
    "drivers", "police",
})
TEX_MS_COMMANDS = frozenset({"texrefuse", "texrefuse_warp", "texpoolfill"})
SCALE_COMMANDS = frozenset({"dist", "mlod", "view"})

COMMANDS = frozenset({
    "warp", "burn", "damage", "tank", "wanted", "helis", "fpslimit", "fxcap",
    "fxbudget", "fxmeter", "fxclass", "look", "snap", "name", "time", "weather",
    "vlod", "sweep", "sweepz", "farlist", "draw", "fill", "vprog", "greach",
    "localight", "postfx", "haze", "vpath", "density", "fsprobe", "heapfill",
    "vfx", "top2d", "stereo", "bottom", "tophud", "enex", "bike", "firetest",
    "gyrolog", "shot", "touch", "aimheli", "drive", "roadblock", "mission",
    "health", "molotov", "place", "flameshare", "carfires", "firesize",
    "respawn", "gyrorate", "locktest", "loadsave", "savegame", "restart",
    "loadevent", "closegame", "homevisit", "camfrom", "camlook", "campath",
    "camtrack", "camorbit", "camoff", "clothes", "body", "vehicle", "train",
    "soundfile", "cutscene", "hud", "rhythm", "rhythmscore", "chase",
    "missionkey", "mvar", "await", "aimjet", "cue", "gyroaim", "sens",
    "vehcam", "weapon", "driveby", "airstart", "fly", "aimgyro", "counters",
    "shopmenu", "parked", "probe",
}) | ZERO_ARG_COMMANDS | BOOL_COMMANDS | TEX_MS_COMMANDS | SCALE_COMMANDS

TERMINAL_EXIT_COMMANDS = frozenset({"quit", "closegame"})

_INT_RE = re.compile(r"[+-]?[0-9]+")
_LABEL_RE = re.compile(rf"[A-Za-z0-9_.-]{{1,{SCRIPT_LABEL_MAX - 1}}}")
_NAME_RE = re.compile(rf"[a-z0-9-]{{1,{SCRIPT_NAME_MAX - 1}}}")
_CUE_TEXT_RE = re.compile(rf"[A-Za-z0-9 ,.-]{{0,{SCRIPT_CUE_TEXT_MAX}}}")
_CUTSCENE_NAME_RE = re.compile(rf"[A-Za-z0-9_]{{1,{CUTSCENE_NAME_MAX - 1}}}")
_TEXTURE_NAME_RE = re.compile(rf"[A-Za-z0-9_-]{{1,{CLOTHES_TEXTURE_MAX}}}")
_ASCII_ALNUM_RE = re.compile(r"[A-Za-z0-9]")


def _parse_int(field: str, low: int, high: int) -> Optional[int]:
    if not _INT_RE.fullmatch(field):
        return None
    value = int(field, 10)
    return value if low <= value <= high else None


def _parse_label(field: str) -> bool:
    return bool(_LABEL_RE.fullmatch(field))


def _parse_name(field: str) -> bool:
    return bool(_NAME_RE.fullmatch(field))


def _parse_bottom_arg(field: str) -> bool:
    return _parse_int(field, 0, 6) is not None or field.lower() in BOTTOM_SCREEN_NAMES


def _parse_tophud_arg(field: str) -> bool:
    return _parse_int(field, 0, 2) is not None or field.lower() in TOP_HUD_NAMES


def _parse_seconds_ms(field: str, max_ms: int) -> bool:
    match = re.fullmatch(r"([0-9]+)(?:\.([0-9]{1,3}))?", field)
    if not match:
        return False
    sec = int(match.group(1), 10)
    if sec > max_ms // 1000:
        return False
    frac_text = match.group(2) or ""
    frac = int(frac_text.ljust(3, "0"), 10) if frac_text else 0
    return 0 <= sec * 1000 + frac <= max_ms


def _parse_metres(field: str, low: int, high: int) -> Optional[int]:
    match = re.fullmatch(r"(-)?([0-9]+)(?:\.([0-9]{1,2}))?", field)
    if not match:
        return None
    whole = int(match.group(2), 10)
    if whole > MAP_MAX:
        return None
    frac_text = match.group(3) or ""
    part = int(frac_text.ljust(2, "0"), 10) if frac_text else 0
    value = whole * 100 + part
    if match.group(1):
        value = -value
    return value if low * 100 <= value <= high * 100 else None


def _parse_camera_point(args: list[str]) -> Optional[tuple[int, int, int]]:
    x = _parse_metres(args[0], -MAP_MAX, MAP_MAX)
    y = _parse_metres(args[1], -MAP_MAX, MAP_MAX)
    z = _parse_metres(args[2], -HEIGHT_MAX, INTERIOR_HEIGHT_MAX)
    if x is None or y is None or z is None:
        return None
    return (x, y, z)


def _parse_flight_place(args: list[str]) -> bool:
    return (
        _parse_int(args[0], -FLIGHT_PLACE_MAX, FLIGHT_PLACE_MAX) is not None
        and _parse_int(args[1], -FLIGHT_PLACE_MAX, FLIGHT_PLACE_MAX) is not None
        and _parse_int(args[2], 0, HEIGHT_MAX) is not None
    )


def _parse_place(field: str) -> bool:
    parts = field.split(",")
    if len(parts) not in (2, 3):
        return False
    if _parse_int(parts[0], -MAP_MAX, MAP_MAX) is None or _parse_int(parts[1], -MAP_MAX, MAP_MAX) is None:
        return False
    if len(parts) == 3 and _parse_int(parts[2], -HEIGHT_MAX, HEIGHT_MAX) is None:
        return False
    return True


def _parse_mission_var(field: str) -> bool:
    if len(field) < 2:
        return False
    prefix = field[0].lower()
    if prefix not in ("l", "g"):
        return False
    if not field[1].isdigit():
        return False
    limit = MISSION_LOCAL_MAX if prefix == "l" else MISSION_GLOBAL_MAX
    val = _parse_int(field[1:], 0, limit)
    if val is None:
        return False
    return prefix == "l" or val % 4 == 0


def _valid_vpath_value(part: str, value: int) -> bool:
    if part == "attr":
        return 1 <= value <= 5
    if part == "fields":
        return 0 <= value <= 31
    if part == "index":
        return value in (8, 16)
    if part == "cull":
        return 0 <= value <= 2
    if part == "tris":
        return value in (50, 100, 200)
    return value in (0, 1)


def _parse_buttons(field: str) -> Optional[str]:
    if field == "-":
        return None
    for token in field.split("+"):
        if not token or token.lower() not in BUTTON_SET:
            return f"invalid button token {token!r}"
    return None


def _tokenize_line(raw: str) -> tuple[Optional[list[str]], Optional[str]]:
    body = raw.split("#", 1)[0]
    fields: list[str] = []
    idx = 0
    length = len(body)
    while idx < length:
        while idx < length and body[idx] in (" ", "\t", "\r"):
            idx += 1
        if idx >= length:
            break
        if len(fields) == MAX_FIELDS:
            return None, f"too many fields (maximum {MAX_FIELDS})"
        start = idx
        if len(fields) == 3 and fields[1].lower() == "cue":
            fields.append(body[start:].rstrip(" \t\r"))
            break
        while idx < length and body[idx] not in (" ", "\t", "\r"):
            idx += 1
        fields.append(body[start:idx])
    return fields, None


def _validate_command(cmd: str, args: list[str]) -> Optional[str]:
    count = len(args)
    if cmd in ZERO_ARG_COMMANDS:
        return None if count == 0 else f"'{cmd}' takes no arguments (got {count})"
    if cmd in BOOL_COMMANDS:
        if count != 1 or _parse_int(args[0], 0, 1) is None:
            return f"'{cmd}' expects 0 or 1"
        return None
    if cmd in TEX_MS_COMMANDS:
        if count != 1 or not _parse_seconds_ms(args[0], TEX_REFUSE_MAX_MS):
            return f"'{cmd}' expects seconds in 0..{TEX_REFUSE_MAX_MS // 1000} (up to 3 decimals)"
        return None
    if cmd in SCALE_COMMANDS:
        if count != 1 or _parse_int(args[0], SCALE_MIN, SCALE_MAX) is None:
            return f"'{cmd}' expects integer in {SCALE_MIN}..{SCALE_MAX}"
        return None
    if cmd == "warp":
        ok = (
            2 <= count <= 4
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and (count < 3 or _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None)
            and (count < 4 or _parse_int(args[3], -HEIGHT_MAX, HEIGHT_MAX) is not None)
        )
        return None if ok else "warp expects X Y [H [Z]] within map, heading, and height bounds"
    if cmd == "enex":
        ok = (count in (1, 5)) and _parse_label(args[0])
        if ok and count == 5:
            ok = (
                _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
                and _parse_int(args[2], -MAP_MAX, MAP_MAX) is not None
                and _parse_int(args[3], -HEADING_MAX, HEADING_MAX) is not None
                and _parse_int(args[4], -HEIGHT_MAX, INTERIOR_HEIGHT_MAX) is not None
            )
        return None if ok else "enex expects NAME or NAME X Y H Z"
    if cmd == "burn":
        ok = (
            count == 5
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], -HEIGHT_MAX, HEIGHT_MAX) is not None
            and _parse_int(args[3], -HEADING_MAX, HEADING_MAX) is not None
            and _parse_int(args[4], 1, SWEEP_SPEED_MAX) is not None
        )
        return None if ok else f"burn expects X Y Z H SPEED (1..{SWEEP_SPEED_MAX})"
    if cmd in ("damage", "tank"):
        expected = 5 if cmd == "damage" else 4
        ok = (
            count == expected
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None
            and _parse_int(args[3], 0, 40) is not None
            and (cmd != "damage" or _parse_int(args[4], 1, 1000) is not None)
        )
        return None if ok else (
            "damage expects X Y H SPEED(0..40) HEALTH(1..1000)"
            if cmd == "damage" else "tank expects X Y H SPEED(0..40)"
        )
    if cmd == "bike":
        ok = (
            3 <= count <= 4
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None
            and (count < 4 or _parse_int(args[3], -HEIGHT_MAX, HEIGHT_MAX) is not None)
        )
        return None if ok else "bike expects X Y H [Z]"
    if cmd == "wanted":
        if count == 1 and args[0].lower() == "clean":
            return None
        level = _parse_int(args[0], 0, 6) if count in (1, 2) else None
        if level is None:
            return "wanted expects 'clean' or LEVEL(0..6) [MAX]"
        if count == 2 and _parse_int(args[1], level if level > 0 else 1, 6) is None:
            return "wanted MAX must be in max(1, LEVEL)..6"
        return None
    if cmd == "helis":
        return None if count == 1 and _parse_int(args[0], 1, 4) is not None else "helis expects COUNT(1..4)"
    if cmd == "fpslimit":
        val = _parse_int(args[0], 20, 60) if count == 1 else None
        return None if val in (20, 30, 60) else "fpslimit expects 20, 30, or 60"
    if cmd == "fxcap":
        return None if count == 1 and _parse_int(args[0], 0, 100) is not None else "fxcap expects PERCENT(0..100)"
    if cmd == "fxbudget":
        return None if count == 1 and _parse_int(args[0], 0, 1000) is not None else "fxbudget expects TENTHS(0..1000)"
    if cmd == "fxmeter":
        return None if count == 1 and _parse_int(args[0], 0, 1) is not None else "fxmeter expects 0 or 1"
    if cmd == "fxclass":
        if count != 2 or args[0].lower() not in FX_CLASS_NAMES or _parse_int(args[1], 0, 1) is None:
            return "fxclass expects one of " + "/".join(sorted(FX_CLASS_NAMES)) + " and 0|1"
        return None
    if cmd == "look":
        return None if count == 1 and _parse_int(args[0], -HEADING_MAX, HEADING_MAX) is not None else (
            f"look expects heading in -{HEADING_MAX}..{HEADING_MAX}"
        )
    if cmd in ("snap", "shot", "soundfile"):
        if count != 1 or not _parse_label(args[0]):
            return f"{cmd} expects a label of 1..{SCRIPT_LABEL_MAX - 1} chars matching [A-Za-z0-9_.-]"
        return None
    if cmd == "name":
        if count != 1 or not _parse_name(args[0]):
            return f"name {args[0]!r} must be 1..{SCRIPT_NAME_MAX - 1} chars matching [a-z0-9-]" if count == 1 else (
                f"name expects one token of 1..{SCRIPT_NAME_MAX - 1} chars matching [a-z0-9-]"
            )
        return None
    if cmd == "cue":
        if count not in (1, 2) or not _parse_name(args[0]):
            return f"cue expects WORD(1..{SCRIPT_NAME_MAX - 1} [a-z0-9-]) [TEXT]"
        if count == 2 and (args[0] == "-" or not _CUE_TEXT_RE.fullmatch(args[1])):
            return f"cue text must be at most {SCRIPT_CUE_TEXT_MAX} chars matching [A-Za-z0-9 ,.-] (not for '-')"
        return None
    if cmd == "time":
        if count != 1 or ":" not in args[0]:
            return "time expects HH:MM (0..23:0..59)"
        hh, mm = args[0].split(":", 1)
        if _parse_int(hh, 0, 23) is None or _parse_int(mm, 0, 59) is None:
            return f"invalid time {args[0]!r}: expected HH:MM (0..23:0..59)"
        return None
    if cmd == "weather":
        return None if count == 1 and _parse_int(args[0], 0, WEATHER_MAX) is not None else (
            f"weather expects 0..{WEATHER_MAX}"
        )
    if cmd == "vlod":
        return None if count == 1 and _parse_int(args[0], VEHICLE_LOD_MIN, VEHICLE_LOD_MAX) is not None else (
            f"vlod expects {VEHICLE_LOD_MIN}..{VEHICLE_LOD_MAX}"
        )
    if cmd == "postfx":
        if count != 1 or args[0].lower() not in POST_FX_NAMES:
            return "postfx expects one of " + "/".join(sorted(POST_FX_NAMES))
        return None
    if cmd == "farlist":
        return None if count == 1 and _parse_int(args[0], 0, 2) is not None else "farlist expects 0, 1, or 2"
    if cmd == "haze":
        return None if count == 1 and _parse_int(args[0], -1, HAZE_PATCHES_MAX) is not None else (
            f"haze expects -1..{HAZE_PATCHES_MAX}"
        )
    if cmd == "density":
        ok = (
            count == 2
            and _parse_int(args[0], 0, 200) is not None
            and _parse_int(args[1], 0, 200) is not None
        )
        return None if ok else "density expects PEDS(0..200) CARS(0..200)"
    if cmd == "localight":
        ok = (
            count in (4, 5)
            and args[0].lower() in LOCAL_LIGHT_NAMES
            and all(_parse_int(args[i], -MAP_MAX, MAP_MAX) is not None for i in (1, 2, 3))
            and (count < 5 or _parse_int(args[4], 1, 500) is not None)
        )
        return None if ok else "localight expects point|spot|soft X Y Z [RADIUS(1..500)]"
    if cmd == "sweep":
        ok = (
            count in (3, 4)
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], 1, SWEEP_SPEED_MAX) is not None
            and (count < 4 or _parse_label(args[3]))
        )
        return None if ok else f"sweep expects X Y SPEED(1..{SWEEP_SPEED_MAX}) [LABEL]"
    if cmd == "sweepz":
        ok = (
            count in (4, 5)
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], -HEIGHT_MAX, HEIGHT_MAX) is not None
            and _parse_int(args[3], 1, SWEEP_SPEED_MAX) is not None
            and (count < 5 or _parse_label(args[4]))
        )
        return None if ok else f"sweepz expects X Y Z SPEED(1..{SWEEP_SPEED_MAX}) [LABEL]"
    if cmd == "fsprobe":
        ok = count == 0 or (count == 1 and _parse_int(args[0], 1, 128) is not None)
        return None if ok else "fsprobe expects optional COUNT(1..128)"
    if cmd == "heapfill":
        ok = (
            count in (1, 2)
            and _parse_int(args[0], 0, 65536) is not None
            and (count < 2 or _parse_int(args[1], 0, 1) is not None)
        )
        return None if ok else "heapfill expects KIB(0..65536) [0|1]"
    if cmd == "draw":
        if count != 2 or args[0].lower() not in PASS_NAMES or _parse_int(args[1], 0, 1) is None:
            return "draw expects PASS(" + "/".join(sorted(PASS_NAMES)) + ") 0|1"
        return None
    if cmd == "fill":
        return None if count == 1 and _parse_int(args[0], 0, FILL_MAX) is not None else f"fill expects 0..{FILL_MAX}"
    if cmd == "vprog":
        return None if count == 1 and _parse_int(args[0], 0, WORLD_PROGRAM_MAX) is not None else (
            f"vprog expects 0..{WORLD_PROGRAM_MAX}"
        )
    if cmd == "vpath":
        if count != 2:
            return "vpath expects PART VALUE"
        part = args[0].lower()
        val = _parse_int(args[1], 0, VERTEX_PATH_MAX)
        if part not in VERTEX_PATH_NAMES or val is None or not _valid_vpath_value(part, val):
            return f"invalid vpath stage or value: {args[0]} {args[1]}"
        return None
    if cmd == "greach":
        start = _parse_int(args[0], 0, GRASS_REACH_MAX) if count == 2 else None
        end = _parse_int(args[1], 0, GRASS_REACH_MAX) if count == 2 else None
        if start is None or end is None or (start >= end and (start != 0 or end != 0)):
            return f"greach expects START END in 0..{GRASS_REACH_MAX} with START < END or 0 0"
        return None
    if cmd == "vfx":
        if count != 2:
            return "vfx expects NAME VALUE"
        sub = args[0].lower()
        if sub == "wide":
            return None if _parse_int(args[1], 0, TOP_2D_MAX) is not None else f"vfx wide expects 0..{TOP_2D_MAX}"
        if sub == "bottom":
            return (
                None
                if _parse_bottom_arg(args[1])
                else "vfx bottom expects 0..6|full|split|panorama|off|sticks|old|old3ds|shoulders|shouldermap"
            )
        if sub == "tophud":
            return None if _parse_tophud_arg(args[1]) else "vfx tophud expects 0..2|auto|full|minimal"
        if sub not in VFX_NAMES or _parse_int(args[1], 0, 1) is None:
            return f"invalid vfx setting: {args[0]} {args[1]}"
        return None
    if cmd == "top2d":
        return None if count == 1 and _parse_int(args[0], 0, TOP_2D_MAX) is not None else f"top2d expects 0..{TOP_2D_MAX}"
    if cmd == "bottom":
        return None if count == 1 and _parse_bottom_arg(args[0]) else (
            "bottom expects 0..6|full|split|panorama|off|sticks|old|old3ds|shoulders|shouldermap"
        )
    if cmd == "tophud":
        return None if count == 1 and _parse_tophud_arg(args[0]) else "tophud expects 0..2|auto|full|minimal"
    if cmd == "stereo":
        ok = (
            count in (1, 2)
            and _parse_int(args[0], 0, 1) is not None
            and (count < 2 or _parse_int(args[1], 0, 100) is not None)
        )
        return None if ok else "stereo expects 0|1 [SLIDER(0..100)]"
    if cmd == "firetest":
        return None if count == 1 and args[0].lower() in FIRE_TEST_NAMES else (
            "firetest expects " + "|".join(sorted(FIRE_TEST_NAMES))
        )
    if cmd == "gyrolog":
        return None if count == 1 and _parse_int(args[0], 1, GYRO_CAPTURE_MAX_SECONDS) is not None else (
            f"gyrolog expects 1..{GYRO_CAPTURE_MAX_SECONDS}"
        )
    if cmd == "touch":
        if count == 1 and args[0] == "-":
            return None
        ok = count == 2 and _parse_int(args[0], 0, 319) is not None and _parse_int(args[1], 0, 239) is not None
        return None if ok else "touch expects '-' or X(0..319) Y(0..239)"
    if cmd == "aimheli":
        ok = (
            count in (1, 2)
            and _parse_int(args[0], 0, 1) is not None
            and (count < 2 or _parse_int(args[1], 0, AIM_TILT_MAX) is not None)
        )
        return None if ok else f"aimheli expects 0|1 [TILT(0..{AIM_TILT_MAX})]"
    if cmd == "drive":
        ok = (
            3 <= count <= 5
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], 1, DRIVE_SPEED_MAX) is not None
            and (count < 4 or _parse_label(args[3]))
            and (count < 5 or args[4].lower() == "leg")
        )
        return None if ok else f"drive expects X Y SPEED(1..{DRIVE_SPEED_MAX}) [LABEL [leg]]"
    if cmd == "roadblock":
        if count != 4:
            return "roadblock expects X1 Y1 X2 Y2"
        vals = [_parse_int(args[i], -MAP_MAX, MAP_MAX) for i in range(4)]
        if any(v is None for v in vals) or (vals[0] == vals[2] and vals[1] == vals[3]):
            return "roadblock expects two distinct map points X1 Y1 X2 Y2"
        return None
    if cmd == "mission":
        return None if count == 1 and _parse_int(args[0], 0, MISSION_MAX) is not None else (
            f"mission expects 0..{MISSION_MAX}"
        )
    if cmd == "missionkey":
        return None if count == 1 and _ASCII_ALNUM_RE.fullmatch(args[0]) else (
            "missionkey expects one ASCII letter or digit"
        )
    if cmd == "health":
        return None if count == 1 and _parse_int(args[0], 0, HEALTH_MAX) is not None else (
            f"health expects 0..{HEALTH_MAX}"
        )
    if cmd == "flameshare":
        return None if count == 1 and _parse_int(args[0], -1, FLAME_SHARE_MAX) is not None else (
            f"flameshare expects -1..{FLAME_SHARE_MAX}"
        )
    if cmd == "carfires":
        return None if count == 1 and _parse_int(args[0], 0, CAR_FIRES_MAX) is not None else (
            f"carfires expects 0..{CAR_FIRES_MAX}"
        )
    if cmd == "firesize":
        return None if count == 1 and _parse_int(args[0], 1, 3) is not None else "firesize expects 1..3"
    if cmd == "respawn":
        return None if count == 1 and args[0] in ("died", "arrested") else "respawn expects 'died' or 'arrested'"
    if cmd == "counters":
        ok = (
            count in (1, 2)
            and _parse_int(args[0], 0, COUNTERS_MAX) is not None
            and (count < 2 or _parse_int(args[1], 0, 1) is not None)
        )
        return None if ok else f"counters expects COUNT(0..{COUNTERS_MAX}) [0|1]"
    if cmd == "shopmenu":
        rows = _parse_int(args[0], 0, SHOP_ROWS_MAX) if count >= 1 else None
        if rows is None:
            return f"shopmenu expects ROWS(0..{SHOP_ROWS_MAX}) ..."
        if rows == 0:
            return None if count == 1 else "shopmenu 0 takes no extra arguments"
        ok = (
            count in (2, 3)
            and _parse_int(args[1], 0, SHOP_LINES_MAX) is not None
            and (count < 3 or _parse_int(args[2], 0, SHOP_PRICE_MAX) is not None)
        )
        return None if ok else f"shopmenu expects ROWS LINES(0..{SHOP_LINES_MAX}) [PRICE(0..{SHOP_PRICE_MAX})]"
    if cmd == "molotov":
        ok = (
            count == 3
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], -HEIGHT_MAX, INTERIOR_HEIGHT_MAX) is not None
        )
        return None if ok else "molotov expects X Y Z"
    if cmd == "place":
        ok = (
            count == 4
            and _parse_int(args[0], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[1], -MAP_MAX, MAP_MAX) is not None
            and _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None
            and _parse_int(args[3], -HEIGHT_MAX, INTERIOR_HEIGHT_MAX) is not None
        )
        return None if ok else "place expects X Y H Z"
    if cmd == "gyrorate":
        ok = count == 3 and all(_parse_int(args[i], -GYRO_RATE_MAX, GYRO_RATE_MAX) is not None for i in range(3))
        return None if ok else f"gyrorate expects X Y Z in -{GYRO_RATE_MAX}..{GYRO_RATE_MAX}"
    if cmd == "locktest":
        if count == 1 and (args[0].lower() == "clear" or _parse_int(args[0], 0, GYRO_LOCK_BREAK_MAX) is not None):
            return None
        return f"locktest expects 'clear' or 0..{GYRO_LOCK_BREAK_MAX}"
    if cmd == "gyroaim":
        return None if count == 1 and _parse_int(args[0], 0, GYRO_AIM_MAX) is not None else (
            f"gyroaim expects 0..{GYRO_AIM_MAX}"
        )
    if cmd == "sens":
        return None if count == 1 and _parse_int(args[0], CSTICK_SENS_MIN, CSTICK_SENS_MAX) is not None else (
            f"sens expects {CSTICK_SENS_MIN}..{CSTICK_SENS_MAX}"
        )
    if cmd == "driveby":
        return None if count == 1 and _parse_int(args[0], 0, 9) is not None else "driveby expects 0..9"
    if cmd == "vehcam":
        return None if count == 1 and _parse_int(args[0], 0, VEHICLE_CAMERA_MAX) is not None else (
            f"vehcam expects 0..{VEHICLE_CAMERA_MAX}"
        )
    if cmd == "weapon":
        return None if count == 1 and _parse_int(args[0], 0, WEAPON_MAX) is not None else f"weapon expects 0..{WEAPON_MAX}"
    if cmd in ("loadsave", "savegame"):
        return None if count == 1 and _parse_int(args[0], 1, SAVE_SLOTS) is not None else (
            f"{cmd} expects SLOT(1..{SAVE_SLOTS})"
        )
    if cmd == "restart":
        if count == 1 and (args[0].lower() == "new" or _parse_int(args[0], 1, SAVE_SLOTS) is not None):
            return None
        return f"restart expects 'new' or SLOT(1..{SAVE_SLOTS})"
    if cmd == "loadevent":
        ok = (
            count == 3
            and _parse_int(args[0], 1, LOAD_NUMBER_MAX) is not None
            and _parse_int(args[1], 1, LOAD_READ_MAX) is not None
            and args[2].lower() in ("close", "home")
        )
        return None if ok else f"loadevent expects LOAD(1..{LOAD_NUMBER_MAX}) READ(1..{LOAD_READ_MAX}) close|home"
    if cmd == "closegame":
        ok = (
            count == 2
            and args[0].lower() in CLOSE_PLACE_NAMES
            and _parse_int(args[1], 1, LOAD_READ_MAX) is not None
        )
        return None if ok else "closegame expects menu|play|frame|wait READ"
    if cmd == "homevisit":
        return None if count == 1 and _parse_int(args[0], 1, HOME_VISIT_MS_MAX) is not None else (
            f"homevisit expects MS(1..{HOME_VISIT_MS_MAX})"
        )
    if cmd == "camfrom":
        return None if count == 3 and _parse_camera_point(args) is not None else "camfrom expects X Y Z"
    if cmd == "camlook":
        if count == 1 and args[0].lower() == "player":
            return None
        return None if count == 3 and _parse_camera_point(args) is not None else "camlook expects 'player' or X Y Z"
    if cmd == "campath":
        ok = (
            count in (4, 5)
            and _parse_camera_point(args) is not None
            and _parse_int(args[3], 1, CAMERA_MS_MAX) is not None
            and (count < 5 or args[4].lower() == "ease")
        )
        return None if ok else f"campath expects X Y Z MS(1..{CAMERA_MS_MAX}) [ease]"
    if cmd == "camtrack":
        if count != 4 or _parse_int(args[3], 1, CAMERA_MS_MAX) is None:
            return f"camtrack expects RIGHT FRONT UP MS(1..{CAMERA_MS_MAX})"
        coords = [_parse_metres(args[i], -CAMERA_REACH_MAX, CAMERA_REACH_MAX) for i in range(3)]
        if any(v is None for v in coords) or coords == [0, 0, 0]:
            return "camtrack expects a non-zero offset RIGHT FRONT UP"
        return None
    if cmd == "camorbit":
        period = _parse_int(args[2], -CAMERA_MS_MAX, CAMERA_MS_MAX) if count in (4, 5) else None
        ok = (
            count in (4, 5)
            and _parse_metres(args[0], 1, CAMERA_REACH_MAX) is not None
            and _parse_metres(args[1], -CAMERA_REACH_MAX, CAMERA_REACH_MAX) is not None
            and period is not None
            and abs(period) >= CAMERA_PERIOD_MIN
            and _parse_int(args[3], 1, CAMERA_MS_MAX) is not None
            and (count < 5 or _parse_int(args[4], -HEADING_MAX, HEADING_MAX) is not None)
        )
        return None if ok else "camorbit expects RADIUS HEIGHT PERIOD MS [START]"
    if cmd == "camoff":
        ok = count == 0 or (count == 1 and args[0].lower() == "ease")
        return None if ok else "camoff expects optional 'ease'"
    if cmd == "clothes":
        ok = (
            count == 3
            and args[0].lower() in CLOTHES_PART_NAMES
            and bool(_TEXTURE_NAME_RE.fullmatch(args[1]))
            and _parse_label(args[2])
        )
        return None if ok else "clothes expects PART TEXTURE MODEL"
    if cmd == "body":
        ok = (
            count == 2
            and _parse_int(args[0], 0, BODY_STAT_MAX) is not None
            and _parse_int(args[1], 0, BODY_STAT_MAX) is not None
        )
        return None if ok else f"body expects FAT(0..{BODY_STAT_MAX}) MUSCLE(0..{BODY_STAT_MAX})"
    if cmd == "vehicle":
        ok = (
            3 <= count <= 5
            and _parse_label(args[0])
            and _parse_place(args[1])
            and _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None
            and (count < 4 or _parse_int(args[3], 0, VEHICLE_SPEED_MAX) is not None)
            and (count < 5 or _parse_int(args[4], -1, VEHICLE_EXTRA_MAX) is not None)
        )
        return None if ok else f"vehicle expects MODEL X,Y[,Z] H [SPEED(0..{VEHICLE_SPEED_MAX}) [EXTRA(-1..{VEHICLE_EXTRA_MAX})]]"
    if cmd == "train":
        ok = (
            3 <= count <= 4
            and args[0].lower() in TRAIN_KIND_NAMES
            and _parse_place(args[1])
            and _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None
            and (count < 4 or _parse_int(args[3], 0, TRAIN_SPEED_MAX) is not None)
        )
        return None if ok else f"train expects passenger|freight X,Y[,Z] H [SPEED(0..{TRAIN_SPEED_MAX})]"
    if cmd == "cutscene":
        ok = (
            count in (1, 2)
            and bool(_CUTSCENE_NAME_RE.fullmatch(args[0]))
            and (count < 2 or _parse_int(args[1], 0, CUTSCENE_AREA_MAX) is not None)
        )
        return None if ok else f"cutscene expects NAME(1..{CUTSCENE_NAME_MAX - 1}) [AREA(0..{CUTSCENE_AREA_MAX})]"
    if cmd == "hud":
        if count not in (1, 2):
            return "hud expects 0 [texts|all] or 1"
        shown = _parse_int(args[0], 0, 1)
        if shown is None:
            return "hud expects 0 [texts|all] or 1"
        if count == 2 and (shown != 0 or args[1].lower() not in ("texts", "all")):
            return "hud second argument requires 0 and must be 'texts' or 'all'"
        return None
    if cmd == "rhythm":
        if count not in (1, 2, 3):
            return "rhythm expects 0|1 [MISS(0..100) [dpad]]"
        on = _parse_int(args[0], 0, 1)
        if on is None:
            return "rhythm expects 0|1 [MISS(0..100) [dpad]]"
        if count > 1 and (not on or _parse_int(args[1], 0, 100) is None):
            return "rhythm MISS requires 1 and integer in 0..100"
        if count > 2 and args[2] != "dpad":
            return "rhythm third argument must be 'dpad'"
        return None
    if cmd == "rhythmscore":
        return None if count == 1 and _parse_int(args[0], 1, MISSION_VALUE_MAX) is not None else (
            f"rhythmscore expects MIN(1..{MISSION_VALUE_MAX})"
        )
    if cmd == "chase":
        if count == 1 and args[0] == "-":
            return None
        ok = (
            count == 4
            and _parse_label(args[0])
            and args[0] != "-"
            and _parse_int(args[1], -CHASE_RIGHT_MAX, CHASE_RIGHT_MAX) is not None
            and _parse_int(args[2], -CHASE_FRONT_MAX, CHASE_FRONT_MAX) is not None
            and _parse_int(args[3], 1, CHASE_SPEED_MAX) is not None
        )
        return None if ok else "chase expects '-' or TARGET RIGHT FRONT SPEED"
    if cmd in ("mvar", "await"):
        min_args = 2 if cmd == "await" else 1
        ok = (
            min_args <= count <= 2
            and _parse_mission_var(args[0])
            and (count < 2 or _parse_int(args[1], -MISSION_VALUE_MAX, MISSION_VALUE_MAX) is not None)
        )
        return None if ok else f"{cmd} expects gN|lN {'VALUE' if cmd == 'await' else '[VALUE]'}"
    if cmd == "aimjet":
        return None if count == 1 and _parse_int(args[0], 0, AIM_JET_RANGE_MAX) is not None else (
            f"aimjet expects RANGE(0..{AIM_JET_RANGE_MAX})"
        )
    if cmd == "airstart":
        ok = (
            count == 5
            and _parse_flight_place(args)
            and _parse_int(args[3], -HEADING_MAX, HEADING_MAX) is not None
            and _parse_int(args[4], 0, FLIGHT_SPEED_MAX) is not None
        )
        return None if ok else f"airstart expects X Y Z H SPEED(0..{FLIGHT_SPEED_MAX})"
    if cmd == "fly":
        if count == 1 and args[0] == "-":
            return None
        ok = count == 4 and _parse_flight_place(args) and _parse_int(args[3], 1, FLIGHT_SPEED_MAX) is not None
        return None if ok else f"fly expects '-' or X Y Z SPEED(1..{FLIGHT_SPEED_MAX})"
    if cmd == "aimgyro":
        if count == 1 and args[0] == "-":
            return None
        foes = count > 0 and args[0].lower() == "foes"
        last = 1 if foes else 3
        if count not in (last, last + 1):
            return "aimgyro expects '-', 'foes [SPEED]', or 'X Y Z [SPEED]'"
        if not foes and _parse_camera_point(args) is None:
            return "aimgyro expects valid map coordinates X Y Z"
        if count > last and _parse_int(args[last], 1, AIM_GYRO_SPEED_MAX) is None:
            return f"aimgyro SPEED must be in 1..{AIM_GYRO_SPEED_MAX}"
        return None
    if cmd == "parked":
        ok = (
            count == 3
            and _parse_label(args[0])
            and _parse_place(args[1])
            and _parse_int(args[2], -HEADING_MAX, HEADING_MAX) is not None
        )
        return None if ok else "parked expects MODEL X,Y[,Z] H"
    if cmd == "probe":
        ok = (
            count in (1, 2)
            and args[0].lower() in PROBE_KIND_NAMES
            and (count < 2 or _parse_label(args[1]))
        )
        return None if ok else "probe expects " + "|".join(sorted(PROBE_KIND_NAMES)) + " [LABEL]"
    return f"unknown command {cmd!r}"


def _iter_parsed_lines(text: str):
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    for lineno, raw in enumerate(lines, 1):
        yield lineno, raw


def validate_script_text(
    text: str,
    *,
    require_exit: bool = False,
    max_text: int = DEFAULT_MAX_TEXT,
    max_steps: int = SCRIPT_MAX_STEPS,
    max_line: int = DEFAULT_MAX_LINE,
) -> list[str]:
    """Validate script content and return a list of human-readable errors."""
    errors: list[str] = []
    if "\x00" in text:
        errors.append("script contains a NUL byte")
        return errors
    encoded_len = len(text.encode("utf-8"))
    if encoded_len > max_text:
        errors.append(f"script has {encoded_len} bytes; maximum is {max_text}")
    steps = 0
    prev_time: Optional[int] = None
    has_exit = False
    for lineno, raw in _iter_parsed_lines(text):
        line_bytes = len(raw.encode("utf-8"))
        if line_bytes > max_line:
            errors.append(f"line {lineno}: {line_bytes} bytes exceeds maximum line length {max_line}")
            continue
        fields, tok_error = _tokenize_line(raw)
        if tok_error is not None:
            errors.append(f"line {lineno}: {tok_error}")
            continue
        assert fields is not None
        if not fields:
            continue
        if len(fields) < MIN_FIELDS:
            errors.append(f"line {lineno}: expected timestamp and command or buttons")
            continue
        timestamp = _parse_int(fields[0], 0, TIME_MAX)
        if timestamp is None:
            errors.append(f"line {lineno}: invalid timestamp {fields[0]!r} (expected integer in 0..{TIME_MAX})")
            continue
        if prev_time is not None and timestamp <= prev_time:
            errors.append(f"line {lineno}: timestamp {timestamp} must be strictly greater than {prev_time}")
        prev_time = timestamp
        action = fields[1].lower()
        if action in COMMANDS:
            cmd_error = _validate_command(action, fields[2:])
            if cmd_error is not None:
                errors.append(f"line {lineno}: {cmd_error}")
            if steps > 0 and action == "loadsave":
                errors.append(f"line {lineno}: loadsave is only allowed as the first step")
            if action in TERMINAL_EXIT_COMMANDS:
                has_exit = True
        else:
            if len(fields) > 6:
                errors.append(f"line {lineno}: unknown command {fields[1]!r} (button lines take at most 6 fields)")
            else:
                btn_error = _parse_buttons(fields[1])
                if btn_error is not None:
                    errors.append(f"line {lineno}: unknown command or {btn_error}: {fields[1]!r}")
                else:
                    idx = 2
                    if len(fields) > 2 and fields[2].startswith("@"):
                        parts = fields[2][1:].split(",")
                        if (
                            len(parts) != 2
                            or _parse_int(parts[0], -MAP_MAX, MAP_MAX) is None
                            or _parse_int(parts[1], -MAP_MAX, MAP_MAX) is None
                        ):
                            errors.append(f"line {lineno}: invalid steering target {fields[2]!r} (expected @X,Y)")
                        idx = 3
                    for axis_field in fields[idx:]:
                        if _parse_int(axis_field, -STICK_MAX, STICK_MAX) is None:
                            errors.append(
                                f"line {lineno}: invalid stick axis {axis_field!r} (expected -{STICK_MAX}..{STICK_MAX})"
                            )
                            break
        steps += 1
        if steps > max_steps:
            errors.append(f"line {lineno}: exceeds maximum of {max_steps} steps")
            break
    if steps == 0 and not errors:
        errors.append("script has 0 steps (empty or comments only)")
    if require_exit and steps > 0 and not has_exit:
        errors.append("script has no terminal exit command (quit or closegame)")
    return errors


def script_has_terminal_exit(text: str) -> bool:
    """Return True when any valid step invokes quit or closegame."""
    for _, raw in _iter_parsed_lines(text):
        fields, err = _tokenize_line(raw)
        if err is not None or not fields or len(fields) < 2:
            continue
        if fields[1].lower() in TERMINAL_EXIT_COMMANDS:
            return True
    return False


def script_loadsave_slot(text: str) -> Optional[int]:
    """Return the 1..8 slot when the first step is loadsave, otherwise None."""
    for _, raw in _iter_parsed_lines(text):
        fields, err = _tokenize_line(raw)
        if err is not None or not fields:
            continue
        if len(fields) == 3 and fields[1].lower() == "loadsave":
            return _parse_int(fields[2], 1, SAVE_SLOTS)
        return None
    return None


def script_savegame_slots(text: str) -> set[int]:
    """Return all 1..8 save slots written by savegame steps in a script."""
    slots: set[int] = set()
    for _, raw in _iter_parsed_lines(text):
        fields, err = _tokenize_line(raw)
        if err is not None or not fields:
            continue
        if len(fields) == 3 and fields[1].lower() == "savegame":
            slot = _parse_int(fields[2], 1, SAVE_SLOTS)
            if slot is not None:
                slots.add(slot)
    return slots


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Validate 3DS test input script files.")
    parser.add_argument("--require-exit", action="store_true", help="require quit or closegame")
    parser.add_argument("--max-text", type=int, default=DEFAULT_MAX_TEXT, help="maximum script byte size")
    parser.add_argument("--max-steps", type=int, default=SCRIPT_MAX_STEPS, help="maximum script step count")
    parser.add_argument("files", nargs="+", type=Path, help="input script file paths")
    options = parser.parse_args(argv)
    failed = False
    for path in options.files:
        try:
            raw = path.read_bytes()
        except OSError as error:
            print(f"{path}: {error.strerror or error}", file=sys.stderr)
            failed = True
            continue
        if b"\x00" in raw:
            print(f"{path}: script contains a NUL byte", file=sys.stderr)
            failed = True
            continue
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError as error:
            print(f"{path}: invalid UTF-8: {error}", file=sys.stderr)
            failed = True
            continue
        errors = validate_script_text(
            text,
            require_exit=options.require_exit,
            max_text=options.max_text,
            max_steps=options.max_steps,
        )
        if errors:
            for message in errors:
                print(f"{path}: {message}", file=sys.stderr)
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
