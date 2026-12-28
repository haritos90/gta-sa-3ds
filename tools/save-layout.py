#!/usr/bin/env python3
"""Writes src/Game/SaveLoad/SaveLayout.cpp, the save format's layout checks (#5854).

A save is PC 1.0's 32-bit file on every build (CONTRIBUTING, "Saves stay PC's"). The structures the save code writes
whole (SaveDataToWorkBuffer(&x, sizeof(x)), savegame_overlay.cpp and GenericGameStorage_overlap.cpp) are listed in
ROOTS below. For each of them, and for each structure they hold, SaveLayout.cpp gets:

- a static_assert of its size and of every member's offset and size, which every build checks as it compiles (Windows
  x86 and x64 by MSVC, the Linux and macOS ports by clang or gcc);
- for a bit-field, a line of CheckSaveLayoutBits()'s table: the byte and bits it takes, which the save round trip
  (CGenericGameStorage::RunSaveRoundTrip, `gta_sa --save-roundtrip`) tests when it starts, as no compiler can check
  a bit-field's place at compile time.

The numbers are PC's: the layouts clang works out for the i386 port (-fdump-record-layouts, the members and bits)
and the sizes and offsets it evaluates, with no member that MSVC's x86 layout would place otherwise (no 8-byte member,
no bit-fields of mixed types in one unit: --check-ms compiles the same with -mms-bitfields -malign-double and fails if
anything differs). The Windows builds then hold MSVC's own layout to them.

usage (from the repository's root, with a configured i386 Linux build's compile_commands.json):
  python3 tools/save-layout.py --build build/linux [--check-ms]     # writes src/Game/SaveLoad/SaveLayout.cpp
  python3 tools/save-layout.py --build build/linux --check           # fails if the file isn't what it would write

Run it after changing a saved structure on purpose (a change of PC's format, which no save of PC's would load), never
to make a failing check pass: a failing check is a save broken.
"""
import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "Game", "SaveLoad", "SaveLayout.cpp")
UNIT = os.path.join(ROOT, "src", "Game", "SaveLoad", "savegame_overlay.cpp")

# what the save code writes whole, with where (the structures they hold are added as they're found)
ROOTS = [
    ("CSimpleVariablesSaveStructure", "BLOCK_SIMPLE_VARIABLES (GenericSave)"),
    ("SYSTEMTIME", "CSimpleVariablesSaveStructure::m_SaveTime"),
    ("CRunningScriptSerialize", "CTheScripts::Save, each running script"),
    ("script_brain_struct", "CTheScripts::Save"),
    ("connect_lods_objects", "CTheScripts::Save"),
    ("anim_group_attached_to_char", "CTheScripts::Save"),
    ("CPedSaveStructure", "CPed::Save (BLOCK_POOLS)"),
    ("CPlayerPedDataSaveStructure", "CPlayerPed::Save (BLOCK_POOLS)"),
    ("CVehicleSaveStructure", "CVehicle::Save (BLOCK_POOLS)"),
    ("CDamageManager", "CAutomobile::Save (BLOCK_POOLS)"),
    ("CObjectSaveStructure", "CObject::Save (BLOCK_POOLS)"),
    ("CStoredCar", "CGarages::Save"),
    ("CSaveGarage", "CGarages::Save"),
    ("CNodesSwitchedOnOrOff", "CPathFind::Save"),
    ("CPickupSerialize", "CPickups::Save"),
    ("sRadarTraceSerialize", "CRadar::Save"),
    ("CZone", "CTheZones::Save"),
    ("CZoneInfo", "CTheZones::Save"),
    ("CGangInfo", "CGangs::Save"),
    ("CCarGenerator", "CTheCarGenerators::Save"),
    ("TSpecialPlate", "CTheCarGenerators::Save"),
    ("CPlayerInfoSaveStructure", "CPlayerInfo::Save"),
    ("CSetPiece", "CSetPieces::Save"),
    ("CGangWarsSaveStructure", "CGangWars::Save"),
    ("CStuntJump", "CStuntJumpManager::Save"),
    ("C3dMarkers::user3dMarkers", "C3dMarkers::SaveUser3dMarkers"),
]

# records whose members aren't checked one by one: a base of a saved structure that is PC's own and has nothing of
# the save's (none yet)
OPAQUE = set()

LINE = re.compile(r"^\s*(\d+)(?::(\d+)-(\d+))? \|( *)(.*?)\s*$")


