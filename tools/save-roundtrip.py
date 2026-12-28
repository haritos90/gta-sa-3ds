#!/usr/bin/env python3
"""The save format's round trip (#5854, docs/saves.md): saves made by our own builds, loaded and written again, block
by block, compared with what main's build writes. Every build must keep PC 1.0's format, so that saves move between
PC's exe, every sa_modern release and every platform.

  codec  (CI, no game files) each save of tests/saves/ through `gta_sa --save-roundtrip`: the blocks that need no
         game files loaded by their Load and written by their Save; each block's sha256 compared with
         tests/saves/roundtrip.txt. --write writes that file instead (from main's build only).
         And the save's name (#5865): an old save's (its 8-bit text) shows as that text, and a name written now
         is the GXT key, its terminator and the tag GXTKEY (the list shows the key's text, or the key).
  full   (the game's files and a build with the scene hook, port/linux/tools/scene-hook.patch) each save loaded by the
         game as the load menu does and saved again at once ($GTASA_SAVE_AFTER_LOAD): every block compared with
         tests/saves/full.txt (or --write). The blocks with the save's time or that follow the machine's streaming
         are left out (MASKED below). The expectations are written on a folder with the release's data files and
         scripts: a folder's file that differs from those (tools/data-files.py --stage, build/scm) is warned about
         first, as blocks that follow it differ for that alone (#5973: ENTRYEXIT with PC 1.0's gen_intb.ipl).
         --ps2 (#5949): each block read and written as a game with the PS2 asset set does it, PC's form turned into the
         PS2's (assets/data/pc-map.txt and tests/saves/ps2-map.txt) and back: the same bytes are wanted.
         full on a game folder with the player's PS2 files copied in (docs/ps2-files.md) runs the PS2 asset set.
  generate (the game's files and a hooked build) the reference saves, tests/saves/*.b, made by the build from a new
         game (never a player's save): REFERENCE_SAVES. The expectations are then written again from main's build.

The game runs as the CONTRIBUTING's rules want it: a scratch HOME, XDG folders and GTASA_USER_DIR, in bwrap with no
input devices (no /dev/input, no /run/udev), the headless build (no GPU, no window). `full` and `generate` need bwrap.

usage:
  python3 tools/save-roundtrip.py codec build/linux/gta_sa [--write]
  python3 tools/save-roundtrip.py codec build/windows-x86/gta_sa.exe        # on Windows
  python3 tools/save-roundtrip.py full <hooked gta_sa> --game <folder> [--write]
  python3 tools/save-roundtrip.py generate <hooked gta_sa> --game <folder>
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SAVES = os.path.join(ROOT, "tests", "saves")
CODEC_EXPECTED = os.path.join(SAVES, "roundtrip.txt")
FULL_EXPECTED = os.path.join(SAVES, "full.txt")
# the PS2 asset set's tables (#5949, tools/ps2-tables.py): PC's map and the disc's, for codec --ps2
PC_MAP = os.path.join(ROOT, "assets", "data", "pc-map.txt")
PS2_MAP = os.path.join(SAVES, "ps2-map.txt")

# eBlocks' names (GenericGameStorage.h), for the reports
BLOCKS = ["SIMPLE_VARIABLES", "SCRIPTS", "POOLS", "GARAGES", "GAMELOGIC", "PATHS", "PICKUPS", "PHONEINFO", "RESTART",
          "RADAR", "ZONES", "GANGS", "CARGENERATORS", "PEDGENERATORS", "AUDIOSCRIPTOBJECT", "PLAYERINFO", "STATS",
          "SETPIECES", "STREAMING", "PEDTYPE", "TAGS", "IPLS", "SHOPPING", "GANGWARS", "STUNTJUMPS", "ENTRYEXIT",
          "RADIO", "USER_3DMARKERS"]
TAG = b"BLOCK"
SAVE_SIZE = 0x31800
# the last block (C3dMarkers::SaveUser3dMarkers' five 0x1c-byte markers) is followed by the padding to SAVE_SIZE, which
# is whatever GenericSave's work buffer held
LAST_BLOCK_SIZE = 5 * 0x1c
# the codec's blocks that aren't written back as the save had them, as nothing of the game is loaded
CODEC_NOT_IDENTICAL = {
    18: "written as with no model loaded (each resource's flags 0xff), so only its size is held",
}

# the save's name as a GXT key (#5865, GenericGameStorage.h's SAVE_NAME_KEY_TAG): the tag after the key, at this
# offset of m_MissionName
SAVE_NAME_KEY_TAG = b"GXTKEY"
SAVE_NAME_KEY_TAG_OFFSET = 80
# the full round trip's bytes that aren't the save's own: (block, offset in the block after its tag, length)
MASKED = [
    (0, 0x11e, 0x10),  # CSimpleVariablesSaveStructure::m_SaveTime: the machine's clock when it's saved
]


def split_blocks(data):
    """the blocks' bytes after their tags, as the game finds them (SaveRoundTrip.cpp's FindBlockTags); the last one
    without the padding"""
    starts = []
    at = 0
    for _ in BLOCKS:
        at = data.find(TAG, at)
        if at < 0:
            raise ValueError("not a save: %d of %d blocks" % (len(starts), len(BLOCKS)))
        starts.append(at)
        at += len(TAG)
    starts.append(len(data) - 4)
    blocks = [data[starts[i] + len(TAG):starts[i + 1]] for i in range(len(BLOCKS))]
    blocks[-1] = blocks[-1][:LAST_BLOCK_SIZE]
    return blocks


def checksum_ok(data):
    return len(data) > 4 and sum(data[:-4]) & 0xffffffff == int.from_bytes(data[-4:], "little")


def reference_saves():
    return sorted(f for f in os.listdir(SAVES) if f.endswith(".b"))


def read_expected(path):
    expected = {}
    if os.path.exists(path):
        for line in open(path):
            line = line.strip()
            if line and not line.startswith("#"):
                save, block, digest = line.split()
                expected[(save, int(block))] = digest
    return expected


def write_expected(path, results, header):
    with open(path, "w") as f:
        f.write(header)
        for (save, block), digest in sorted(results.items()):
            f.write("%s %d %s\n" % (save, block, digest))
    print("wrote %s (%d blocks)" % (os.path.relpath(path, ROOT), len(results)))


def compare(results, expected_path, write, header):
    if write:
        write_expected(expected_path, results, header)
        return 0
    expected = read_expected(expected_path)
    bad = 0
    for key in sorted(set(results) | set(expected)):
        save, block = key
        got, want = results.get(key), expected.get(key)
        if got == want:
            continue
        bad += 1
        what = "not written" if got is None else "not expected" if want is None else "differs from main's"
        print("::error::%s, block %d (%s): %s" % (save, block, BLOCKS[block], what))
    print("%d blocks of %d saves: %s" % (len(results), len(reference_saves()),
                                         "the same as main's" if not bad else "%d differ" % bad))
    return 1 if bad else 0


def expected_old_name(block0):
    """what the save list shows for a save of PC's (or an earlier build's) name: its 24 characters, PC's 8-bit text with
    its font codes, as UTF-8 (a code with no character a space)"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    gxt = __import__("gxt")
    raw = block0[4:4 + 24].split(b"\0")[0]
    return "".join(chr(b) if b < 0x80 else gxt.FROM_GXT.get(b, " ") for b in raw)


def check_names(save, block0, report):
    """#5865 (docs/saves.md): an old save's name still shows as its text, and a name written now is the GXT key, its
    terminator and the tag; with no text table loaded the list shows the key"""
    lines = dict(l.split(": ", 1) for l in report.splitlines() if l.startswith(("name: ", "new name", "old name shows: ")))
    bad = 0
    want = expected_old_name(block0)
    if lines.get("name") != want:
        print("::error::%s: the save list shows its name as %r, not %r" % (save, lines.get("name"), want))
        bad += 1
    made = bytes.fromhex(lines.get("new name", "").replace(" ", ""))
    want_made = (b"INTRO1".ljust(SAVE_NAME_KEY_TAG_OFFSET, b"\0") + SAVE_NAME_KEY_TAG + b"\0").ljust(100, b"\0")
    if made != want_made:
        print("::error::%s: a name written now isn't the key, its terminator and the tag: %s" % (save, made.hex()))
        bad += 1
    if lines.get("new name shows") != "INTRO1":
        print("::error::%s: a key's name shows as %r with no text loaded, not its key" %
              (save, lines.get("new name shows")))
        bad += 1
    if lines.get("old name shows") != "Peña":
        print("::error::%s: an older save's name with PC's font codes shows as %r, not 'Peña'" %
              (save, lines.get("old name shows")))
        bad += 1
    if not bad:
        print("%s: the name shows as %r; a new one is its key" % (save, want))
    return bad