def compile_command(build):
    entries = json.load(open(os.path.join(build, "compile_commands.json")))
    for e in entries:
        if os.path.realpath(e["file"]) == os.path.realpath(UNIT) or e["file"].endswith("SaveLoad/savegame_overlay.cpp"):
            args = e.get("arguments") or shlex.split(e["command"])
            out = []
            skip = False
            for a in args:
                if skip:
                    skip = False
                    continue
                if a in ("-o", "-c"):
                    skip = True
                    continue
                if a.endswith("savegame_overlay.cpp") or a.startswith("-O") or a == "-g" or a.startswith("-W"):
                    continue
                out.append(a)
            return out
    sys.exit("no savegame_overlay.cpp in %s/compile_commands.json" % build)


def probe_source(extra):
    # savegame_overlay.cpp's own includes, so every saved structure is complete as it is there
    includes = [l for l in open(UNIT, encoding="utf-8") if l.startswith("#include")]
    fixed = []
    for l in includes:
        m = re.match(r'#include "(.*)"', l)
        if m:
            fixed.append('#include "%s"\n' % os.path.normpath(os.path.join(os.path.dirname(UNIT), m.group(1))))
        else:
            fixed.append(l)
    return "".join(fixed) + "#undef static_assert\n" + extra


def run_clang(cmd, source, flags):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "probe.cpp")
        open(path, "w").write(source)
        args = list(cmd) + flags + ["-w", "-fsyntax-only", "-ferror-limit=0", path]
        r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=ROOT)
        return r.stdout