def scratch_env(run):
    """a run's environment: nothing of the user's (CONTRIBUTING, "Test runs never touch a player's own files")"""
    env = {k: os.environ[k] for k in ("PATH", "LANG", "TZ") if k in os.environ}
    for d in ("home", "data", "config", "cache", "user"):
        os.makedirs(os.path.join(run, d), exist_ok=True)
    env.update(HOME=os.path.join(run, "home"), XDG_DATA_HOME=os.path.join(run, "data"),
               XDG_CONFIG_HOME=os.path.join(run, "config"), XDG_CACHE_HOME=os.path.join(run, "cache"),
               GTASA_USER_DIR=os.path.join(run, "user"), GTASA_PORT_SELECT="skip", ALSOFT_DRIVERS="null",
               SDL_AUDIODRIVER="dummy")
    return env


def codec(args):
    exe = os.path.abspath(args.exe)
    results = {}
    failed = 0
    with tempfile.TemporaryDirectory(prefix="save-roundtrip-") as tmp:
        for save in reference_saves():
            out = os.path.join(tmp, save)
            os.makedirs(out)
            env = scratch_env(os.path.join(tmp, "run-" + save))
            if sys.platform == "win32":
                env = dict(os.environ, **env)
            if args.ps2:
                # #5949: the blocks as a game with the PS2 asset set reads and writes them: PC's form turned into the
                # PS2's (tests/saves/ps2-map.txt, the disc's default and generic models and IPL slots) and back, which
                # must give main's bytes too
                env["GTASA_SAVE_TRANSLATION_TABLES"] = "%s;%s" % (PC_MAP, PS2_MAP)
            r = subprocess.run([exe, "--save-roundtrip", os.path.join(SAVES, save), out], env=env, cwd=tmp,
                               timeout=120, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            report = os.path.join(out, "report.txt")
            text = open(report, encoding="utf-8", errors="replace").read() if os.path.exists(report) else ""
            print("--- %s: exit status %d\n%s%s" % (save, r.returncode, r.stdout, text))
            if r.returncode != 0 or not text.rstrip().endswith("done"):
                print("::error::%s: the round trip failed (exit status %d)" % (save, r.returncode))
                failed += 1
            # each block written back as the save has it (the blocks a round trip can't hold so excepted), and as main's
            # build wrote it (below)
            own = split_blocks(open(os.path.join(SAVES, save), "rb").read())
            failed += check_names(save, own[0], text)
            for f in sorted(os.listdir(out)):
                if f.startswith("block-") and f.endswith(".bin"):
                    block = int(f[6:8])
                    data = open(os.path.join(out, f), "rb").read()
                    results[(save, block)] = hashlib.sha256(data).hexdigest()
                    if block not in CODEC_NOT_IDENTICAL and data != own[block]:
                        print("::error::%s, block %d (%s): written back otherwise than the save has it" %
                              (save, block, BLOCKS[block]))
                        failed += 1
    header = ("# tools/save-roundtrip.py codec's expectations (#5854): each reference save's blocks, loaded and written\n"
              "# again by `gta_sa --save-roundtrip` with no game files, as main's build writes them (save, block, sha256)\n")
    if failed and not args.write:
        compare(results, CODEC_EXPECTED, False, header)
        return 1
    if failed:
        sys.exit("not written: a round trip failed")
    return compare(results, CODEC_EXPECTED, args.write, header)


def run_game(exe, game, run, env, ready_word, timeout):
    """the hooked build on the game's files in bwrap (no input devices, no network), until its ready file says
    ready_word or it exits; its log in <run>/game.log"""
    ready = os.path.join(run, "ready")
    env = dict(env, GTASA_SCENE_READY=ready, GTASA_PORT_PLAY="1", GTASA_SCENE_REPEATABLE="1",
               GTASA_SKIP_CUTSCENES="1", GTASA_HEADLESS_FRAMES="200000")
    bw = ["bwrap", "--unshare-net", "--die-with-parent", "--dev-bind", "/", "/", "--dev", "/dev", "--tmpfs", "/run/udev",
          "--ro-bind", game, game, "--"]
    log = open(os.path.join(run, "game.log"), "w")
    p = subprocess.Popen(bw + [exe, "--data", game], env=env, cwd=run, stdout=log, stderr=subprocess.STDOUT,
                         start_new_session=True)
    end = time.time() + timeout
    found = False
    try:
        while time.time() < end and p.poll() is None:
            if os.path.exists(ready) and any(l.startswith(ready_word) for l in open(ready).read().splitlines()):
                found = True
                break
            time.sleep(0.5)
    finally:
        if p.poll() is None:
            os.killpg(p.pid, 9)
            p.wait()
    if not found and os.path.exists(ready):
        found = any(l.startswith(ready_word) for l in open(ready).read().splitlines())
    return found, p.returncode


def find_in_game(game, rel):
    """rel in the game's folder, as the game finds it: each name ignoring case where it isn't there as it's spelt"""
    path = game
    for part in rel.split(os.sep):
        there = os.path.join(path, part)
        if not os.path.exists(there) and os.path.isdir(path):
            there = next((os.path.join(path, f) for f in sorted(os.listdir(path)) if f.lower() == part.lower()), there)
        path = there
    return path


def release_files_differing(game):
    """the game folder's files that full.txt's expectations take from the release, where they differ from it (#5973):
    the data files with sa_data_files' fixes (tools/data-files.py --stage; the ENTRYEXIT block follows the entry exits'
    flags in data/maps/interior/gen_intb.ipl) and, when it's been built, build/scm's main.scm and script.img (SCRIPTS).
    None when the data files' submodule isn't checked out"""
    if not os.path.isdir(os.path.join(ROOT, "datafiles", "sources", "data")):
        return None
    differing = []
    with tempfile.TemporaryDirectory(prefix="save-full-data-") as staged:
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "data-files.py"), "--stage", staged],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode != 0:
            return None
        wanted = {}
        for top, _, files in os.walk(os.path.join(staged, "data")):
            for f in files:
                path = os.path.join(top, f)
                wanted[os.path.relpath(path, staged)] = open(path, "rb").read()
    wanted.pop(os.path.join("data", "README-data-files.txt"), None)
    for name in ("main.scm", "script.img"):
        built = os.path.join(ROOT, "build", "scm", name)
        if os.path.exists(built):
            wanted[os.path.join("data", "script", name)] = open(built, "rb").read()
    for rel, data in sorted(wanted.items()):
        path = find_in_game(game, rel)
        if not os.path.exists(path) or open(path, "rb").read() != data:
            differing.append(rel)
    return differing


def full(args):
    exe, game = os.path.abspath(args.exe), os.path.abspath(args.game)
    results = {}
    failed = 0
    # the expectations are written on a folder with the release's data files and scripts; with others, some blocks
    # differ for that alone (ENTRYEXIT with PC 1.0's gen_intb.ipl, #5973)
    differing = release_files_differing(game)
    if differing is None:
        print("::warning::datafiles/sources isn't checked out: the game folder's data files aren't checked against the "
              "release's")
    for rel in differing or []:
        print("::warning::%s isn't the release's (tools/data-files.py --stage, build/scm): blocks that follow it will "
              "differ from main's" % rel)
    work = tempfile.mkdtemp(prefix="save-full-")
    try:
        for save in reference_saves():
            run = os.path.join(work, save)
            env = scratch_env(run)
            shutil.copyfile(os.path.join(SAVES, save), os.path.join(run, "user", "GTASAsf1.b"))
            out = os.path.join(run, "user", "GTASAsf8.b")  # the hook saves in slot 8
            env.update(GTASA_LOAD_SLOT="0", GTASA_SAVE_AFTER_LOAD="1")
            found, status = run_game(exe, game, run, env, "saved after load", args.timeout)
            if not found or not os.path.exists(out):
                print("::error::%s: not loaded and saved again (exit status %s; %s)" % (save, status, run))
                failed += 1
                continue
            data = open(out, "rb").read()
            if len(data) != SAVE_SIZE or not checksum_ok(data):
                print("::error::%s: what was saved after the load isn't a whole save" % save)
                failed += 1
                continue
            blocks = [bytearray(b) for b in split_blocks(data)]
            for block, at, length in MASKED:
                blocks[block][at:at + length] = b"\0" * length
            for i, b in enumerate(blocks):
                results[(save, i)] = hashlib.sha256(bytes(b)).hexdigest()
            print("%s: loaded and saved again" % save)
        header = ("# tools/save-roundtrip.py full's expectations (#5854): each reference save loaded by the game on its files\n"
                  "# and saved again at once, as main's build writes it (save, block, sha256; MASKED's bytes zeroed)\n")
        if failed:
            print("%d saves failed" % failed)
            return 1
        return compare(results, FULL_EXPECTED, args.write, header)
    finally:
        if not args.keep:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("runs kept in " + work)