def parse_layouts(text):
    """{record name: [(offset, bit range or None, depth, decl)]} from -fdump-record-layouts' output"""
    records = {}
    for block in text.split("*** Dumping AST Record Layout")[1:]:
        lines = []
        for l in block.splitlines():
            m = LINE.match(l)
            if m:
                lines.append(m)
        if not lines:
            continue
        head = lines[0].group(5)
        name = re.sub(r"^(class|struct|union) ", "", head)
        rows = []
        for m in lines[1:]:
            bits = (int(m.group(2)), int(m.group(3))) if m.group(2) is not None else None
            rows.append((int(m.group(1)), bits, len(m.group(4)) // 2, m.group(5)))
        records.setdefault(name, rows)
    return records


def split_decl(decl):
    """'UInt8[10] aGangStrengths' -> ('UInt8[10]', 'aGangStrengths')"""
    t, _, n = decl.rpartition(" ")
    return t.strip(), n


def element_record(t, records):
    t = re.sub(r"\[\d+\]", "", t).strip()
    t = re.sub(r"^(class|struct|union|enum) ", "", t)
    return t if t in records else None


def resolve(name, records):
    # a typedef's name to its record's (SYSTEMTIME is struct _SYSTEMTIME)
    if name in records:
        return name
    if "_" + name in records:
        return "_" + name
    sys.exit("no layout for %s: is it in savegame_overlay.cpp's headers?" % name)


def unnamed(t):
    return "(anonymous at" in t or "(unnamed at" in t


def walk(rows, start, depth, prefix, out):
    """the members of the record whose rows begin at start, at depth: (offset, bits, type, path); an anonymous union
    or struct's members are the record's own, an unnamed struct's member's are reached through it (a.b)"""
    i = start
    while i < len(rows):
        off, bits, d, decl = rows[i]
        if d < depth:
            break
        if d > depth:
            i += 1
            continue
        if decl.endswith("(base)") or decl.endswith("(primary base)"):
            out.append((off, None, decl.rsplit(" (", 1)[0], None))
        elif "(vtable pointer)" in decl:
            sys.exit("a saved structure has a vtable")
        elif unnamed(decl) and decl.rstrip().endswith(")"):
            # an anonymous union or struct: its members are this record's
            walk(rows, i + 1, depth + 1, prefix, out)
        elif unnamed(decl):
            t, n = split_decl(decl)
            out.append((off, None, None, prefix + n))  # the member itself (its type has no name to check apart)
            walk(rows, i + 1, depth + 1, prefix + n + ".", out)
        else:
            t, n = split_decl(decl)
            out.append((off, bits, t, prefix + n))
        i += 1
    return out


def members(records, r):
    return walk(records[r], 0, 1, "", [])


def collect(records):
    order = []
    todo = [resolve(r, records) for r, _ in ROOTS]
    while todo:
        r = todo.pop(0)
        if r in order:
            continue
        if r not in records:
            sys.exit("no layout for %s" % r)
        order.append(r)
        if r in OPAQUE:
            continue
        for off, bits, t, n in members(records, r):
            if n is None:
                todo.append(re.sub(r"^(class|struct|union) ", "", t))
                continue
            e = element_record(t, records) if t else None
            if e:
                todo.append(e)
    return order


def spell(record):
    return record


def evaluate(cmd, flags, exprs):
    """each expression's value, from clang's notes on static_asserts that fail"""
    lines = []
    for i, e in enumerate(exprs):
        lines.append("static_assert((%s) == 0x7fffffff, \"probe %d\");" % (e, i))
    # in CSaveLayoutCheck's member function, as SaveLayout.cpp has them, for the structures' private members
    src = probe_source("void CSaveLayoutCheck::CheckSizesAndOffsets()\n{\n" + "\n".join(lines) + "\n}\n")
    base = src.count("\n") - len(lines)  # the first probe's line
    out = run_clang(cmd, src, flags + ["-std=gnu++17"])
    values = {}
    errors = []
    cur = None
    for l in out.splitlines():
        m = re.search(r"probe\.cpp:(\d+):\d+: error: (.*)", l)
        if m:
            cur = int(m.group(1)) - base
            if "static assertion failed" not in m.group(2):
                errors.append("%s: %s" % (exprs[cur] if 0 <= cur < len(exprs) else "?", m.group(2)))
            continue
        m = re.search(r"note: expression evaluates to '(\d+) == 2147483647'", l)
        if m and cur is not None:
            values[cur] = int(m.group(1))
    if errors:
        sys.exit("\n".join(errors))
    missing = [exprs[i] for i in range(len(exprs)) if i not in values]
    if missing:
        sys.exit("no value for: " + ", ".join(missing[:5]) + "\n" + out[-3000:])
    return [values[i] for i in range(len(exprs))]


def generate(build, check_ms):
    cmd = compile_command(build)
    sizes = "\n".join("int probe_size_%d = sizeof(%s);" % (i, r) for i, (r, _) in enumerate(ROOTS))
    dump = run_clang(cmd, probe_source(sizes + "\n"), ["-Xclang", "-fdump-record-layouts"])
    records = parse_layouts(dump)
    if check_ms:
        ms = parse_layouts(run_clang(cmd, probe_source(sizes + "\n"),
                                     ["-mms-bitfields", "-malign-double", "-Xclang", "-fdump-record-layouts"]))
    order = collect(records)
    if check_ms:
        bad = [r for r in order if ms.get(r) != records[r]]
        if bad:
            sys.exit("MSVC's x86 layout would differ for: " + ", ".join(bad))

    asserts = []  # (record, expression, None)
    bitrows = []
    for r in order:
        s = spell(r)
        asserts.append((r, "sizeof(%s)" % s, None))
        if r in OPAQUE:
            continue
        for off, bits, t, n in members(records, r):
            if n is None:
                continue  # a base: checked as a structure of its own
            if bits is None:
                asserts.append((r, "offsetof(%s, %s)" % (s, n), None))
                asserts.append((r, "sizeof(((%s *)0)->%s)" % (s, n), None))
            else:
                bitrows.append((r, s, n, t, off, bits))
    values = evaluate(cmd, [], [e for _, e, _ in asserts])

    out = []
    out.append("// Written by tools/save-layout.py (#5854): don't edit. The save format's layout, PC 1.0's 32-bit one, which")
    out.append("// every build must keep so that saves move between PC's exe, every sa_modern release and every platform")
    out.append("// (CONTRIBUTING, \"Saves stay PC's\"). A check failing here is a save broken: put the structure back. Only a change")
    out.append("// of PC's format on purpose runs the tool again (docs/saves.md).")
    out.append("#include \"GenericGameStorage.h\"")
    for l in open(UNIT, encoding="utf-8"):
        if l.startswith("#include") and "GenericGameStorage.h" not in l:
            out.append(l.rstrip("\n"))
    for h in ("<stddef.h>", "<stdio.h>", "<string.h>"):
        if "#include %s" % h not in out:
            out.append("#include %s" % h)
    out.append("")
    out.append("// offsetof on a class with constructors (most here) is conditionally supported; every compiler the builds use")
    out.append("// supports it for these, which have no virtual functions or virtual bases (the tool checks)")
    out.append("#if defined(__clang__) || defined(__GNUC__)")
    out.append("#pragma GCC diagnostic ignored \"-Winvalid-offsetof\"")
    out.append("#endif")
    out.append("#define SAVE_LAYOUT(x, n) static_assert((x) == (n), \"save layout: \" #x \" is \" #n \" in PC's saves\")")
    largest = max(v for (r, e, _), v in zip(asserts, values) if e == "sizeof(%s)" % spell(r))
    out.append("#define SAVE_LAYOUT_LARGEST 0x%x  // the largest structure's size" % largest)
    out.append("")
    out.append("// never called: the static_asserts are in a member function, which the structures with private members befriend")
    out.append("void CSaveLayoutCheck::CheckSizesAndOffsets()")
    out.append("{")
    where = dict((resolve(r, records), w) for r, w in ROOTS)
    cur = None
    for (r, e, _), v in zip(asserts, values):
        if r != cur:
            if cur is not None:
                out.append("")
            out.append("    // %s%s" % (r, ": " + where[r] if r in where else ": held by a saved structure"))
            cur = r
        out.append("    SAVE_LAYOUT(%s, 0x%x);" % (e, v))
    out.append("}")
    out.append("")
    out.append("// the bit-fields: the byte (from the structure's start) and the bits of it each takes, lowest first, as PC's")
    out.append("// layout has them")
    out.append("namespace")
    out.append("{")
    out.append("struct SaveBitField")
    out.append("{")
    out.append("    const char *Name;")
    out.append("    int Size;  // the structure's")
    out.append("    int Byte, FirstBit, LastBit;")
    out.append("};")
    out.append("")
    out.append("const SaveBitField SaveBitFields[] = {")
    for i, (r, s_, n, t, off, (lo, hi)) in enumerate(bitrows):
        out.append("    {\"%s::%s\", sizeof(%s), %d, %d, %d}," % (r, n, s_, off, lo, hi))
    out.append("};")
    out.append("}  // namespace")
    out.append("")
    out.append("// field i of SaveBitFields set to 0 in the structure at pStructure")
    out.append("void CSaveLayoutCheck::ClearBitField(int Field, void *pStructure)")
    out.append("{")
    out.append("    switch (Field)")
    out.append("    {")
    for i, (r, s_, n, t, off, (lo, hi)) in enumerate(bitrows):
        out.append("    case %d:" % i)
        out.append("        ((%s *)pStructure)->%s = 0;" % (s_, n))
        out.append("        break;")
    out.append("    }")
    out.append("}")
    out.append("")
    out.append("// each bit-field set to 0 in a structure of ones must clear its bits and only them: the number that don't")
    out.append("int CSaveLayoutCheck::CheckBits()")
    out.append("{")
    out.append("    int failed = 0;")
    out.append("    for (int i = 0; i < (int)(sizeof(SaveBitFields) / sizeof(SaveBitFields[0])); i++)")
    out.append("    {")
    out.append("        const SaveBitField &f = SaveBitFields[i];")
    out.append("        unsigned char bytes[SAVE_LAYOUT_LARGEST];")
    out.append("        memset(bytes, 0xff, sizeof(bytes));")
    out.append("        ClearBitField(i, bytes);")
    out.append("        for (int b = 0; b < f.Size; b++)")
    out.append("        {")
    out.append("            unsigned char want = 0xff;")
    out.append("            for (int bit = 0; bit < 8; bit++)")
    out.append("            {")
    out.append("                int at = b * 8 + bit;")
    out.append("                if (at >= f.Byte * 8 + f.FirstBit && at <= f.Byte * 8 + f.LastBit)")
    out.append("                    want &= (unsigned char)~(1 << bit);")
    out.append("            }")
    out.append("            if (bytes[b] != want)")
    out.append("            {")
    out.append("                fprintf(stderr, \"save layout: %s isn't at byte %d, bits %d-%d (byte %d is %02x, not %02x)\\n\", f.Name,")
    out.append("                        f.Byte, f.FirstBit, f.LastBit, b, bytes[b], want);")
    out.append("                failed++;")
    out.append("                break;")
    out.append("            }")
    out.append("        }")
    out.append("    }")
    out.append("    return failed;")
    out.append("}")
    return "\n".join(out) + "\n", len(asserts), len(bitrows), order


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--build", required=True, help="a configured i386 Linux port build (its compile_commands.json)")
    a.add_argument("--check", action="store_true", help="fail if SaveLayout.cpp isn't what the tool writes")
    a.add_argument("--check-ms", action="store_true", help="also check that MSVC's x86 layout rules agree")
    args = a.parse_args()
    text, n, bits, order = generate(args.build, args.check_ms)
    if args.check:
        if not os.path.exists(OUT) or open(OUT).read() != text:
            sys.exit("src/Game/SaveLoad/SaveLayout.cpp isn't what tools/save-layout.py writes")
        print("matches")
        return
    open(OUT, "w").write(text)
    print("%s: %d structures, %d checks, %d bit-fields" % (os.path.relpath(OUT, ROOT), len(order), n, bits))


if __name__ == "__main__":
    main()