# the reference saves (docs/saves.md): a new game with the scene hook's scene ($GTASA_SCENE: camera, look-at, clock,
# weather, the player, a car), saved by the save menu's code ($GTASA_SAVE_SLOT) with $GTASA_SAVE_STATE's additions
GROVE = "2445 -1680 22 2490 -1660 14 12 0 1 2475 -1668 13.5 270 411 2482 -1662 13.5 90 1 1"
SKYLINE = "2330 -1560 60 1550 -1300 50 21 30 8 2475 -1668 13.5 270 0 0 0 0 0 0 0"
REFERENCE_SAVES = {
    "grove.b": (GROVE, ""),
    "grove-garage-gangs-tags-stats.b": (GROVE, "garage,gangs,tags,stats"),
    "skyline-night-stats.b": (SKYLINE, "stats"),
}


def generate(args):
    exe, game = os.path.abspath(args.exe), os.path.abspath(args.game)
    work = tempfile.mkdtemp(prefix="save-generate-")
    failed = 0
    try:
        for save, (scene, state) in sorted(REFERENCE_SAVES.items()):
            run = os.path.join(work, save)
            env = scratch_env(run)
            env.update(GTASA_SCENE=scene, GTASA_SAVE_SLOT="0", GTASA_SCENE_SETTLE_MS="2000", GTASA_SCENE_FRAMES="60")
            if state:
                env["GTASA_SAVE_STATE"] = state
            found, status = run_game(exe, game, run, env, "saved 0", args.timeout)
            made = os.path.join(run, "user", "GTASAsf1.b")
            if not found or not os.path.exists(made) or not checksum_ok(open(made, "rb").read()):
                print("::error::%s: not saved (exit status %s)" % (save, status))
                failed += 1
                continue
            shutil.copyfile(made, os.path.join(args.out or SAVES, save))
            print("%s: made" % save)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("mode", choices=["codec", "full", "generate"])
    a.add_argument("exe")
    a.add_argument("--game", help="the game's folder (full, generate)")
    a.add_argument("--write", action="store_true", help="write the expectations instead of comparing (main's build)")
    a.add_argument("--timeout", type=float, default=600, help="seconds a game run may take (full, generate)")
    a.add_argument("--keep", action="store_true", help="keep the runs' folders (full)")
    a.add_argument("--ps2", action="store_true",
                   help="codec: as a game with the PS2 asset set (#5949), PC's form turned into the PS2's and back")
    a.add_argument("--out", help="where generate puts the saves (default tests/saves)")
    args = a.parse_args()
    if args.mode in ("full", "generate") and not args.game:
        a.error("--game is needed")
    sys.exit({"codec": codec, "full": full, "generate": generate}[args.mode](args))


if __name__ == "__main__":
    main()
