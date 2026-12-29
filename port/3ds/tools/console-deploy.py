#!/usr/bin/env python3
"""Deploy builds and data to the console's file server and fetch its logs.

usage: console-deploy.py [options] COMMAND ...

  status                       is the server answering, is a transfer running, are the
                               files the game opens on the card
  push-build --put LOCAL SD    upload a .3dsx or .cia to an SD path, verified
  sync-data --game-dir DIR     mirror the game folders to /3ds/gtasa
            --cache FILE       and the texture cache to /3ds/gtasa/texcache
            --pack-cache FILE  or the cache packed as a 7z (unpacked on the console)
            --copy-from ROOT   copy files the card holds under ROOT on the card itself
            --copy-cache       and the texture cache the console holds there, never sent
            --allow-missing    go on when a required game file is nowhere
  send-file LOCAL SDPATH       send one file to a path below /3ds/gtasa
            --exclude GLOB     leave out names the game never opens (backup copies)
  switch set|clear|list NAME   place or remove a switch file under user/
  script place FILE|remove     place or remove the scripted input and its marker
  fetch-logs --out DIR         download the logs into a dated directory
  crash-dumps --out DIR        download the newest, named, or all ARM11 crash dumps
  server-log --out DIR         save the file server's own log lines into DIR
  install [--put LOCAL]        install the CIA on the card (upload it first)
  launch                       start the installed home-menu title
  session --out DIR            one test session: place switches and script, start the title,
            --keep-open        leave the script unchanged instead of appending quit;
                               wait for the server, fetch logs, clean up, summarise
  queue --out DIR              run a manifest of queued starts from one launch, self-restarting
            --manifest FILE    between entries and returning to the file server at the end

--root /3ds/NAME serves a build made with GTASA_3DS_ROOT=/3ds/NAME. Every
/3ds/gtasa above is then /3ds/NAME, and install, launch and session take that
build's own title and its own package on the card. The titles of /3ds/saps2 and
/3ds/salab are known here; another folder needs --title. The standard folder and
the standard title are then left alone; sync-data --copy-from /3ds/gtasa reads the
standard folder: a file it holds with the size of the local file is copied by the
console, and the copy counts only when its hash equals the local file's.
--copy-cache does the same for the texture cache the console built, compared with
its source on the card; it needs no local file and never sends one.

The console address is never stored. --url (or CONSOLE_DEPLOY_URL) names the
server, --proxy (or CONSOLE_DEPLOY_PROXY) an optional HTTP proxy that is used
as a CONNECT tunnel, CONSOLE_DEPLOY_PIN the PIN when the server asks for one.
Without an address a run is refused and nothing is contacted.

--dry-run lists every action with byte totals and an estimated duration at
--rate MB/s, and sends nothing. Without --compare it does not contact the
console at all and treats the console as empty, so the plan is an upper bound.
With --compare it reads the console's listing (read-only requests) first.

Nothing is deleted on the console unless a command says so: sync-data
--delete-extra lists the extra entries of the managed folders (a left-out file
on the console is one) and deletes them only with --yes; switch clear removes the one named file, script remove
the script and the new-game marker. Files go up as
one resumable request: after a dropped connection the next request continues
from the bytes the console holds, once its transfer list shows it idle (a row
of the file's own earlier upload does not count: the console takes it over).
A connection that stays below --rate-floor MB/s for --rate-window seconds is
closed. The console's own log then says why: when the card side is slow the
partial file is discarded and the file starts again (at most --max-restarts
times), otherwise the file continues on a new connection (at most
--max-reconnects times); --rate-floor 0 switches this off. After a break the
output names the cause the console's log gives (a lost Wi-Fi link, a slow
card). When the console holds nothing after a break, or loses the part of a
resumed request, the output says so and the rest of the run sends whole
files. --max-rate MB/S bounds the send rate. Files go smallest first.
A file of at least 1.5 ranges (--range-size MB, default 320; 0 switches this off)
goes up in ranges, and after each range the console copies the partial file to a
second name (NAME.ckA, NAME.ckB, kept as partial files). A lost Wi-Fi link
removes the partial file of a running request; the next request restores it from
the newest copy and goes on from there. The copies are removed once the whole
file is verified.
Requests run one at a time. Every wait for a reply has a bound; while a hash or an upload answer is awaited,
the transfers list is read every 15 s, and an answer is taken as lost when the console no longer lists the job.

install reads the title id from the CIA header and waits for the console's
install result. launch starts an installed title; the file server application
closes when it does, so the server stops answering. A 3dsx cannot be started
through the server.

session places the files named by --set and --script, starts the title
(--launch) or waits for the 3dsx to be started by hand, waits for the file
server to leave and to return (--leave-wait, --return-wait), fetches the logs,
decides from the log state at the start whether a new session ran, removes
the files it placed and prints the session summary, beside an emulator run
with --against. Unless --keep-open is given, a script without quit gets one
appended on the card 2000 ms after its last step; the local file is unchanged.
A file that was on the card before the session stays.

Exit status: 0 done, 1 failed, 2 refused for missing or invalid configuration.
"""

import argparse
import base64
import collections
import contextlib
from dataclasses import dataclass
import datetime
import fnmatch
import hashlib
import http.client
import importlib.util
import json
import os
from pathlib import Path
import posixpath
import re
import select
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unicodedata
import urllib.parse
import zlib

ENV_URL = "CONSOLE_DEPLOY_URL"
ENV_PROXY = "CONSOLE_DEPLOY_PROXY"
ENV_PIN = "CONSOLE_DEPLOY_PIN"
# Environment variable overriding the required game-file list path.
ENV_GAME_FILES = "CONSOLE_DEPLOY_GAME_FILES"
ENV_RETURN_TITLE = "CONSOLE_DEPLOY_RETURN_TITLE"
# The card folder of a build without GTASA_3DS_ROOT, and the names that value takes
STANDARD_ROOT = "/3ds/gtasa"
ROOT_NAME = re.compile(r"/3ds/[a-z0-9][a-z0-9-]*")
GAME_FOLDERS = ("anim", "audio", "data", "models", "text")
# Smallest folders first.
SYNC_ORDER = ("text", "data", "anim", "models", "audio")
# Archive settings for packing and transferring the texture cache.
CACHE_NAME = "textures.cache"
PACK_NAME = "textures.7z"
PACK_DICTIONARY_MIB = 8
# The file server's memory budget for a 7z
PACK_BUDGET_MIB = 48
PACK_ADVISED_MIB = 16
PACK_DECODER_BYTES = 128 * 1024
PACK_THREADS = 2
SEVENZIP_NAMES = ("7zz", "7z", "7za", "7zr")
ARCHIVE_SUFFIXES = (".7z", ".zip", ".rar")
DUMP_FOLDER = "/luma/dumps/arm11"
# Every file the game reads under user/, in listing order.
# - source of truth: the user/ constants in port/3ds/source/paths_3ds.cpp
# - kinds: marker (empty file), scale, caps, script
SWITCHES = {
    "test-new-game": ("marker", "leaves the menu, skips cutscenes, starts a new game"),
    "test-input": ("script", "scripted input from player control; needs test-new-game"),
    "flush-explicit": ("marker", "frame end flushes named buffers, not the whole heap"),
    "flush-blanket": ("marker", "frame end flushes the whole linear heap"),
    "draw-citro3d": ("marker", "world draws go through citro3d, not direct commands"),
    "draw-compare": ("marker", "freezes frames and draws them through both paths"),
    "im2d-immediate": ("marker", "2D draws send vertices one by one, as before buffers"),
    "im2d-compare": ("marker", "freezes frames and draws 2D through both paths"),
    "command-whole": ("marker", "the render stage sends its command list whole at the frame end, not in parts"),
    "parts-compare": ("marker", "freezes frames and sends the list whole and in parts"),
    "core0-only": ("marker", "port threads stay on core 0"),
    "grass-per-plant": ("marker", "draws every grass plant alone, not in batches"),
    "grass-runs": ("marker", "flushes grass batches on texture changes instead of grouping"),
    "grass-kept": ("marker", "keeps grass vertices across frames, bent by the shader"),
    "draw-distance": ("scale", "draw distance scale, 0.3 to 1.0 (default 1.0)"),
    "vehicle-lod": ("scale", "vehicle low-detail switch scale, 0.3 to 1.0 (default 0.536)"),
    "vehicle-far-wheels": ("marker", "low-detail vehicles draw their wheels, as on PC"),
    "vehicle-wheels-apart": ("marker", "each wheel of a vehicle is drawn on its own"),
    "etc1-bench": ("marker", "times the ETC1 encoders on a gta3.img sample before the game"),
    "stream-legacy": ("marker", "streams in CD order without a frame budget"),
    "texcache-test": ("marker", "texture cache generated and read in user/, not texcache/"),
    "texcache-core1": ("marker", "texture cache generation adds a worker on core 1"),
    "draw-cost-whole": ("marker", "times every world node whole for the draw cost lines"),
    "repeatable": ("marker", "fixed seeds, frame step and streaming; scripted snaps freeze the game"),
    "pc-logos": ("marker", "shows the PC's two vendor logos before the title, as the PC game does"),
    "skin-inline": ("marker", "skins on the main thread, no core 2 worker"),
    "skin-verify": ("marker", "checks each skin job against inline skinning"),
    "skin-join-draw": ("marker", "joins skin jobs at each draw, not at submission"),
    "memory-caps": ("caps", "TEXTURE STREAMING pool caps in MiB, each 1 to 64"),
    "texcache-off": ("marker", "ignores the texture cache; every texture decodes"),
    "lines-half-rate": ("marker", "corona and city-noise lines every second frame"),
    "test-update-mock": ("text", "mock updater state for UI verification"),
    "banner-repack-test": ("text", "one-shot HOME Menu banner self-repack preset 0 to 4"),
}
DRAW_DISTANCE_RANGE = (0.3, 1.0)
CAPS_RANGE = (1, 64)
# Input script limits enforced by the game.
SCRIPT_SWITCH = "test-input"
SCRIPT_MARKER = "test-new-game"
SCRIPT_MAX_BYTES = 32766
SCRIPT_MAX_LINE = 127
SCRIPT_MAX_STEPS = 1024
# PORT3DS_SCRIPT_LABEL includes its terminator.
SCRIPT_MAX_LABEL = 15
SCRIPT_FIELDS = (2, 7)
# PORT3DS_SCRIPT_NAME_MAX includes its terminator; the text of a cue runs to the end of its line.
SCRIPT_MAX_CUE_WORD = 7
SCRIPT_MAX_CUE_TEXT = 24
SCRIPT_LIST_BYTES = 16 * 1024
# Backup file patterns excluded from synchronization by default.
DEFAULT_EXCLUDES = ("*.jpb", "*.bak", "*.orig", "*.old", "*~")
BUILD_SUFFIXES = (".3dsx", ".cia")
JUNK_NAMES = (".DS_Store",)
JUNK_PREFIX = "._"
FAT_FILE_MAX = 0xFFFFFFFF
NAME_MAX_BYTES = 255
RESERVED_CHARACTERS = '/\\:*?"<>|'
WALK_DEPTH = 32
# Median of 52 fast connections: 1.17 MB/s
DEFAULT_RATE = 1.2
# Console hash measured at 9.5 MB/s or more
HASH_FLOOR_RATE = 1_000_000
CHUNK = 256 * 1024
PROGRESS_SECONDS = 30.0
BACKOFF_FIRST = 2.0
BACKOFF_MAX = 60.0
IDLE_POLL_FIRST = 5.0
IDLE_POLL_MAX = 30.0
PUT_REPLY_SECONDS = 180.0
# A proxy may buffer the body.
PUT_FLOOR_RATE = 500_000
UPLOAD_STALL_SECONDS = 180.0
EARLY_ANSWER_SECONDS = 2.0
# Poll transfer status while awaiting long server replies.
WATCH_SECONDS = 15.0
WATCH_GONE = 2
# Reconnect stalled uploads that drop below rate floor.
# Slow ones 0.07 to 0.12, fast ones 0.53 to 1.61
RATE_FLOOR = 0.3
RATE_WINDOW = 20.0
RATE_MIN_LEFT = 16 * 2**20
MAX_RECONNECTS = 6
RECONNECT_PAUSE = 1.0
# Restart uploads when the server log implicates card stalls.
MAX_RESTARTS = 3
RESTART_BYTES = 32 * 2**20
LOG_NOW = 2**62
LOG_MIN_BYTES = 16 * 2**20
# Held row 120 s plus margin
LOG_WAIT = 130.0
LOG_POLL_PAUSE = 3.0
CARD_LULL_SHARE = 0.5
SERVER_LOG_NAME = "console-server.log"
LOST_PART_BYTES = 2**20
# Split large uploads into checkpointed ranges on the console.
# Checked at 1.17 MB/s upload, 3.5 MB/s copy
RANGE_MB = 320.0
# The step, or a third of what is held
RANGE_GROWTH = 3
COPY_SLOTS = (".ckA", ".ckB")
COPY_REPLY_SECONDS = 300.0
COPY_FLOOR_RATE = 250_000
COPY_ROOM = 64 * 2**20
COPY_TRIES = 5
# Five copies, 3,360 MB in 965 s: 3.5 MB/s
COPY_RATE = 3.5
# Files below this are compared with the local file before the card copies them
COPY_CHECK_BYTES = 16 * 2**20
# A lost link is waited for this long
RECOVERY_SECONDS = 900.0
RECOVERY_POLL = 5.0
# Stall 60 s plus held row 120 s
WAIT_IDLE = 200.0
RETRYABLE_CODES = {"request_timeout", "upload_in_progress", "upload_running", "upload_interrupted",
                   "transfers_running", "resume_mismatch"}
NOT_RETRIED = (503, 507)
USER_AGENT = "console-deploy"
# Installed title metadata and CIA container constants.
UNIQUE_ID = 0xF8A5A
# Test builds with a card folder of their own install beside the standard one, each as its own title
SEPARATE_UNIQUE_IDS = {"/3ds/saps2": 0xF8A5B, "/3ds/salab": 0xF8A5C}
CIA_HEADER_BYTES = 0x2020
CIA_HEAD_BYTES = 64 * 1024
CIA_SIGNATURE_SIZES = (0x240, 0x140, 0x80, 0x240, 0x140, 0x80)
CIA_SIGNATURE_FIRST = 0x10000
TMD_TITLE_AT = 0x4C
TMD_VERSION_AT = 0x9C
INSTALL_WAIT = 600.0
INSTALL_POLL_FIRST = 1.0
INSTALL_POLL_MAX = 10.0
LIST_WAIT = 30.0
LIST_POLL = 2.0


def use_root(root):
    # Point every path, the package and the title at the build that uses this card folder
    global GAME_ROOT, CACHE_FOLDER, CACHE_REMOTE, PACK_REMOTE, USER_ROOT, CIA_PATH, TITLE_ID
    separate = root != STANDARD_ROOT
    GAME_ROOT = root
    CACHE_FOLDER = GAME_ROOT + "/texcache"
    CACHE_REMOTE = f"{CACHE_FOLDER}/{CACHE_NAME}"
    PACK_REMOTE = f"{CACHE_FOLDER}/{PACK_NAME}"
    USER_ROOT = GAME_ROOT + "/user"
    CIA_PATH = f"/cias/gtasa-3ds-{posixpath.basename(root)}.cia" if separate else "/cias/gtasa-3ds.cia"
    unique = SEPARATE_UNIQUE_IDS.get(root) if separate else UNIQUE_ID
    TITLE_ID = None if unique is None else 0x0004000000000000 | unique << 8


use_root(STANDARD_ROOT)


class DeployError(Exception):
    pass


class ConfigError(DeployError):
    pass


class Dropped(DeployError):
    pass


class TooSlow(Dropped):
    pass


class Answered(DeployError):
    # Reply arrived mid-body
    def __init__(self, reply):
        super().__init__("the console answered before the body ended")
        self.reply = reply


class Refused(DeployError):
    def __init__(self, status, code, message, retry_after=None):
        super().__init__(f"the console refused the request ({status} {code}): {message}")
        self.status = status
        self.code = code
        self.retry_after = retry_after

    @property
    def retryable(self):
        if self.code in RETRYABLE_CODES:
            return True
        return self.status >= 500 and self.status not in NOT_RETRIED


@dataclass
class LocalFile:
    remote: str
    path: Path
    size: int


@dataclass
class Step:
    action: str
    remote: str
    size: int = 0
    local: object = None
    held: int = 0
    # Reason why a file is skipped or marked extra.
    note: str = ""
    # Size in bytes of the largest checkpoint copy stored.
    copied: int = 0
    # The card's own file of the same name and size, to copy
    source: str = ""


@dataclass
class Reply:
    status: int
    headers: dict
    body: bytes

    def json(self):
        return json.loads(self.body.decode("utf-8"))


def say(text=""):
    print(text, flush=True)


def pause(seconds):
    time.sleep(seconds)


def clock():
    return time.monotonic()


def stamp():
    return datetime.datetime.now().strftime("%Y%m%d-%H%M%S")


def format_size(count):
    return f"{count:,} bytes ({count / 2**30:.2f} GiB)" if count >= 2**30 else f"{count:,} bytes"


def format_duration(seconds):
    seconds = int(round(seconds))
    hours, rest = divmod(seconds, 3600)
    minutes, secs = divmod(rest, 60)
    if hours:
        return f"{hours} h {minutes} min"
    if minutes:
        return f"{minutes} min {secs} s"
    return f"{secs} s"


@contextlib.contextmanager
def network(what):
    try:
        yield
    except (OSError, http.client.HTTPException) as error:
        if str(error).startswith("Tunnel connection failed"):
            raise DeployError(f"the proxy did not open the tunnel ({str(error).split(':', 1)[1].strip()}); "
                              "the console's server may be off") from None
        raise Dropped(f"{what}: {type(error).__name__}: {error}") from None


# Configuration

class Config:
    def __init__(self, url, proxy=None, pin=None):
        self.host, self.port = self.parse_address(url, "console address")
        self.proxy_host = self.proxy_port = None
        self.proxy_headers = {}
        if proxy:
            self.proxy_host, self.proxy_port = self.parse_address(proxy, "proxy address")
            parts = urllib.parse.urlsplit(proxy if "://" in proxy else "http://" + proxy)
            if parts.username is not None:
                login = f"{urllib.parse.unquote(parts.username)}:{urllib.parse.unquote(parts.password or '')}"
                self.proxy_headers["Proxy-Authorization"] = "Basic " + base64.b64encode(login.encode()).decode()
        self.auth = None
        if pin:
            self.auth = "Basic " + base64.b64encode(b"deploy:" + pin.encode()).decode()

    @staticmethod
    def parse_address(text, what):
        try:
            parts = urllib.parse.urlsplit(text if "://" in text else "http://" + text)
            port = parts.port
        except ValueError:
            raise ConfigError(f"the {what} is not a valid address") from None
        if parts.scheme != "http":
            raise ConfigError(f"the {what} must be a plain http address; the file server takes no TLS")
        if not parts.hostname or parts.path not in ("", "/") or parts.query or parts.fragment:
            raise ConfigError(f"the {what} must be http://HOST[:PORT]")
        return parts.hostname, port or 80


def settle_config(options, environ):
    url = options.url or environ.get(ENV_URL)
    if not url:
        raise ConfigError(f"no console address: pass --url or set {ENV_URL} (no default address exists)")
    return Config(url, options.proxy or environ.get(ENV_PROXY) or None, environ.get(ENV_PIN) or None)


# Hashing and local files

class Crc32:
    def __init__(self):
        self.value = 0

    def update(self, data):
        self.value = zlib.crc32(data, self.value)

    def hexdigest(self):
        return f"{self.value & 0xFFFFFFFF:08x}"


def new_digest(algo):
    return hashlib.sha256() if algo == "sha256" else Crc32()


def bytes_digest(data, algo):
    digest = new_digest(algo)
    digest.update(data)
    return digest.hexdigest()


def file_digest(path, algo, length=None):
    digest = new_digest(algo)
    left = length
    with open(path, "rb") as handle:
        while left is None or left > 0:
            data = handle.read(CHUNK * 4 if left is None else min(CHUNK * 4, left))
            if not data:
                break
            digest.update(data)
            if left is not None:
                left -= len(data)
    return digest.hexdigest()


def name_problem(name):
    if not name or name in (".", ".."):
        return "empty or dot name"
    if len(name.encode("utf-8")) > NAME_MAX_BYTES:
        return f"longer than {NAME_MAX_BYTES} bytes"
    if any(char in RESERVED_CHARACTERS or unicodedata.category(char) == "Cc" for char in name):
        return "holds a character the card refuses"
    if name.endswith((" ", ".")):
        return "ends in a space or a dot"
    return None


def is_junk(name):
    return name.startswith(JUNK_PREFIX) or name in JUNK_NAMES


def scan_folder(top, remote_top):
    files = []
    seen = set()
    for current, directories, names in os.walk(top, followlinks=True):
        real = os.path.realpath(current)
        if real in seen:
            directories[:] = []
            continue
        seen.add(real)
        directories[:] = sorted(name for name in directories if not is_junk(name))
        for name in sorted(names):
            path = Path(current) / name
            if is_junk(name) or not path.is_file():
                continue
            relative = path.relative_to(top)
            files.append(LocalFile(posixpath.join(remote_top, *relative.parts), path, path.stat().st_size))
    return sorted(files, key=lambda item: item.remote)


def excluded_by(remote, patterns):
    # first matching pattern, by path or name
    relative = remote[len(GAME_ROOT) + 1:].lower()
    name = posixpath.basename(relative)
    for pattern in patterns:
        if fnmatch.fnmatchcase(relative, pattern.lower()) or fnmatch.fnmatchcase(name, pattern.lower()):
            return pattern
    return None


def collect_local(game_dir, cache, folders, excludes=(), left_out=None, extra=(), root_names=()):
    files = []
    if game_dir is not None and root_names:
        # the files of the list that sit beside the folders, matched in any case
        beside = {entry.name.lower(): entry for entry in sorted(Path(game_dir).iterdir())
                  if entry.is_file() and not is_junk(entry.name)}
        for name in root_names:
            entry = beside.get(name.lower())
            if entry is None:
                continue
            item = LocalFile(f"{GAME_ROOT}/{entry.name}", entry, entry.stat().st_size)
            pattern = excluded_by(item.remote, excludes)
            if pattern is None:
                files.append(item)
            elif left_out is not None:
                left_out.append((item, pattern))
    if game_dir is not None:
        missing = [name for name in folders if not (game_dir / name).is_dir()]
        if missing:
            raise ConfigError(f"the game directory lacks: {', '.join(missing)}")
        for name in [name for name in SYNC_ORDER if name in folders]:
            for item in scan_folder(game_dir / name, f"{GAME_ROOT}/{name}"):
                pattern = excluded_by(item.remote, excludes)
                if pattern is None:
                    files.append(item)
                elif left_out is not None:
                    left_out.append((item, pattern))
    if cache is not None:
        if not cache.is_file():
            raise ConfigError(f"the texture cache {cache} is not a file")
        files.append(LocalFile(CACHE_REMOTE, cache, cache.stat().st_size))
    # Append packed archives unconditionally alongside the texture cache.
    files.extend(extra)
    if not files:
        raise ConfigError("nothing to send: no files under the chosen folders")
    check_names(files)
    return files


def check_names(files):
    problems = []
    lowered = {}
    for item in files:
        for part in item.remote.split("/")[1:]:
            reason = name_problem(part)
            if reason:
                problems.append(f"{item.remote}: {reason}")
                break
        if item.size > FAT_FILE_MAX:
            problems.append(f"{item.remote}: larger than the card's 4 GiB file limit")
        key = item.remote.lower()
        if key in lowered:
            problems.append(f"{item.remote}: differs only in case from {lowered[key]}")
        lowered[key] = item.remote
    if problems:
        raise ConfigError("the card cannot take these names:\n  " + "\n  ".join(problems))


def ancestors(remote):
    parts = remote.split("/")[1:-1]
    return ["/" + "/".join(parts[:count]) for count in range(1, len(parts) + 1)]


def part_name(remote):
    return posixpath.join(posixpath.dirname(remote), "." + posixpath.basename(remote) + ".part")


def range_end(start, size, step):
    # End of the range that begins at `start`
    end = min(size, start + max(step, start // RANGE_GROWTH))
    # A short remainder joins this range
    return size if size - end < step // 2 else end


def is_ranged(size, step):
    return step > 0 and size > 0 and range_end(0, size, step) < size


def range_ends(size, step):
    ends, start = [], 0
    while start < size:
        start = range_end(start, size, step)
        ends.append(start)
    return ends


def copy_peak(size, step):
    # Peak bytes: the file and two copies
    held = [0, 0] + range_ends(size, step)[:-1]
    return size + held[-1] + held[-2]


def copy_names(remote):
    return [remote + slot for slot in COPY_SLOTS]


COPY_PART = re.compile(r"^(?P<folder>.*/)\.(?P<name>[^/]+?)(?P<slot>\.ck[AB])\.part$")


def copy_target(path):
    # A copy's name from its part path
    found = COPY_PART.match(path)
    return found["folder"] + found["name"] + found["slot"] if found else None


def range_bytes_of(options):
    return int(number_of(options, "range_size", RANGE_MB) * 1e6)


def copy_note(path):
    found = COPY_PART.match(path)
    return f"checkpoint copy of {found['name']}, made by this tool" if found else ""


# Titles and CIA files

def cia_align(count):
    return (count + 63) & ~63


def read_cia_head(data):
    # (title id, version) from a CIA head
    if len(data) < 0x20 or int.from_bytes(data[0:4], "little") != CIA_HEADER_BYTES:
        raise DeployError("not a CIA: its header is not the 0x2020 byte one")
    certificates = int.from_bytes(data[8:12], "little")
    ticket = int.from_bytes(data[12:16], "little")
    tmd = cia_align(CIA_HEADER_BYTES) + cia_align(certificates) + cia_align(ticket)
    if len(data) < tmd + 4:
        raise DeployError("the CIA head ends before its title metadata")
    kind = int.from_bytes(data[tmd:tmd + 4], "big") - CIA_SIGNATURE_FIRST
    if not 0 <= kind < len(CIA_SIGNATURE_SIZES):
        raise DeployError("the CIA's title metadata has an unknown signature type")
    body = tmd + CIA_SIGNATURE_SIZES[kind]
    if len(data) < body + TMD_VERSION_AT + 2:
        raise DeployError("the CIA head ends before its title version")
    title = int.from_bytes(data[body + TMD_TITLE_AT:body + TMD_TITLE_AT + 8], "big")
    if not title:
        raise DeployError("the CIA names no title")
    return title, int.from_bytes(data[body + TMD_VERSION_AT:body + TMD_VERSION_AT + 2], "big")


def read_local_cia(path):
    with open(path, "rb") as handle:
        return read_cia_head(handle.read(CIA_HEAD_BYTES))


def title_media(title):
    # where the console installs a title
    platform, category = title >> 48, (title >> 32) & 0xFFFF
    system_app = category == 0 and title & 0xFF == 2
    nand = platform == 3 or (platform == 4 and (category & 0x8011 or system_app))
    return "nand" if nand else "sd"


def version_text(version):
    return f"{version >> 10}.{(version >> 4) & 63}.{version & 15}"


def parse_title(text):
    digits = text[2:] if text.lower().startswith("0x") else text
    if not re.fullmatch(r"[0-9a-fA-F]{16}", digits):
        raise ConfigError(f"{text!r} is not a title id: give 16 hexadecimal digits")
    return int(digits, 16)


def installed_row(titles, title):
    wanted, media = f"{title:016X}", title_media(title)
    for row in titles:
        if str(row.get("id", "")).upper() == wanted and row.get("media") == media:
            return row
    return None


def install_case(row, brings):
    # what installing does to the installed title
    if row is None:
        return "new", "not installed yet"
    have = row.get("version")
    if brings is None or have is None:
        return "replace", "installed; the package replaces it"
    if have == brings:
        return "reinstall", f"version {version_text(have)} is installed and the package has the same version"
    kind = "update" if have < brings else "downgrade"
    return kind, f"version {version_text(have)} is installed, the package has {version_text(brings)}"


def game_path_problem(remote):
    # Why `remote` is no path for a single file, or None
    if not remote.startswith("/"):
        return f"{remote}: the SD path must be absolute"
    tidy = posixpath.normpath(remote)
    if not tidy.startswith(GAME_ROOT + "/"):
        return f"{remote}: only paths below {GAME_ROOT}/ are accepted"
    if tidy != remote:
        return f"{remote}: the SD path must be tidy, as {tidy}"
    name = posixpath.basename(remote)
    if name.startswith(".") and name.endswith(".part"):
        return f"{remote}: the name is the console's partial-file name for another file"
    return None


def dictionary_problem(mib):
    # The file server holds a 7z's dictionary plus a block in its budget
    if mib < 1:
        return f"--pack-dictionary {mib}: at least 1 MiB"
    if mib * 2**20 + PACK_DECODER_BYTES > PACK_BUDGET_MIB * 2**20:
        return (f"--pack-dictionary {mib}: the dictionary plus {PACK_DECODER_BYTES // 1024} KiB must fit the file "
                f"server's {PACK_BUDGET_MIB} MiB budget ({PACK_ADVISED_MIB} MiB advised)")
    return None


def find_sevenzip(given=None):
    if given:
        found = shutil.which(given)
        if found is None:
            raise ConfigError(f"--sevenzip {given}: no such program")
        return found
    for name in SEVENZIP_NAMES:
        found = shutil.which(name)
        if found:
            return found
    return None


def pack_command(program, archive, source, mib):
    # One LZMA2 block; the dictionary is what the console must hold
    return [program, "a", "-t7z", "-m0=lzma2", f"-md={mib}m", "-mx=9", "-mfb=273", f"-mmt={PACK_THREADS}", "-bd", "-y",
            str(archive), str(source)]


def archive_contents(program, archive):
    # ([(name, size)], largest LZMA2 dictionary in bytes) from a listing; None if unreadable
    try:
        run = subprocess.run([program, "l", "-slt", str(archive)], capture_output=True, text=True, timeout=300)
    except (OSError, subprocess.SubprocessError):
        return None
    if run.returncode != 0:
        return None
    entries, dictionary, name, started = [], 0, None, False
    for line in run.stdout.splitlines():
        if line.startswith("----------"):
            started = True
        elif not started:
            continue
        elif line.startswith("Path = "):
            name = line[len("Path = "):]
        elif line.startswith("Size = ") and name is not None:
            entries.append((name, int(line[len("Size = "):] or 0)))
            name = None
        elif line.startswith("Method = LZMA2:"):
            word = line[len("Method = LZMA2:"):].strip()
            if word.isdigit():
                dictionary = max(dictionary, 2 ** int(word))
    return entries, dictionary


def pack_reusable(program, archive, cache, mib):
    # An archive built from this cache: one entry, within the dictionary
    try:
        if archive.stat().st_mtime < cache.stat().st_mtime:
            return False
    except OSError:
        return False
    found = archive_contents(program, archive)
    if found is None:
        return False
    entries, dictionary = found
    return entries == [(CACHE_NAME, cache.stat().st_size)] and 0 < dictionary <= mib * 2**20


def pack_cache(program, cache, directory, mib, build=True):
    # Path of the archive and its size; built unless a matching one is there
    archive = directory / PACK_NAME
    if pack_reusable(program, archive, cache, mib):
        say(f"packed cache: reusing {archive} ({archive.stat().st_size:,} bytes), built from this cache")
        return archive, archive.stat().st_size
    if not build:
        return archive, cache.stat().st_size
    directory.mkdir(parents=True, exist_ok=True)
    building = directory / ("building-" + PACK_NAME)
    building.unlink(missing_ok=True)
    say(f"packing {cache.name} ({cache.stat().st_size:,} bytes) into {archive} with {program}: "
        f"LZMA2, dictionary {mib} MiB; this takes minutes")
    began = clock()
    try:
        run = subprocess.run(pack_command(program, building, cache, mib), capture_output=True, text=True)
    except OSError as error:
        raise DeployError(f"{program} could not run: {error}") from None
    if run.returncode != 0:
        building.unlink(missing_ok=True)
        tail = "\n".join((run.stdout + run.stderr).strip().splitlines()[-5:])
        raise DeployError(f"{program} failed with status {run.returncode}:\n{tail}")
    os.replace(building, archive)
    size = archive.stat().st_size
    say(f"packed {cache.stat().st_size:,} bytes into {size:,} in {format_duration(clock() - began)}")
    return archive, size


def unpack_steps(remote, into_note):
    # What to do on the console; the tool starts nothing
    folder, name = posixpath.dirname(remote), posixpath.basename(remote)
    return [
        f"unpack on the console: this tool does not start it and does not delete {name}",
        f"  1. open the file server's Files screen and go to {folder}",
        f"  2. select {name} and choose Extract",
        f"  3. in the Extract? prompt {into_note}; tick Delete the archive after to free the card; confirm with A",
        "  4. a long job asks whether to run in the background: Y does, X waits on screen; progress is on the "
        "Activity tab",
        f"limits: one self-contained ZIP, 7z or RAR; a multi-part archive is refused; a 7z's dictionary plus "
        f"{PACK_DECODER_BYTES // 1024} KiB must fit the file server's {PACK_BUDGET_MIB} MiB budget "
        f"({PACK_ADVISED_MIB} MiB advised)",
    ]


def cache_unpack_steps(remote, mib):
    steps = unpack_steps(remote, f"untick Into a new folder, so that {CACHE_NAME} lands in {posixpath.dirname(remote)}")
    return steps + [f"this archive is built with a dictionary of {mib} MiB"]


def archive_unpack_steps(remote):
    stem = posixpath.splitext(posixpath.basename(remote))[0]
    return unpack_steps(remote, f"leave Into a new folder ticked to unpack into a folder named {stem}, or untick it "
                                "to unpack beside the archive")


# The plan

def under(path, roots):
    return any(path.startswith(root + "/") for root in roots)


def managed_roots(folders, with_cache):
    roots = [f"{GAME_ROOT}/{name}" for name in SYNC_ORDER if name in folders]
    return roots + ([CACHE_FOLDER] if with_cache else [])


def card_sources(listing, root, files):
    # Files of another folder of the card that match by name and size
    held = {name[len(root):].lower(): (name, size) for name, size in listing.items()
            if size and name.startswith(root + "/")}
    found = {item.remote: held.get(item.remote[len(GAME_ROOT):].lower()) for item in files}
    return {item.remote: found[item.remote][0] for item in files
            if found[item.remote] and found[item.remote][1] == item.size}


def build_plan(files, remote, roots, verify, left_out=(), sources=None):
    steps = []
    wanted_dirs = {parent for item in files for parent in ancestors(item.remote)}
    for path in sorted(wanted_dirs, key=lambda text: (text.count("/"), text)):
        if path not in remote:
            steps.append(Step("mkdir", path))
        elif remote[path] is not None:
            raise DeployError(f"{path} is a file on the console where a folder belongs")
    targets = {item.remote for item in files}
    parts = {part_name(item.remote) for item in files}
    sending = []
    for item in files:
        have = remote.get(item.remote, False)
        if have is None:
            raise DeployError(f"{item.remote} is a folder on the console where a file belongs")
        if have is False:
            action = "send"
        elif have != item.size:
            action = "replace"
        else:
            action = "skip" if verify == "size" else "check"
        source = (sources or {}).get(item.remote, "")
        if action == "skip" and item.path is None:
            action = "check"
        if source and action in ("send", "replace"):
            action = "copy"
        # Record the largest checkpoint copy present on the console.
        sending.append(Step(action, item.remote, item.size, item.path, remote.get(part_name(item.remote)) or 0,
                            copied=max((remote.get(part_name(name)) or 0 for name in copy_names(item.remote)),
                                       default=0), source=source))
    # Upload smallest files first to minimize loss on dropped transfers.
    steps += sorted(sending, key=lambda step: (step.size, step.remote))
    # Track excluded files and their interrupted uploads and checkpoints.
    left = [Step("leave", item.remote, item.size, item.path, note=f"matches {pattern}") for item, pattern in left_out]
    reasons = {step.remote: f"left out: {step.note}" for step in left}
    reasons.update({part_name(step.remote): f"partial upload of {posixpath.basename(step.remote)}, left out: "
                    f"{step.note}" for step in left})
    # Preserve checkpoint copies belonging to files queued for transfer.
    resumed = {part_name(name) for step in sending if step.action in ("send", "replace")
               for name in copy_names(step.remote)}
    reasons.update({part_name(name): f"checkpoint copy of {posixpath.basename(step.remote)}, left out: {step.note}"
                    for step in left for name in copy_names(step.remote)})
    extras = []
    for path in sorted(remote):
        if not under(path, roots) or path in wanted_dirs or path in targets or path in parts or path in resumed:
            continue
        if any(path.startswith(extra.remote + "/") for extra in extras):
            continue
        extras.append(Step("extra", path, remote[path] or 0, note=reasons.get(path) or copy_note(path)))
    return steps + sorted(left, key=lambda step: step.remote) + extras


def totals(steps):
    def count(action):
        return sum(1 for step in steps if step.action == action)

    def size(*actions):
        return sum(step.size for step in steps if step.action in actions)

    names = ("mkdir", "copy", "send", "replace", "check", "skip", "extra", "delete", "fetch", "leave")
    figure = {name: count(name) for name in names}
    figure.update(send_bytes=size("send", "replace", "fetch"), check_bytes=size("check"), leave_bytes=size("leave"),
                  copy_bytes=size("copy"))
    return figure


def print_plan(title, steps, rate, offline=False, delete_extra=False, range_bytes=0):
    say(f"plan: {title}")
    if offline:
        say("  the console was not contacted: every file is listed as new and every folder as missing")
    for step in steps:
        detail = ""
        if step.action in ("copy", "send", "replace", "check", "skip", "fetch"):
            detail = f"  {step.size:,} bytes"
            if step.action == "copy":
                detail += f"  (on the card, from {step.source})"
            if step.held:
                detail += f"  (a part of {step.held:,} bytes is on the console)"
            if step.copied:
                detail += f"  (a copy of {step.copied:,} bytes is on the console)"
            if step.action in ("send", "replace") and is_ranged(step.size, range_bytes):
                detail += f"  (in {len(range_ends(step.size, range_bytes))} ranges, copied on the console)"
        elif step.action == "leave":
            detail = f"  {step.size:,} bytes  ({step.note})"
        elif step.action == "extra":
            detail = f"  ({'deleted with --yes' if delete_extra else 'kept'}{'; ' + step.note if step.note else ''})"
        say(f"  {step.action:<8}{step.remote}{detail}")
    figure = totals(steps)
    say("summary:")
    say(f"  to transfer: {figure['send'] + figure['replace'] + figure['fetch']} files, "
        f"{format_size(figure['send_bytes'])} (replacing {figure['replace']})")
    if figure["copy"]:
        say(f"  to copy on the card: {figure['copy']} files, {format_size(figure['copy_bytes'])}, about "
            f"{format_duration(figure['copy_bytes'] / (COPY_RATE * 1e6))} at {COPY_RATE:g} MB/s; each copy is hashed after it")
    say(f"  same size, hashes compared in a real run: {figure['check']} files, {format_size(figure['check_bytes'])}")
    say(f"  skipped by size: {figure['skip']}; folders to make: {figure['mkdir']}; "
        f"extra console entries: {figure['extra']}; deletions: {figure['delete']}")
    if figure["leave"]:
        say(f"  left out by name, not sent: {figure['leave']} files, {format_size(figure['leave_bytes'])}")
    seconds = figure["send_bytes"] / (rate * 1_000_000)
    say(f"estimate: {format_duration(seconds)} at {rate:g} MB/s for the transfer alone; "
        "the console's hash pass over each sent file comes on top")
    ranged = [step for step in steps if step.action in ("send", "replace") and is_ranged(step.size, range_bytes)]
    if ranged:
        copied = sum(sum(range_ends(step.size, range_bytes)[:-1]) for step in ranged)
        say(f"console-side copies: {len(ranged)} files in ranges of {range_bytes / 1e6:g} MB, {format_size(copied)} "
            f"copied in all, about {format_duration(copied / (COPY_RATE * 1e6))} at {COPY_RATE:g} MB/s on top")


# The server

def busy_rows(rows):
    return [row for row in rows if row.get("device") or row.get("phase") in ("running", "stopping")]


def describe_rows(rows):
    return ", ".join(f"{row.get('job') or row.get('kind')} {row.get('name')}" for row in rows)


def number_of(options, name, default):
    # Option an options object may lack
    value = getattr(options, name, default)
    return value if isinstance(value, (int, float)) else default


def own_upload(row, paths):
    # Own upload row; the console takes it over
    return bool(paths) and row.get("name") in paths and (row.get("job") or row.get("kind")) in ("upload", "replace")


class Pace:
    # Send rate against the floor
    def __init__(self, floor, window, left, timer=None):
        self.floor, self.window, self.left = floor, window, left
        self.timer = timer or clock
        self.sent = 0
        self.samples = collections.deque([(self.timer(), 0)])

    def note(self, count):
        now = self.timer()
        self.sent += count
        self.samples.append((now, self.sent))
        while len(self.samples) > 2 and self.samples[1][0] <= now - self.window:
            self.samples.popleft()
        then, before = self.samples[0]
        if not self.floor or now - then < self.window or self.left - self.sent < RATE_MIN_LEFT:
            return
        rate = (self.sent - before) / (now - then)
        if rate < self.floor:
            raise TooSlow(f"the rate stayed at {rate / 1e6:.2f} MB/s, below the floor of {self.floor / 1e6:.2f} MB/s, "
                          f"for {self.window:g} s")


class Throttle:
    # Average send rate at or under a bound
    def __init__(self, rate):
        self.rate = rate
        self.began = clock()
        self.sent = 0

    def after(self, count):
        self.sent += count
        ahead = self.sent / self.rate - (clock() - self.began)
        if ahead > 0:
            time.sleep(ahead)


Account = collections.namedtuple("Account", "verdict text")
STAT_WORDS = re.compile(r"(\w+)=(\S+)")


def stat_figures(text):
    return {key: value for key, value in STAT_WORDS.findall(text)}


def explain_log(lines, remote):
    # What the log says about `remote`
    names = {remote, urllib.parse.quote(remote, safe="/:")}

    def mine(text):
        return any(name in text for name in names)

    lost, failed, stat = [], None, None
    for line in lines:
        key, text = line.get("key", ""), line.get("text", "")
        if key in ("wifi_lost", "wifi_lost_unnamed") or (key == "server_stopped" and "wi-fi" in text.lower()):
            lost.append(line)
        elif key == "request_failed" and mine(text):
            failed = line
        elif key == "transfer_stats_in" and mine(text):
            stat = line
    figures = stat_figures(stat.get("text", "")) if stat else {}
    cause = ((failed or {}).get("values") or {}).get("cause") or (failed or {}).get("text", "")
    radio = figures.get("wifi_end") == "0" and figures.get("wifi_start", "0") != "0"
    if lost or "os error 115" in cause or radio:
        parts = []
        if lost:
            parts.append(f"'{lost[0].get('text', '')}' at {lost[0].get('time', '?')}")
        if cause:
            parts.append(f"the request ended: {cause}")
        if radio:
            parts.append(f"the signal went from {figures['wifi_start']} bars to 0")
        return Account("wifi", "the console lost Wi-Fi (" + "; ".join(parts) + "); the server discards the part "
                       "when a request ends this way")
    if not stat:
        return Account("unknown", "")
    try:
        ms, lull_ms, lulls = float(figures["ms"]), float(figures["lull_ms"]), int(figures["lulls"])
        longest, average = float(figures["lull_max"]), float(figures["read_avg"])
    except (KeyError, ValueError):
        return Account("unknown", "")
    share = lull_ms / ms if ms > 0 else 0.0
    if lulls >= 1 and share >= CARD_LULL_SHARE:
        return Account("card", f"the card side is slow: {share * 100:.0f}% of {ms / 1000:.0f} s went in {lulls} "
                       f"lulls (longest {longest / 1000:.2f} s) with reads of {average / 1024:.0f} KiB, so the "
                       "reader waited for the card queue")
    return Account("network", f"the card side kept up ({share * 100:.0f}% of {ms / 1000:.0f} s in lulls, "
                   f"{figures.get('mb_s', '?')} MB/s): the link or the console's CPU limited it")


class Console:
    def __init__(self, config, options):
        self.config = config
        self.timeout = options.timeout
        self.retries = options.retries
        self.wait_limit = options.wait_idle
        # Minimum transfer rate floor in bytes per second.
        self.rate_floor = number_of(options, "rate_floor", RATE_FLOOR) * 1e6
        self.rate_window = number_of(options, "rate_window", RATE_WINDOW)
        self.max_reconnects = number_of(options, "max_reconnects", MAX_RECONNECTS)
        self.max_restarts = number_of(options, "max_restarts", MAX_RESTARTS)
        # Maximum upload rate in bytes per second, zero means unbounded.
        self.max_rate = number_of(options, "max_rate", 0) * 1e6
        if self.max_rate and self.rate_floor > self.max_rate / 2:
            self.rate_floor = self.max_rate / 2
        self.algo = options.algo
        self.verify = options.verify
        # Checkpoint range size in bytes, zero disables ranged uploads.
        self.range_bytes = range_bytes_of(options)
        self.copy_error = ""
        self.copy_retryable = True

    def connection(self, timeout):
        config = self.config
        if config.proxy_host:
            connection = http.client.HTTPConnection(config.proxy_host, config.proxy_port, timeout=timeout)
            connection.set_tunnel(config.host, config.port, config.proxy_headers)
        else:
            connection = http.client.HTTPConnection(config.host, config.port, timeout=timeout)
        return connection

    def head(self, extra=None):
        fields = {"Accept": "application/json", "Connection": "close", "User-Agent": USER_AGENT}
        if self.config.auth:
            fields["Authorization"] = self.config.auth
        fields.update(extra or {})
        return fields

    @staticmethod
    def target(path, query=None):
        text = urllib.parse.quote(path, safe="/:")
        if query:
            text += "?" + urllib.parse.urlencode(query, quote_via=urllib.parse.quote)
        return text

    @staticmethod
    def reply_of(response):
        headers = {key.lower(): value for key, value in response.getheaders()}
        return Reply(response.status, headers, response.read())

    def exchange(self, method, path, query=None, headers=None, body=None, reply_timeout=None, watch=None):
        connection = self.connection(self.timeout)
        try:
            with network(f"no complete answer to {method} {path}"):
                connection.request(method, self.target(path, query), body=body, headers=self.head(headers))
                self.await_reply(connection, reply_timeout or self.timeout, watch)
                return self.reply_of(connection.getresponse())
        finally:
            connection.close()

    @staticmethod
    def await_reply(connection, limit, watch=None):
        # Waits for the first reply byte, watching in steps
        began = clock()
        while True:
            left = limit - (clock() - began)
            if left <= 0:
                raise TimeoutError(f"no answer within {limit:g} s")
            if select.select([connection.sock], [], [], min(WATCH_SECONDS, left))[0]:
                return
            if watch:
                try:
                    watch(clock() - began)
                except Dropped:
                    # An answer that came meanwhile wins
                    if select.select([connection.sock], [], [], 0)[0]:
                        return
                    raise

    def watcher(self, match, what, progress=None):
        # Ends a wait when the job is unlisted
        state = {"seen": False, "gone": 0, "told": 0.0}

        def watch(elapsed):
            try:
                rows = [row for row in self.quiet(self.transfers) if match(row)]
            except (DeployError, ValueError, AttributeError, TypeError):
                return
            if rows:
                state["seen"], state["gone"] = True, 0
                if progress and elapsed - state["told"] >= PROGRESS_SECONDS:
                    state["told"] = elapsed
                    say(f"    {progress(rows[0])}")
                return
            state["gone"] += 1
            # A job never listed gets a longer grace
            if state["gone"] >= (WATCH_GONE if state["seen"] else 2 * WATCH_GONE):
                raise Dropped(f"the console no longer lists {what} and has sent no answer after {elapsed:.0f} s")

        return watch

    def check(self, reply, allow=()):
        if reply.status < 400 or reply.status in allow:
            return reply
        code, message = "", reply.body.decode("utf-8", "replace").strip()
        try:
            fault = reply.json()
            code, message = fault.get("code", ""), fault.get("error", message)
            if fault.get("detail"):
                message += f" ({fault['detail']})"
        except (ValueError, AttributeError):
            pass
        retry_after = reply.headers.get("retry-after")
        if reply.status == 401:
            asked = "the console refused the PIN" if self.config.auth else f"the console asks for a PIN: set {ENV_PIN}"
            raise Refused(401, "pin", asked + " (it is not tried again: wrong PINs lock the console out)")
        if reply.status == 429:
            raise Refused(429, code or "too_many_tries", f"locked out; retry after {retry_after or '?'} s", retry_after)
        raise Refused(reply.status, code or "error", message[:300], retry_after)

    def retrying(self, what, action, settle=False):
        delay = BACKOFF_FIRST
        for attempt in range(self.retries + 1):
            try:
                return action()
            except Dropped as error:
                failure = error
            except Refused as error:
                if not error.retryable:
                    raise
                failure = error
            if attempt == self.retries:
                break
            say(f"{what}: {failure}; trying again in {delay:g} s")
            pause(delay)
            delay = min(delay * 2, BACKOFF_MAX)
            if settle:
                self.wait_idle()
        raise failure

    def call(self, method, path, query=None, headers=None, body=None, allow=(), reply_timeout=None, settle=False,
             watching=None):
        def once():
            # A new watch for every try
            return self.check(self.exchange(method, path, query, headers, body, reply_timeout,
                                            watching() if watching else None), allow)

        return self.retrying(f"{method} {path}", once, settle)

    def info(self):
        return self.call("GET", "/:api/info").json()

    def transfers(self):
        return self.call("GET", "/:api/transfers").json()

    def wait_idle(self, limit=None, skip=()):
        # skip: paths whose own rows are ignored
        limit = self.wait_limit if limit is None else limit
        waited, delay = 0.0, IDLE_POLL_FIRST
        while True:
            busy = [row for row in busy_rows(self.transfers()) if not own_upload(row, skip)]
            if not busy:
                return
            if waited >= limit:
                raise DeployError(f"the console stays busy: {describe_rows(busy)}")
            step = min(delay, max(limit - waited, 1.0))
            say(f"the console is busy with {describe_rows(busy)}; waiting {step:g} s")
            pause(step)
            waited += step
            delay = min(delay * 1.5, IDLE_POLL_MAX)

    def tree(self, path, depth=WALK_DEPTH):
        reply = self.call("GET", "/:api/tree", {"path": path, "depth": depth}, allow=(404,))
        if reply.status == 404:
            return None
        entries = {}
        for line in reply.body.decode("utf-8").splitlines():
            if not line.strip():
                continue
            row = json.loads(line)
            if "code" in row:
                raise DeployError(f"the console could not list {row.get('path', path)}: {row.get('error', row['code'])}")
            entries[row["path"]] = None if row.get("dir") else row.get("size", 0)
        return entries

    def hash(self, path, size, algo=None):
        algo = algo or self.algo
        timeout = self.timeout + size / HASH_FLOOR_RATE

        def hashing(row):
            return f"the console is hashing {posixpath.basename(path)}: {row.get('done', 0):,} of {row.get('total') or size:,} bytes"

        def watching():
            return self.watcher(lambda row: row.get("name") == path and (row.get("job") or row.get("kind")) == "hash",
                                f"a hash of {path}", hashing)

        reply = self.call("GET", "/:api/hash", {"path": path, "algo": algo}, reply_timeout=timeout, settle=True,
                          watching=watching)
        return reply.json()[algo]

    def make_folder(self, path):
        self.call("MKCOL", path, allow=(405,))

    def delete(self, path):
        self.call("DELETE", path, allow=(404,))

    def fetch(self, path):
        return self.call("GET", path).body

    def head_bytes(self, path, count=CIA_HEAD_BYTES):
        return self.call("GET", path, headers={"Range": f"bytes=0-{count - 1}"}).body[:count]

    def titles(self):
        body = self.call("GET", "/:api/titles").json()
        return body.get("reading", 0), body.get("titles", [])

    def recent(self):
        return self.call("GET", "/:api/recent").json()

    def installs_ended(self):
        installs = self.info().get("installs") or {}
        return installs.get("ok", 0) + installs.get("failed", 0)

    def part_received(self, path, size):
        return self.call("GET", "/:api/part", {"path": path, "size": size}).json()["received"]

    def part_length(self, path):
        # No size: nothing counts as stale
        return self.call("GET", "/:api/part", {"path": path}).json()["received"]

    def discard_part(self, path):
        self.call("DELETE", "/:api/part", {"path": path}, allow=(404,))

    def free_bytes(self):
        return (self.info().get("sd") or {}).get("free")

    def patiently(self, action, what="the console"):
        # A lost link comes back; one try each
        waited = 0.0
        while True:
            try:
                return self.quiet(action)
            except (Dropped, Refused) as error:
                if isinstance(error, Refused) and not error.retryable:
                    raise
                if waited >= RECOVERY_SECONDS:
                    raise
                if not waited:
                    say(f"    {what} does not answer: {error}; waiting up to {RECOVERY_SECONDS:g} s")
                pause(RECOVERY_POLL)
                waited += RECOVERY_POLL

    def file_length(self, path):
        return (self.tree(path, 0) or {}).get(path)

    def copy_part(self, source, target, size, skip=()):
        return self.copy_on_card(part_name(source), part_name(target), size, "F", lambda: self.part_length(target), skip)

    def copy_file(self, source, target, size):
        # A half copy of an earlier try may hold the name
        return self.copy_on_card(source, target, size, "T", lambda: self.file_length(target))

    def copy_on_card(self, source, target, size, overwrite, length, skip=()):
        # One COPY; the length read back counts
        self.copy_error = ""
        self.copy_retryable = True
        limit = COPY_REPLY_SECONDS + size / COPY_FLOOR_RATE
        headers = {"Destination": self.target(target), "Overwrite": overwrite}

        def copying(row):
            return f"the console is copying: {row.get('done', 0):,} of {row.get('total') or size:,} bytes"

        def watching():
            return self.watcher(lambda row: (row.get("job") or row.get("kind")) == "copy",
                                f"the copy to {posixpath.basename(target)}", copying)

        self.patiently(lambda: self.wait_idle(limit, skip))
        try:
            self.quiet(lambda: self.call("COPY", source, headers=headers, reply_timeout=limit,
                                         watching=watching))
        except Dropped as error:
            self.copy_error = str(error)
        except Refused as error:
            self.copy_error = str(error)
            self.copy_retryable = error.retryable
        # The console copies in its own time
        self.patiently(lambda: self.wait_idle(limit, skip))
        return self.patiently(length) == size

    def quiet(self, action):
        # One try, no backoff
        kept, self.retries = self.retries, 0
        try:
            return action()
        finally:
            self.retries = kept

    def listed(self, path):
        # Upload row of `path` shown; None if unread
        try:
            rows = self.quiet(self.transfers)
            return any(own_upload(row, (path,)) for row in rows)
        except (DeployError, ValueError, AttributeError, TypeError):
            return None

    def log_mark(self):
        # The log's sequence now; None if unread
        try:
            return self.quiet(lambda: self.call("GET", "/:api/log", {"since": LOG_NOW}).json())["seq"]
        except (DeployError, ValueError, KeyError, TypeError):
            return None

    def log_since(self, mark):
        try:
            return self.quiet(lambda: self.call("GET", "/:api/log", {"since": mark}).json()).get("lines", [])
        except (DeployError, ValueError, AttributeError):
            return []

    def describe_break(self, path):
        # The console's own account; never fatal
        try:
            rows = [row for row in self.transfers() if row.get("name") == path]
            lines = [row for row in self.recent() if row.get("name") == path]
        except (DeployError, ValueError, AttributeError):
            return ""
        said = []
        if rows:
            said.append(f"it lists the upload as {rows[0].get('phase', '?')}")
        if lines:
            last = lines[-1]
            said.append(f"its last activity line is {last.get('state', '?')}"
                        + (f" ({last['message']})" if last.get("message") else ""))
        return "; ".join(said)

    def put_bytes(self, path, data):
        self.call("PUT", path, body=data, reply_timeout=PUT_REPLY_SECONDS)

    def upload(self, remote, local, size, start, replace, progress=None, floor=True, end=None):
        # An `end` below `size` sends one range of the file
        end = size if end is None else end
        headers = {"Content-Type": "application/octet-stream", "Content-Length": str(end - start)}
        if size:
            headers["Content-Range"] = f"bytes {start}-{end - 1}/{size}"
        if not replace:
            headers["If-None-Match"] = "*"
        connection = self.connection(max(self.timeout, UPLOAD_STALL_SECONDS))
        try:
            try:
                with network("could not send the request"):
                    connection.putrequest("PUT", self.target(remote), skip_accept_encoding=True)
                    for name, value in self.head(headers).items():
                        connection.putheader(name, value)
                    connection.endheaders()
                pace = Pace(self.rate_floor if floor else 0, self.rate_window, end - start)
                throttle = Throttle(self.max_rate) if self.max_rate else None
                self.send_body(connection, local, start, end - start, progress, pace, throttle)
                with network(f"no complete answer to PUT {remote}"):
                    self.await_reply(connection, PUT_REPLY_SECONDS + (end - start) / PUT_FLOOR_RATE,
                                     self.watcher(lambda row: own_upload(row, (remote,)), f"the upload of {remote}"))
                    connection.sock.settimeout(self.timeout)
                    reply = self.reply_of(connection.getresponse())
            except Answered as answered:
                reply = answered.reply
            except TooSlow:
                raise
            except Dropped:
                reply = self.early_answer(connection)
                if reply is None:
                    raise
        finally:
            connection.close()
        return self.check(reply)

    @staticmethod
    def early_answer(connection):
        try:
            connection.sock.settimeout(EARLY_ANSWER_SECONDS)
            return Console.reply_of(connection.getresponse())
        except (OSError, http.client.HTTPException, AttributeError):
            return None

    @staticmethod
    def send_body(connection, local, start, length, progress, pace=None, throttle=None):
        # A bound sends in steps of about 50 ms
        step = CHUNK if not throttle else max(4096, min(CHUNK, int(throttle.rate * 0.05)))
        with open(local, "rb") as handle:
            handle.seek(start)
            left = length
            while left > 0:
                data = handle.read(min(step, left))
                if not data:
                    raise DeployError(f"{local} is shorter than it was when the plan was made")
                # Poll socket for an early server reply before sending stops.
                if select.select([connection.sock], [], [], 0)[0]:
                    with network("the console closed the connection while the body was being sent"):
                        raise Answered(Console.reply_of(connection.getresponse()))
                with network("the connection broke while sending"):
                    connection.send(data)
                left -= len(data)
                if progress:
                    progress(len(data))
                if pace:
                    pace.note(len(data))
                if throttle:
                    throttle.after(len(data))

    def download(self, remote, destination):
        def once():
            connection = self.connection(self.timeout)
            try:
                with network("could not start the download"):
                    connection.request("GET", self.target(remote), headers=self.head())
                    response = connection.getresponse()
                if response.status >= 400:
                    with network("no complete error answer"):
                        self.check(self.reply_of(response))
                with open(destination, "wb") as handle:
                    while True:
                        with network("the download broke"):
                            data = response.read(CHUNK)
                        if not data:
                            return handle.tell()
                        handle.write(data)
            finally:
                connection.close()

        return self.retrying(f"GET {remote}", once)


# Sending files

class Progress:
    def __init__(self, label, size, start):
        self.label, self.size, self.sent, self.start = label, size, 0, start
        self.began = self.last = clock()

    def __call__(self, count):
        self.sent += count
        now = clock()
        if now - self.last >= PROGRESS_SECONDS:
            self.last = now
            done = self.start + self.sent
            rate = self.sent / max(now - self.began, 1e-6) / 1e6
            say(f"    {self.label}: {done * 100 // max(self.size, 1)}% ({done:,} of {self.size:,} bytes), {rate:.2f} MB/s")


class Checkpoints:
    # Copies of one file's partial file, in two alternating names
    def __init__(self, console, remote, local, size, algo):
        self.console, self.remote, self.local, self.size, self.algo = console, remote, local, size, algo
        self.step = console.range_bytes
        self.names = copy_names(remote)
        # Copies whole and a prefix of the file, by length
        self.known = {}
        self.protected = 0

    @staticmethod
    def label(name):
        return posixpath.basename(part_name(name))

    def read(self):
        # The known copies as the console holds them now
        for name in list(self.known):
            length = self.console.patiently(lambda: self.console.part_length(name))
            if length != self.known[name]:
                say(f"    the copy {self.label(name)} holds {length:,} bytes, not the {self.known[name]:,} it was "
                    "made with: not used")
                del self.known[name]
        self.protected = max(self.known.values(), default=0)
        return dict(self.known)

    def newest(self):
        return max(self.read().values(), default=0)

    def due(self, start):
        # Half a range since the copy, and left
        return start - self.protected >= self.step // 2 and self.size - start >= self.step // 2

    def copy(self, source, target, length):
        # True when the target holds `length` bytes
        console = self.console
        for attempt in range(1, COPY_TRIES + 1):
            if console.copy_part(source, target, length, (self.remote,)):
                return True
            say(f"    copy {attempt} of {COPY_TRIES} did not arrive: "
                f"{console.copy_error or 'the console holds no whole copy'}")
            console.patiently(lambda: console.discard_part(target))
            # Stop retrying permanent refusals such as 404 or 403.
            if not getattr(console, "copy_retryable", True):
                say(f"    COPY {part_name(source)} -> {part_name(target)} (Overwrite: F) "
                    "was refused permanently; not retrying")
                break
            pause(RECONNECT_PAUSE)
        return False

    def keep(self, held):
        # The older gives way; the newer stays
        console = self.console
        known = self.read()
        length = console.patiently(lambda: console.part_length(self.remote))
        if length != held:
            raise Dropped(f"the partial file holds {length:,} bytes, not {held:,}")
        free = console.patiently(console.free_bytes)
        if free is not None and free < held + COPY_ROOM:
            say(f"    no copy kept: the card has {free:,} bytes free and the copy needs {held + COPY_ROOM:,}")
            return
        slot = min(self.names, key=lambda name: known.get(name, 0))
        console.patiently(lambda: console.discard_part(slot))
        self.known.pop(slot, None)
        say(f"  keep     the first {held:,} bytes as {self.label(slot)} at {stamp()}")
        if self.copy(self.remote, slot, held):
            self.known[slot] = held
            self.protected = max(self.known.values())
        else:
            say("    no copy kept: the upload goes on without it")
            self.protected = max(self.known.values(), default=0)

    def restore(self):
        # The newest copy back; its length, or 0
        console = self.console
        known = self.read()
        console.patiently(lambda: console.discard_part(self.remote))
        if not known:
            return 0
        name = max(known, key=known.get)
        say(f"  restore  the partial file from {self.label(name)}: {known[name]:,} bytes at {stamp()}")
        if not self.copy(name, self.remote, known[name]):
            raise DeployError(f"the console could not restore {self.remote} from {self.label(name)}; "
                              "the copies stay for the next run")
        return known[name]

    def resume(self, start):
        # Copies left earlier: the newest prefix is used
        console = self.console
        left = sorted(((console.patiently(lambda: console.part_length(name)), name) for name in self.names),
                      reverse=True)
        for length, name in left:
            if not length:
                continue
            if self.known:
                reason = "the newer copy is used"
            elif length >= self.size:
                reason = "as long as the whole file"
            elif console.hash(part_name(name), length, self.algo) != file_digest(self.local, self.algo, length):
                reason = f"not a prefix of {self.local.name}"
            else:
                self.known[name] = length
                say(f"    {self.label(name)} of {length:,} bytes, left by an earlier run, is a prefix of the file")
                continue
            say(f"    removing {self.label(name)} of {length:,} bytes: {reason}")
            console.patiently(lambda: console.discard_part(name))
        self.protected = max(self.known.values(), default=0)
        if self.protected > start:
            return self.restore()
        return start


class Sender:
    def __init__(self, console, options):
        self.console = console
        self.algo = options.algo
        self.verify = options.verify
        self.sent_bytes = 0
        self.sent_files = 0
        self.copied_files = 0
        self.copied_bytes = 0
        self.skipped = 0
        # Disable resuming after a slow partial file was lost.
        self.resume_off = False
        self.parts_lost = 0
        self.reconnects = 0
        self.restarts = 0
        # Track ranged uploads and checkpoint copies until verification succeeds.
        self.ranged = set()
        self.pending = []

    def leftover_offset(self, remote, local, size):
        console = self.console
        received = console.part_received(remote, size)
        if received <= 0:
            return 0
        if received >= size:
            console.discard_part(remote)
            return 0
        if self.resume_off:
            say(f"    not resuming: the console lost the part of a resumed request earlier in this run; "
                f"discarding {received:,} bytes")
            console.discard_part(remote)
            return 0
        held = console.hash(part_name(remote), received, self.algo)
        if held != file_digest(local, self.algo, received):
            say(f"    the part on the console is not a prefix of {local.name}: starting again")
            console.discard_part(remote)
            return 0
        return received

    def resync(self, remote, size, began, progress):
        # What the console holds after a break
        console = self.console
        length = console.part_length(remote)
        if length >= size:
            say(f"    the console's part is {length:,} bytes, the whole file's size: it was not cut back after the "
                "break, so the bytes that arrived are unknown and the console drops it when asked")
        held = console.part_received(remote, size)
        say(f"    the console holds {held:,} of {size:,} bytes")
        sent = began + progress.sent
        # A resume had a part; a fresh send needs bytes
        if held == 0 and (began > 0 or progress.sent >= LOST_PART_BYTES):
            self.parts_lost += 1
            said = console.describe_break(remote)
            say(f"    the console discarded the part: it holds 0 bytes after {sent:,} were sent"
                + (f" ({said})" if said else ""))
            if began > 0 and not self.resume_off:
                self.resume_off = True
                say("    that request was a resume: resuming is off for the rest of this run, "
                    "and the files that follow are sent whole")
        if held and self.resume_off:
            say(f"    not resuming: discarding the {held:,} bytes the console holds")
            console.discard_part(remote)
            held = 0
        return held

    def account(self, remote, mark, wait=0.0):
        # Names the log's cause; waits for the end
        if mark is None:
            return Account("unknown", "")
        console = self.console
        waited, announced = 0.0, False
        while True:
            listed = console.listed(remote) if wait else False
            lines = console.log_since(mark)
            found = explain_log(lines, remote)
            if found.verdict != "unknown" or listed is False or waited >= wait:
                break
            if not announced:
                say(f"    waiting up to {wait:g} s for the console to end the upload and write its summary")
                announced = True
            step = min(LOG_POLL_PAUSE, wait - waited)
            pause(step)
            waited += step
        if found.text:
            after = f" (after waiting {waited:g} s for the console to end the upload)" if waited else ""
            say(f"    console log: {found.text}{after}")
            return found
        looked = f"after looking {waited:g} s" if waited else "at once"
        ended = "the console had ended the upload" if listed is False else "the console still listed the upload"
        verbose = any(line.get("level") == "verbose" for line in lines)
        hint = "" if verbose or not lines else "; none of them is verbose, so the log level may hide the summary"
        say(f"    console log: no entry names a cause {looked}: {ended}; {len(lines)} lines read since "
            f"the upload began{hint}")
        return found

    def checkpoints(self, remote, local, size, held):
        # Copies of a ranged file, if the card has room
        console = self.console
        if not is_ranged(size, console.range_bytes):
            return None
        free = console.patiently(console.free_bytes)
        need = copy_peak(size, console.range_bytes) - held
        if free is not None and free < need + COPY_ROOM:
            say(f"    no copies on the console: the card has {free:,} bytes free and the copies need up to "
                f"{need + COPY_ROOM:,}")
            return None
        return Checkpoints(console, remote, local, size, self.algo)

    def recover(self, copies, remote, size):
        # After a break: the part, restored if lost
        console = self.console
        held = console.patiently(lambda: console.part_received(remote, size))
        newest = copies.newest()
        say(f"    the console holds {held:,} of {size:,} bytes; its newest copy holds {newest:,}")
        if held >= newest:
            if not held and not newest:
                say("    the console has no partial file and no copy yet: the file starts again")
            return held
        say("    the console lost the partial file: restoring it from the newest copy")
        return copies.restore()

    def discard_copies(self, remote):
        # Directly, not through the undo space
        console = self.console
        for name in copy_names(remote):
            if console.patiently(lambda: console.part_length(name)):
                console.patiently(lambda: console.discard_part(name))
                say(f"  removed  the copy {posixpath.basename(part_name(name))}")

    def verified(self, step):
        # The file is checked; its copies go
        if step.remote not in self.ranged:
            return
        if self.verify == "hash":
            self.discard_copies(step.remote)
        else:
            self.pending.append(step.remote)

    def finish_copies(self):
        # After the size check of the run
        for remote in self.pending:
            self.discard_copies(remote)
        self.pending = []

    def put(self, remote, local, size, replace, held):
        console = self.console
        start = self.leftover_offset(remote, local, size) if held else 0
        # Create checkpoint copies when uploading large files in ranges.
        copies = self.checkpoints(remote, local, size, start)
        if copies:
            self.ranged.add(remote)
            start = copies.resume(start)
        if start:
            say(f"    resuming at {start:,} of {size:,} bytes")
        failures, delay, reconnects, restarts, calm = 0, BACKOFF_FIRST, 0, 0, False
        first, stop = 0, 0
        while True:
            console.wait_idle(skip=(remote,))
            progress = Progress(posixpath.basename(remote), size, start)
            began = start
            # A new range, or one after a restore
            fresh = copies is not None and (start >= stop or start < first)
            end = size if copies is None else (range_end(start, size, console.range_bytes) if fresh else stop)
            mark = None
            try:
                if fresh:
                    if copies.due(start):
                        copies.keep(start)
                    first, stop = start, end
                mark = console.log_mark() if end - start >= LOG_MIN_BYTES else None
                reply = console.upload(remote, local, size, start, replace, progress, not calm, end)
                self.sent_bytes += end - start
                if end >= size:
                    return True
                got = self.received(reply)
                if got != end:
                    raise Dropped(f"the console reports {got} bytes after the range that ends at {end:,}")
                start, failures, delay = end, 0, BACKOFF_FIRST
                continue
            except Refused as error:
                if error.code == "destination_exists" and not replace:
                    say("    the file is on the console already: comparing it")
                    return False
                if not error.retryable:
                    raise
                failure = error
            except TooSlow as error:
                # Deliberate close; the log tells which side is slow
                said = self.account(remote, mark, LOG_WAIT)
                sent = began + progress.sent
                slow_part = said.verdict == "card" or (said.verdict == "unknown" and sent < RESTART_BYTES)
                if slow_part and restarts < console.max_restarts:
                    restarts += 1
                    self.restarts += 1
                    say(f"    {error}; discarding the slow partial file and "
                        f"{'restoring it from the newest copy' if copies else 'sending the file again'} "
                        f"(restart {restarts} of {console.max_restarts})")
                    if copies:
                        start = copies.restore()
                    else:
                        console.discard_part(remote)
                        start = 0
                else:
                    # Calm ends the watching before the bound runs out
                    reconnects += 1
                    self.reconnects += 1
                    say(f"    {error}; reconnecting ({reconnects} of {console.max_reconnects})")
                    pause(RECONNECT_PAUSE)
                    start = (self.recover(copies, remote, size) if copies
                             else self.resync(remote, size, began, progress))
                # Calm ends the watching
                calm = (restarts >= console.max_restarts and reconnects >= console.max_reconnects) or (
                    reconnects >= console.max_reconnects and not slow_part)
                if calm:
                    say("    no further restart or reconnect applies to this file: the next connection stays as it is")
                continue
            except Dropped as error:
                failure = error
            failures += 1
            if failures > console.retries:
                self.account(remote, mark)
                raise failure
            say(f"    {failure}; trying again in {delay:g} s")
            pause(delay)
            delay = min(delay * 2, BACKOFF_MAX)
            start = self.recover(copies, remote, size) if copies else self.resync(remote, size, began, progress)
            if isinstance(failure, Dropped):
                self.account(remote, mark)

    @staticmethod
    def received(reply):
        # Bytes the console says it holds after a range
        try:
            return reply.json().get("received")
        except (ValueError, AttributeError):
            return None

    def deliver(self, step):
        replace = step.action != "send"
        if step.action == "skip":
            self.skipped += 1
            say(f"  same     {step.remote} (size only)")
            return
        if step.action == "check":
            if self.console.hash(step.remote, step.size, self.algo) == self.wanted(step):
                self.skipped += 1
                say(f"  same     {step.remote}")
                return
            replace = True
            say(f"  differs  {step.remote}")
        if step.source:
            if self.copied_on_card(step):
                return
            if step.local is None:
                raise DeployError(f"{step.remote} was not copied from {step.source}; it is never sent, so run again")
            replace = self.console.file_length(step.remote) is not None
        say(f"  {'replace' if replace else 'send':<8} {step.remote}  {step.size:,} bytes")
        began, before = clock(), self.sent_bytes
        if not self.put(step.remote, step.local, step.size, replace, step.held):
            if self.verify == "size" or self.console.hash(step.remote, step.size, self.algo) == file_digest(
                    step.local, self.algo):
                self.skipped += 1
                return
            self.put(step.remote, step.local, step.size, True, 0)
        if self.verify == "hash":
            self.confirm(step)
        self.verified(step)
        self.sent_files += 1
        seconds = max(clock() - began, 1e-6)
        say(f"    done in {format_duration(seconds)} ({(self.sent_bytes - before) / seconds / 1e6:.2f} MB/s)")

    def wanted(self, step):
        # The digest a file must have on the card; one without a local file equals its source there
        if step.local is None:
            return self.console.hash(step.source, step.size, self.algo)
        return file_digest(step.local, self.algo)

    def copied_on_card(self, step):
        # True when the console's own copy equals the local file
        console, mine = self.console, self.wanted(step)
        # A wrong copy, once replaced, takes room among the undo entries of the card's owner
        if step.local and step.size < COPY_CHECK_BYTES and console.hash(step.source, step.size, self.algo) != mine:
            say(f"  {step.source} differs from the local file: sending the file")
            return False
        say(f"  copy     {step.remote}  {step.size:,} bytes  (on the card, from {step.source})")
        began = clock()
        for attempt in range(1, COPY_TRIES + 1):
            if console.copy_file(step.source, step.remote, step.size):
                break
            say(f"    copy {attempt} of {COPY_TRIES} did not arrive: "
                f"{console.copy_error or 'the file on the card is shorter'}")
        else:
            say("    the card made no copy" + (": sending the file" if step.local else ""))
            return False
        seconds = max(clock() - began, 1e-6)
        if console.hash(step.remote, step.size, self.algo) != mine:
            say(f"    the copy differs from {step.source}" if step.local is None else
                f"    {step.source} differs from the local file: sending the file")
            return False
        self.copied_files += 1
        self.copied_bytes += step.size
        say(f"    copied in {format_duration(seconds)} ({step.size / seconds / 1e6:.2f} MB/s)")
        return True

    def confirm(self, step):
        console = self.console
        mine = file_digest(step.local, self.algo)
        if console.hash(step.remote, step.size, self.algo) == mine:
            return
        say(f"    the console's {self.algo} differs: sending {step.remote} again")
        # Copies of a failed file are not trusted
        if step.remote in self.ranged:
            self.discard_copies(step.remote)
        self.put(step.remote, step.local, step.size, True, 0)
        if console.hash(step.remote, step.size, self.algo) != mine:
            raise DeployError(f"{step.remote} still differs after a second send; the card or the link is at fault")


def check_free_space(console, steps):
    free = (console.info().get("sd") or {}).get("free")
    figure = totals(steps)
    largest = max([step.size for step in steps if step.action == "replace"] or [0])
    needed = figure["send_bytes"] + figure["copy_bytes"] + largest
    if free is not None and needed > free:
        raise DeployError(f"the card has {free:,} bytes free and this run needs about {needed:,}")


def check_sizes(console, steps):
    sent = [step for step in steps if step.action in ("send", "replace")]
    seen = {}
    for folder in sorted({posixpath.dirname(step.remote) for step in sent}):
        seen.update(console.tree(folder, 1) or {})
    wrong = [step.remote for step in sent if seen.get(step.remote) != step.size]
    if wrong:
        raise DeployError("size differs on the console after sending: " + ", ".join(wrong))


def remove_extras(console, extras, requested, confirmed, roots):
    if not extras:
        return 0
    say("entries on the console that are not in the local set:")
    for step in extras:
        say(f"  extra    {step.remote}" + (f"  ({step.note})" if step.note else ""))
    if not requested:
        say("kept: nothing on the console is deleted without --delete-extra and --yes")
        return 0
    if not confirmed:
        say("nothing deleted: --delete-extra needs --yes to act on the list above")
        return 0
    for step in extras:
        if not under(step.remote, roots):
            raise DeployError(f"refusing to delete {step.remote}: outside the managed folders")
        say(f"  delete   {step.remote}")
        # Discard checkpoint copies directly instead of deleting regular paths.
        target = copy_target(step.remote)
        if target:
            console.discard_part(target)
        else:
            console.delete(step.remote)
    return len(extras)


def run_steps(console, options, steps, roots=(), delete_extra=False, confirmed=False):
    sender = Sender(console, options)
    extras = [step for step in steps if step.action == "extra"]
    files = [step for step in steps if step.action in ("copy", "send", "replace", "check", "skip")]
    left = [step for step in steps if step.action == "leave"]
    began = clock()
    console.wait_idle(skip={step.remote for step in files})
    check_free_space(console, steps)
    if left:
        say("left out by name, not sent:")
        for step in left:
            say(f"  leave    {step.remote}  {step.size:,} bytes  ({step.note})")
        say(f"  {len(left)} files, {format_size(sum(step.size for step in left))}")
    for step in [step for step in steps if step.action == "mkdir"]:
        say(f"  mkdir    {step.remote}")
        console.make_folder(step.remote)
    for index, step in enumerate(files, 1):
        say(f"[{index}/{len(files)}]")
        sender.deliver(step)
    if options.verify == "size":
        check_sizes(console, steps)
    sender.finish_copies()
    deleted = remove_extras(console, extras, delete_extra, confirmed, roots)
    seconds = max(clock() - began, 1e-6)
    if sender.copied_files:
        say(f"copied on the card: {sender.copied_files} files, {sender.copied_bytes:,} bytes")
    say(f"done: sent {sender.sent_files} files, {sender.sent_bytes:,} bytes in {format_duration(seconds)} "
        f"({sender.sent_bytes / seconds / 1e6:.2f} MB/s); skipped {sender.skipped}; deleted {deleted}")


# Commands

def connect(options, environ):
    return Console(settle_config(options, environ), options)


def refuse_compare(options, command):
    if options.compare:
        raise ConfigError(f"--compare applies to push-build, sync-data, send-file and fetch-logs, not {command}")


def read_game_tree(console):
    tree = console.tree(GAME_ROOT)
    if tree is None:
        return console.tree("/3ds", 0) or {}
    tree["/3ds"] = None
    return tree


def read_folders(console, items):
    remote = {}
    for folder in sorted({posixpath.dirname(item.remote) for item in items}):
        listing = console.tree(folder, 1)
        if listing is not None:
            remote.update(listing)
            remote.update({parent: None for parent in ancestors(folder + "/x")})
            continue
        for parent in ancestors(folder + "/x"):
            if parent not in remote:
                found = console.tree(parent, 0)
                if found is None:
                    break
                remote.update(found)
    return remote


def ensure_folder(console, path):
    for parent in ancestors(path + "/x"):
        if console.tree(parent, 0) is None:
            say(f"  mkdir    {parent}")
            console.make_folder(parent)


# Required and optional game files collected from an emulator run.
GAME_FILES = Path(__file__).with_name("game-files.list")
MISSING_NAMES = 40


@dataclass
class GameFiles:
    required: list
    optional: list

    def root_names(self):
        # root-level names that are not patterns: the sync sends them from the game directory
        return [name for name in self.required + self.optional if "/" not in name and not set("*?[") & set(name)]


def load_game_files(environ=None):
    # "required PATH" or "optional PATH" per line, PATH below the game folder; # starts a comment
    path = Path((environ or {}).get(ENV_GAME_FILES) or GAME_FILES)
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise ConfigError(f"the list of the game's files {path}: {error.strerror or error}") from None
    kinds = {"required": [], "optional": []}
    for number, line in enumerate(text.splitlines(), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        parts = line.split(None, 1)
        if len(parts) != 2 or parts[0] not in kinds or parts[1].startswith("/") or "\\" in parts[1]:
            raise ConfigError(f"{path}:{number}: expected 'required PATH' or 'optional PATH' with a relative path")
        if parts[0] == "required" and set("*?[") & set(parts[1]):
            raise ConfigError(f"{path}:{number}: a required line names one file, not a pattern")
        kinds[parts[0]].append(parts[1])
    return GameFiles(kinds["required"], kinds["optional"])


def present_files(listing):
    # lower-case names below the game folder of the files in a tree listing
    prefix = GAME_ROOT + "/"
    return {path[len(prefix):].lower() for path, size in listing.items() if size is not None and path.startswith(prefix)}


def missing_required(game, present):
    return [name for name in game.required if name.lower() not in present]


def say_missing(game, missing, indent=""):
    # every missing name, or the counts per folder and the first names when there are many
    say(f"{indent}WARNING: {len(missing)} of {len(game.required)} required game files are missing on the card; the game "
        "faults or runs wrong without them:")
    if len(missing) > MISSING_NAMES:
        folders = collections.Counter(name.split("/", 1)[0] if "/" in name else "(root)" for name in missing)
        say(f"{indent}  by folder: " + ", ".join(f"{folder} {count}" for folder, count in sorted(folders.items())))
    for name in missing[:MISSING_NAMES]:
        say(f"{indent}  {name}")
    if len(missing) > MISSING_NAMES:
        say(f"{indent}  and {len(missing) - MISSING_NAMES} more")


def card_missing(console, environ):
    # (list, missing names, None) or (list, None, why) when the card cannot be listed
    game = load_game_files(environ)
    if not game.required:
        return game, [], None
    try:
        return game, missing_required(game, present_files(read_game_tree(console))), None
    except DeployError as error:
        return game, None, str(error)


def command_status(options, environ):
    refuse_compare(options, "status")
    title = title_of(options)
    if options.dry_run:
        say("plan: status")
        say("  GET /:api/info, /:api/transfers and /:api/titles; nothing is sent")
        say(f"  GET /:api/tree for {GAME_ROOT} to name the required game files missing on the card; nothing is sent")
        return 0
    console = connect(options, environ)
    console.retries = 0
    info = console.info()
    say(f"console: {info.get('name')} {info.get('version')}, {info.get('model')}, firmware {info.get('firmware')}")
    battery = info.get("battery")
    power = "no battery reading" if battery is None else f"battery {battery}{' (charging)' if info.get('charging') else ''}"
    say(f"uptime: {format_duration(info.get('uptime', 0))}; wifi {info.get('wifi')} of 3; {power}")
    card = info.get("sd") or {}
    if card:
        say(f"sd card: {card.get('free', 0):,} bytes free of {card.get('total', 0):,} "
            f"({card.get('free', 0) / 2**30:.1f} of {card.get('total', 0) / 2**30:.1f} GiB)")
    installs = info.get("installs") or {}
    say(f"installs: {installs.get('ok', 0)} done, {installs.get('failed', 0)} failed, {installs.get('queued', 0)} queued")
    rows = console.transfers()
    busy = busy_rows(rows)
    if busy:
        say(f"transfers: busy with {describe_rows(busy)}")
    elif rows:
        say(f"transfers: idle ({len(rows)} held or queued: {describe_rows(rows)})")
    else:
        say("transfers: idle")
    say(title_line(console, title))
    game, missing, why = card_missing(console, environ)
    if why is not None:
        say(f"game files: the card could not be listed ({why})")
    elif missing:
        say_missing(game, missing)
    elif game.required:
        say(f"game files: all {len(game.required)} required files are on the card")
    return 0


def title_line(console, title):
    media = title_media(title)
    try:
        reading, titles = console.titles()
    except DeployError as error:
        return f"title {title:016X}: the console's title list is unavailable ({error})"
    row = installed_row(titles, title)
    lag = f"; {reading} titles are still being read, so the list may lag" if reading else ""
    if row is None:
        return f"title {title:016X}: not installed on {media}{lag}"
    return (f"title {title:016X}: installed on {media}, version {version_text(row.get('version', 0))}, "
            f"{row.get('size', 0):,} bytes{lag}")


def title_of(options):
    if options.title is not None:
        return parse_title(options.title)
    if TITLE_ID is None:
        raise ConfigError(f"no title is known for {GAME_ROOT}: give --title with the build's GTASA_3DS_TITLE_ID")
    return TITLE_ID


def command_push_build(options, environ):
    items = []
    for local_text, remote in options.put:
        local, suffix = Path(local_text), Path(local_text).suffix.lower()
        if suffix not in BUILD_SUFFIXES:
            raise ConfigError(f"{local}: only {' and '.join(BUILD_SUFFIXES)} files go up as builds")
        if not local.is_file():
            raise ConfigError(f"{local} is not a file")
        if not remote.startswith("/") or posixpath.normpath(remote) != remote or not remote.lower().endswith(suffix):
            raise ConfigError(f"{remote}: the SD path must be absolute, tidy and end in {suffix}")
        items.append(LocalFile(remote, local, local.stat().st_size))
    check_names(items)
    offline = options.dry_run and not options.compare
    console = None if offline else connect(options, environ)
    steps = build_plan(items, {} if offline else read_folders(console, items), [], options.verify)
    if options.dry_run:
        print_plan("push-build", steps, options.rate, offline, range_bytes=range_bytes_of(options))
        return 0
    run_steps(console, options, steps)
    return 0


def exclude_patterns(options):
    patterns = ([] if options.no_default_excludes else list(DEFAULT_EXCLUDES)) + list(options.exclude or [])
    if any(not pattern.strip() for pattern in patterns):
        raise ConfigError("--exclude needs a non-empty pattern")
    return patterns


def prepare_pack(options):
    # The packed cache as a local file for the plan
    cache = options.pack_cache
    if not cache.is_file():
        raise ConfigError(f"the texture cache {cache} is not a file")
    if cache.name != CACHE_NAME:
        raise ConfigError(f"{cache}: the archive must hold {CACHE_NAME}; the file's name is what the game opens")
    problem = dictionary_problem(options.pack_dictionary)
    if problem:
        raise ConfigError(problem)
    if options.pack_dictionary > PACK_ADVISED_MIB:
        say(f"note: a dictionary above {PACK_ADVISED_MIB} MiB is more than the file server advises")
    program = find_sevenzip(options.sevenzip)
    if program is None:
        raise ConfigError(f"no 7z program found ({', '.join(SEVENZIP_NAMES)}): install one, name it with --sevenzip, "
                          "or send a ready archive with send-file")
    directory = options.pack_dir or Path(tempfile.gettempdir()) / "console-deploy-pack"
    archive, size = pack_cache(program, cache, directory, options.pack_dictionary, build=not options.dry_run)
    if options.dry_run and not archive.is_file():
        say(f"pack: {cache.name} would be built into {archive} with {program} (LZMA2, dictionary "
            f"{options.pack_dictionary} MiB) before sending; the plan counts the cache's size, an upper bound")
    return LocalFile(PACK_REMOTE, archive, size)


def command_sync_data(options, environ):
    if options.game_dir is None and options.cache is None and options.pack_cache is None and not options.copy_cache:
        raise ConfigError("give --game-dir, --cache, --pack-cache, --copy-cache or a combination")
    if (options.cache is not None) + (options.pack_cache is not None) + options.copy_cache > 1:
        raise ConfigError("--cache, --pack-cache and --copy-cache are three ways to fill the texture cache: give one")
    if options.copy_cache and not options.copy_from:
        raise ConfigError("--copy-cache needs --copy-from: the folder of the card that holds the cache")
    folders = (options.folder or list(GAME_FOLDERS)) if options.game_dir else []
    excludes = exclude_patterns(options)
    left_out = []
    packed = [prepare_pack(options)] if options.pack_cache is not None else []
    # Include root-level game files when syncing the whole game directory.
    game = load_game_files(environ)
    whole = options.game_dir is not None and not options.folder
    files = [] if options.game_dir is None and options.copy_cache else collect_local(
        options.game_dir, options.cache, folders, excludes, left_out, packed, game.root_names() if whole else ())
    # The packed cache leaves texcache unmanaged: the console holds what it unpacks
    roots = managed_roots(folders, options.cache is not None)
    offline = options.dry_run and not options.compare
    console = None if offline else connect(options, environ)
    remote = {} if offline else read_game_tree(console)
    sources = {}
    if options.copy_from and offline:
        say("note: what --copy-from finds on the card is not known without --compare or a run")
    elif options.copy_from:
        listing = console.tree(options.copy_from) or {}
        if options.copy_cache:
            files.append(cache_on_card(listing, options.copy_from))
        sources = card_sources(listing, options.copy_from, files)
    steps = build_plan(files, remote, roots, options.verify, left_out, sources)
    if options.dry_run:
        print_plan("sync-data", steps, options.rate, offline, options.delete_extra, range_bytes_of(options))
    problem = sync_gaps(options, game, files, remote, offline, whole)
    if problem:
        raise ConfigError(problem)
    if not options.dry_run:
        run_steps(console, options, steps, roots, options.delete_extra, options.yes)
    if packed:
        for line in cache_unpack_steps(PACK_REMOTE, options.pack_dictionary):
            say(line)
    return 0


def cache_on_card(listing, root):
    # The texture cache another folder of the card holds, which has no local file
    source = f"{root}/texcache/{CACHE_NAME}"
    if not listing.get(source):
        raise ConfigError(f"{source} is not on the card: --copy-cache has nothing to copy")
    return LocalFile(CACHE_REMOTE, None, listing[source])


def sync_gaps(options, game, files, remote, offline, whole):
    # required files neither sent now nor on the card: a refusal text for a whole game directory, else a note
    if options.game_dir is None or not game.required:
        return None
    sent = present_files({item.remote: item.size for item in files})
    if offline:
        say("note: the required game files already on the card are not known without --compare or a run")
        return None
    missing = missing_required(game, present_files(remote) | sent)
    if not missing:
        say(f"game files: all {len(game.required)} required files are sent or on the card")
        return None
    say_missing(game, missing)
    if options.allow_missing or not whole:
        return None
    return (f"{len(missing)} required game files are neither in the game directory nor on the card (listed above); "
            "nothing was sent. Add them to the game directory, or pass --allow-missing")


def command_send_file(options, environ):
    local = options.local
    if not local.is_file():
        raise ConfigError(f"{local} is not a file")
    problem = game_path_problem(options.remote)
    if problem:
        raise ConfigError(problem)
    item = LocalFile(options.remote, local, local.stat().st_size)
    check_names([item])
    offline = options.dry_run and not options.compare
    console = None if offline else connect(options, environ)
    steps = build_plan([item], {} if offline else read_folders(console, [item]), [], options.verify)
    if options.dry_run:
        print_plan("send-file", steps, options.rate, offline, range_bytes=range_bytes_of(options))
    else:
        run_steps(console, options, steps)
    if options.remote.lower().endswith(ARCHIVE_SUFFIXES):
        for line in archive_unpack_steps(options.remote):
            say(line)
    return 0


def count_steps(data):
    # lines the game reads as steps
    steps = 0
    for line in data.split(b"\n"):
        if re.split(rb"[ \t\r]+", line.split(b"#", 1)[0].strip(b" \t\r")) != [b""]:
            steps += 1
    return steps


def read_script(path, *, require_exit=False):
    # (bytes, steps) of a script within the game's limits
    try:
        data = Path(path).read_bytes()
    except OSError as error:
        raise ConfigError(f"script file {path}: {error.strerror or error}")
    if len(data) > SCRIPT_MAX_BYTES:
        raise ConfigError(f"the script has {len(data):,} bytes; the game reads at most {SCRIPT_MAX_BYTES:,}")
    if b"\0" in data:
        raise ConfigError("the script holds a zero byte; the game reads only up to it")
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as error:
        raise ConfigError(f"script file {path}: invalid UTF-8: {error}") from None
    steps = 0
    for number, line in enumerate(data.split(b"\n"), 1):
        if len(line) > SCRIPT_MAX_LINE:
            raise ConfigError(f"script line {number} has {len(line)} bytes; the game reads at most {SCRIPT_MAX_LINE}")
        fields = [field for field in re.split(rb"[ \t\r]+", line.split(b"#", 1)[0]) if field]
        if not fields:
            continue
        if len(fields) >= 2 and fields[1].lower() == b"fsprobe":
            if len(fields) == 2:
                raise ConfigError(f"script line {number} has bare 'fsprobe': old binaries run its unsafe 128-open "
                                  "probe; console scripts need an explicit count from 1 to 128")
            if len(fields) != 3:
                raise ConfigError(f"script line {number} has 'fsprobe': give one integer count from 1 to 128")
            try:
                probe_count = int(fields[2], 10)
            except ValueError:
                raise ConfigError(f"script line {number} has 'fsprobe': give one integer count from 1 to 128") from None
            if not 1 <= probe_count <= 128:
                raise ConfigError(f"script line {number} has 'fsprobe {probe_count}': the count must be 1 to 128")
        if len(fields) >= 4 and fields[1].lower() == b"vpath" and fields[2].lower() == b"vram" and fields[3] != b"0":
            argument = fields[3].decode("utf-8", "replace")
            raise ConfigError(f"script line {number} has 'vpath vram {argument}': the title maps VRAM read-only and "
                              "the step faults on the console")
        steps += 1
    if steps > SCRIPT_MAX_STEPS:
        raise ConfigError(f"the script has {steps} steps; the game reads at most {SCRIPT_MAX_STEPS}")
    validator = load_input_script_validator()
    errors = validator.validate_script_text(
        text,
        require_exit=require_exit,
        max_text=SCRIPT_MAX_BYTES,
        max_steps=SCRIPT_MAX_STEPS,
        max_line=SCRIPT_MAX_LINE,
    )
    if errors:
        raise ConfigError(f"script {errors[0]}")
    return data, steps


def switch_data(name, values):
    # the bytes of a switch file, or a refusal
    kind = SWITCHES[name][0]
    if kind == "marker":
        if values:
            raise ConfigError(f"{name} is a plain marker file and takes no value")
        return b""
    if kind == "scale":
        if len(values) != 1 or not re.fullmatch(r"[0-9]+(\.[0-9]+)?", values[0]):
            raise ConfigError(f"{name} needs one unsigned decimal number")
        low, high = DRAW_DISTANCE_RANGE
        if not low <= float(values[0]) <= high:
            say(f"note: the game limits {name} to {low:g} through {high:g}")
        return (values[0] + "\n").encode()
    if kind == "caps":
        low, high = CAPS_RANGE
        if len(values) != 2 or not all(re.fullmatch(r"[0-9]+", value) for value in values):
            raise ConfigError(f"{name} needs two whole numbers, TEXTURE STREAMING, in MiB")
        if not all(low <= int(value) <= high for value in values):
            raise ConfigError(f"{name} takes each number from {low} to {high}; the game ignores the file otherwise")
        return (" ".join(str(int(value)) for value in values) + "\n").encode()
    if kind == "text":
        # Short ASCII line for the mock updater test switch.
        text = " ".join(values).strip()
        if not text:
            raise ConfigError(f"{name} needs one or more value tokens")
        data = (text + "\n").encode("utf-8")
        if len(data) > 159:
            raise ConfigError(f"{name} value exceeds 159 bytes")
        return data
    if len(values) != 1:
        raise ConfigError(f"{name} needs one script file; script place also places {SCRIPT_MARKER}")
    return read_script(values[0])[0]


def describe_switch(console, name, size):
    if size is None:
        return "absent"
    shown = f"present, {size} bytes"
    kind = SWITCHES[name][0]
    if size and kind in ("scale", "caps", "text"):
        shown += f": {console.fetch(f'{USER_ROOT}/{name}').decode('utf-8', 'replace').strip()}"
    elif size and kind == "script" and size <= SCRIPT_LIST_BYTES:
        shown += f", {count_steps(console.fetch(f'{USER_ROOT}/{name}'))} steps"
    return shown


def read_switches(console):
    # sizes by name, other file names
    listing = console.tree(USER_ROOT, 1) or {}
    sizes = {name: listing.get(f"{USER_ROOT}/{name}") for name in SWITCHES}
    others = sorted(posixpath.basename(path) for path, size in listing.items()
                    if size is not None and posixpath.dirname(path) == USER_ROOT
                    and posixpath.basename(path) not in SWITCHES)
    return sizes, others


def place_switch(console, options, name, data):
    remote = f"{USER_ROOT}/{name}"
    console.put_bytes(remote, data)
    if options.verify == "hash" and console.hash(remote, len(data), options.algo) != bytes_digest(data, options.algo):
        raise DeployError(f"{name} differs on the console after it was placed")
    say(f"{name}: placed ({len(data)} bytes)")


def remove_switch(console, name):
    remote = f"{USER_ROOT}/{name}"
    if console.tree(remote, 0) is None:
        say(f"{name}: already absent")
    else:
        console.delete(remote)
        say(f"{name}: removed")


def report_present(console, skip=()):
    # the switches still on the console, after a change
    sizes, _ = read_switches(console)
    present = [name for name, size in sizes.items() if size is not None and name not in skip]
    if not present:
        say("no other switch is present")
        return
    say("other switches present:")
    for name in present:
        say(f"  {name}: {describe_switch(console, name, sizes[name])}")


def command_switch(options, environ):
    refuse_compare(options, "switch")
    action, name, values = options.action, options.name, options.value or []
    if action == "list":
        if name or values:
            raise ConfigError("switch list takes no name")
    elif name is None:
        raise ConfigError(f"switch {action} needs a name: {', '.join(SWITCHES)}")
    elif action == "clear" and values:
        raise ConfigError("switch clear takes no value")
    data = switch_data(name, values) if action == "set" else b""
    remote = f"{USER_ROOT}/{name}"
    if options.dry_run:
        if action == "list":
            say("plan: switch list\n  GET the user folder listing; nothing is sent")
        else:
            step = Step("send" if action == "set" else "delete", remote, len(data))
            print_plan(f"switch {action} {name}", [step], options.rate, True)
        return 0
    console = connect(options, environ)
    console.wait_idle()
    if action == "list":
        sizes, others = read_switches(console)
        for switch, size in sizes.items():
            say(f"{switch}: {describe_switch(console, switch, size)}")
        if others:
            say(f"other files: {', '.join(others)}")
        return 0
    if action == "clear":
        remove_switch(console, name)
        return 0
    ensure_folder(console, USER_ROOT)
    place_switch(console, options, name, data)
    return 0


def command_script(options, environ):
    refuse_compare(options, "script")
    place = options.action == "place"
    if place and options.file is None:
        raise ConfigError("script place needs the script file")
    if not place and (options.file is not None or options.draw_distance is not None):
        raise ConfigError("script remove takes no file and no draw distance")
    files = []
    if place:
        data, steps = read_script(options.file)
        if not load_input_script_validator().script_has_terminal_exit(data.decode("utf-8")):
            say("warning: script has no terminal exit command (quit or closegame)")
        if options.draw_distance is not None:
            files.append(("draw-distance", switch_data("draw-distance", [options.draw_distance])))
        # marker last: armed only when both exist
        files += [(SCRIPT_SWITCH, data), (SCRIPT_MARKER, b"")]
    else:
        files = [(SCRIPT_MARKER, b""), (SCRIPT_SWITCH, b"")]
    if options.dry_run:
        steps_plan = [Step("send" if place else "delete", f"{USER_ROOT}/{name}", len(content)) for name, content in files]
        print_plan(f"script {options.action}", steps_plan, options.rate, True)
        return 0
    console = connect(options, environ)
    console.wait_idle()
    if place:
        ensure_folder(console, USER_ROOT)
        for name, content in files:
            place_switch(console, options, name, content)
        say(f"script: {steps} steps placed; the game starts a new game and runs them from player control")
    else:
        for name, _ in files:
            remove_switch(console, name)
    report_present(console, skip=[name for name, _ in files])
    return 0


def print_install_plan(options, path, title, how, steps, case, offline):
    if steps:
        print_plan("install", steps, options.rate, offline)
    else:
        say("plan: install")
        if offline:
            say("  the console was not contacted")
    say("then:")
    say(f"  title    {title:016X} on {title_media(title)} ({how})")
    if case:
        say(f"  case     {case[0]}: {case[1]}")
    say(f"  install  POST /:api/install?path={path} once the transfer list is idle; "
        f"wait up to {options.install_wait:g} s for the job result")
    say("  verify   GET /:api/titles until the title is listed")


def queue_install(console, path, name, before):
    delay = BACKOFF_FIRST
    for attempt in range(console.retries + 1):
        try:
            console.check(console.exchange("POST", "/:api/install", {"path": path}))
            return
        except Refused as error:
            if not error.retryable or attempt == console.retries:
                raise
            failure = error
        except Dropped as error:
            if attempt == console.retries:
                raise
            failure = error
            # the console may have queued it before the drop
            pause(delay)
            if console.installs_ended() > before or any(
                    row.get("kind") in ("install", "queued") for row in console.transfers()):
                return
        say(f"install request: {failure}; trying again in {delay:g} s")
        pause(delay)
        delay = min(delay * 2, BACKOFF_MAX)
        console.wait_idle()


def await_install(console, before, limit):
    waited, delay, shown = 0.0, INSTALL_POLL_FIRST, None
    while console.installs_ended() <= before:
        if waited >= limit:
            raise DeployError(f"no install result after {limit:g} s; the console may still be installing: "
                              "run status before installing again")
        rows = [row for row in console.transfers() if row.get("kind") in ("install", "queued")]
        text = ", ".join(f"{row.get('job')} {row.get('name')} {row.get('done', 0):,} of {row.get('total') or 0:,} bytes"
                         for row in rows) or "waiting for the job to start"
        if text != shown:
            say(f"  installing: {text}")
            shown = text
        pause(delay)
        waited += delay
        delay = min(delay * 1.5, INSTALL_POLL_MAX)


def install_result(console, name):
    rows = [row for row in console.recent() if row.get("kind") == "install" and row.get("name") == name]
    if not rows:
        raise DeployError(f"the install ended but {name} is not in the console's list of finished installs")
    return rows[-1]


def failure_text(row):
    text = f"{row.get('code', 'error')}: {row.get('error') or row.get('message', '')}"
    if row.get("detail"):
        text += f" ({row['detail']})"
    return text + (f". {row['fix']}" if row.get("fix") else "")


def wait_listed(console, title):
    waited = 0.0
    while True:
        reading, titles = console.titles()
        row = installed_row(titles, title)
        if row is not None or waited >= LIST_WAIT:
            return row
        pause(LIST_POLL)
        waited += LIST_POLL


def command_install(options, environ):
    given = None if options.title is None else parse_title(options.title)
    if given is None and GAME_ROOT != STANDARD_ROOT:
        # Never let the standard package in where the separate one is meant
        given = title_of(options)
    path, local = options.path, options.put
    if not path.startswith("/") or posixpath.normpath(path) != path or not path.lower().endswith(".cia"):
        raise ConfigError(f"{path}: the SD path must be absolute, tidy and end in .cia")
    if options.install_wait <= 0:
        raise ConfigError("--install-wait must be positive")
    item, title, brings, how = None, given, None, "given by --title"
    if local is not None:
        if local.suffix.lower() != ".cia" or not local.is_file():
            raise ConfigError(f"{local} is not a .cia file")
        try:
            title, brings = read_local_cia(local)
        except DeployError as error:
            raise ConfigError(f"{local}: {error}") from None
        if given is not None and given != title:
            raise ConfigError(f"{local} holds title {title:016X}, not {given:016X}")
        item, how = LocalFile(path, local, local.stat().st_size), f"read from the header of {local.name}"
        check_names([item])
    else:
        check_names([LocalFile(path, None, 0)])
        if title is None:
            title, how = TITLE_ID, "the default of this port; the CIA header on the card must match it"
    offline = options.dry_run and not options.compare
    console = None if offline else connect(options, environ)
    if options.dry_run:
        steps = [] if item is None else build_plan([item], {} if offline else read_folders(console, [item]), [],
                                                  options.verify)
        case = None
        if console is not None:
            try:
                case = install_case(installed_row(console.titles()[1], title), brings)
            except DeployError as error:
                case = ("unknown", f"the title list could not be read ({error})")
        print_install_plan(options, path, title, how, steps, case, offline)
        return 0
    console.wait_idle()
    if item is not None:
        run_steps(console, options, build_plan([item], read_folders(console, [item]), [], options.verify))
    else:
        entry = console.tree(path, 0)
        if entry is None or entry.get(path, None) is None:
            raise DeployError(f"{path} is not a file on the card: send it with --put or push-build")
        found, brings = read_cia_head(console.head_bytes(path))
        if given is not None and given != found:
            raise DeployError(f"{path} holds title {found:016X}, not {given:016X}")
        title, how = found, f"read from the header of {path}"
    name = posixpath.basename(path)
    try:
        return install_and_report(console, options, path, name, title, brings, how)
    except Dropped as error:
        raise DeployError(f"lost the console during the install: {error}; run status and check the title before "
                          "installing again") from None


def install_and_report(console, options, path, name, title, brings, how):
    media = title_media(title)
    say(f"title: {title:016X} on {media}, version {version_text(brings)} ({how})")
    try:
        before_row = installed_row(console.titles()[1], title)
        kind, text = install_case(before_row, brings)
        say(f"case: {kind}: {text}")
        if before_row is not None:
            say("the console deletes the installed title and its ticket before it installs the package")
    except DeployError as error:
        before_row = None
        say(f"case: unknown: the title list could not be read ({error})")
    before = console.installs_ended()
    console.wait_idle()
    queue_install(console, path, name, before)
    say(f"queued: the console accepted {path}")
    await_install(console, before, options.install_wait)
    result = install_result(console, name)
    words = " ".join(str(result[key]) for key in ("job", "text") if result.get(key))
    if result.get("state") in ("failed", "cancelled"):
        note = ""
        if before_row is not None:
            try:
                if installed_row(console.titles()[1], title) is None:
                    note = "; the title that was installed is gone from the console's list"
            except DeployError:
                pass
        raise DeployError(f"the install {result.get('state')}: {failure_text(result)}{note}")
    say(f"install: {result.get('state')}: {result.get('message')} ({words})")
    row = wait_listed(console, title)
    if row is None:
        raise DeployError(f"the install is recorded as {result.get('state')} but the title list does not show "
                          f"{title:016X}; run status again later")
    say(f"listed: {title:016X} on {media}, version {version_text(row.get('version', 0))}, "
        f"{row.get('size', 0):,} bytes; launchable: {'yes' if row.get('launchable') else 'no'}")
    return 0


def post_launch(console, title, media):
    delay = BACKOFF_FIRST
    for attempt in range(console.retries + 1):
        try:
            console.check(console.exchange("POST", "/:api/launch", {"id": f"{title:016X}", "media": media}))
            return
        except Refused as error:
            if not error.retryable or attempt == console.retries:
                raise
            say(f"launch request: {error}; trying again in {delay:g} s")
            pause(delay)
            delay = min(delay * 2, BACKOFF_MAX)
            console.wait_idle()


# Shared with the session runner to classify unanswered launch requests.
class LaunchUnanswered(DeployError):
    pass


def launch_title(console, title):
    media = title_media(title)
    console.wait_idle()
    reading, titles = console.titles()
    row = installed_row(titles, title)
    if row is None:
        lag = f" ({reading} titles are still being read)" if reading else ""
        raise DeployError(f"title {title:016X} is not installed on {media}{lag}: run install first")
    if row.get("launchable") is False:
        raise DeployError(f"the console lists {title:016X} as not launchable")
    try:
        post_launch(console, title, media)
    except Dropped as error:
        raise LaunchUnanswered(f"no answer to the launch request: {error}; the console may have started the "
                               "title, which closes the file server: run status to see whether it still "
                               "answers") from None
    say(f"launch: the console accepted {title:016X} on {media}; the file server application closes and the "
        "title starts, so the server stops answering until it is started again")


def command_launch(options, environ):
    refuse_compare(options, "launch")
    title = title_of(options)
    media = title_media(title)
    if options.dry_run:
        say("plan: launch")
        say(f"  POST /:api/launch?id={title:016X}&media={media} once the transfer list is idle; nothing is sent")
        say("  the file server application closes when the title starts, so the server stops answering")
        return 0
    launch_title(connect(options, environ), title)
    return 0


def log_patterns(options):
    return ["*.log"] + list(options.include or [])


def wanted_log(relative, patterns):
    name = posixpath.basename(relative)
    return any(fnmatch.fnmatchcase(relative, pattern) or fnmatch.fnmatchcase(name, pattern) for pattern in patterns)


# Shared with the session runner when user logs are missing.
class NoLogs(DeployError):
    pass


def list_logs(console, patterns):
    listing = console.tree(USER_ROOT)
    if listing is None:
        raise NoLogs(f"the console has no {USER_ROOT} folder yet: the game has not run")
    found = {}
    for path, size in sorted(listing.items()):
        relative = path[len(USER_ROOT) + 1:]
        if size is not None and path.startswith(USER_ROOT + "/") and wanted_log(relative, patterns):
            found[relative] = size
    for name in ("headless.log", "headless.prev.log"):
        if name not in found:
            say(f"absent: {name}")
    if not found:
        raise NoLogs(f"nothing under {USER_ROOT} matches {', '.join(patterns)}")
    return found


def command_fetch_logs(options, environ):
    patterns = log_patterns(options)
    offline = options.dry_run and not options.compare
    if offline:
        say(f"plan: fetch-logs\n  list {USER_ROOT}, fetch names matching {', '.join(patterns)} into {options.out}/<date>")
        say("  the console was not contacted; sizes are known only after a listing (--compare)")
        return 0
    console = connect(options, environ)
    console.wait_idle()
    found = list_logs(console, patterns)
    if options.dry_run:
        steps = [Step("fetch", f"{USER_ROOT}/{name}", size) for name, size in found.items()]
        print_plan("fetch-logs", steps, options.rate)
        return 0
    download_logs(console, options, found)
    return 0


def command_crash_dumps(options, environ):
    refuse_compare(options, "crash-dumps")
    console = connect(options, environ)
    listing = console.tree(DUMP_FOLDER)
    if listing is None:
        say("no dump folder on the card")
        return 0
    found = {path: size for path, size in sorted(listing.items())
             if size is not None and posixpath.dirname(path) == DUMP_FOLDER}
    for path, size in found.items():
        say(f"{path}  {size:,} bytes")
    if not found:
        say("no dump files on the card")
        return 0
    if options.dry_run:
        return 0
    if options.all:
        chosen = list(found)
    elif options.name:
        remote = f"{DUMP_FOLDER}/{options.name}"
        if remote not in found:
            raise DeployError(f"{options.name}: no such dump file on the card")
        chosen = [remote]
    else:
        def number(path):
            digits = re.findall(r"\d+", posixpath.basename(path))
            return int(digits[-1]) if digits else -1

        chosen = [max(found, key=lambda path: (number(path), path))]
    destination = options.out / "dumps"
    destination.mkdir(parents=True, exist_ok=True)
    for remote in chosen:
        target = destination / posixpath.basename(remote)
        got = console.download(remote, target)
        if got != found[remote]:
            raise DeployError(f"{remote}: received {got:,} bytes, the console lists {found[remote]:,}")
        say(f"  fetched  {remote}  {got:,} bytes")
    say(f"done: {len(chosen)} dump files in {destination}")
    return 0


def download_logs(console, options, found):
    base = stamp()
    destination, number = options.out / base, 1
    while destination.exists():
        number += 1
        destination = options.out / f"{base}-{number}"
    total = 0
    for relative, size in found.items():
        target = destination.joinpath(*relative.split("/"))
        target.parent.mkdir(parents=True, exist_ok=True)
        got = console.download(f"{USER_ROOT}/{relative}", target)
        if got != size:
            raise DeployError(f"{relative}: received {got:,} bytes, the console lists {size:,}")
        if options.verify == "hash" and console.hash(f"{USER_ROOT}/{relative}", size, options.algo) != file_digest(
                target, options.algo):
            raise DeployError(f"{relative}: the {options.algo} differs after the download")
        total += got
        say(f"  fetched  {relative}  {got:,} bytes")
    say(f"done: {len(found)} files, {total:,} bytes in {destination}")
    return destination


def command_server_log(options, environ):
    refuse_compare(options, "server-log")
    if options.dry_run:
        say(f"plan: server-log\n  GET /:api/log; write {options.out}/{SERVER_LOG_NAME}; nothing is sent")
        return 0
    console = connect(options, environ)
    body = console.call("GET", "/:api/log", {"since": 0}).json()
    lines = body.get("lines", [])
    options.out.mkdir(parents=True, exist_ok=True)
    target, number = options.out / SERVER_LOG_NAME, 1
    while target.exists():
        number += 1
        target = options.out / f"{SERVER_LOG_NAME}.{number}"
    with open(target, "w", encoding="utf-8") as handle:
        handle.write(f"# console server log: {len(lines)} lines, sequence {body.get('seq')}, "
                     f"level {body.get('level')}, saved {stamp()}\n")
        for line in lines:
            fields = (line.get("time", ""), line.get("level", ""), line.get("key", ""), line.get("text", ""))
            handle.write("\t".join(" ".join(str(field).split()) for field in fields) + "\n")
    say(f"done: {len(lines)} lines in {target}")
    return 0


SESSION_LOGS = ("headless.log", "headless.prev.log", "measure.log", "colour.log", "watchdog.log")
SETTINGS_FILE = "sa.ini"
LIMITS_SWITCH = "old-3ds-test"
# The player's files that a queued start with --settings backs up and puts back
OWNED_FILES = (SETTINGS_FILE, LIMITS_SWITCH)
OWNED_COPY = ".player"
SESSION_SUBDIR = "session"
# One probe of the file server
PROBE_SECONDS = 10.0
POLL_SECONDS = 5.0
LINE_SECONDS = 60.0
LEAVE_WAIT_LAUNCH = 120.0
LEAVE_WAIT_HAND = 900.0
RETURN_WAIT = 3600.0
# Away this long, uptime unreadable: a run
AWAY_SECONDS = 60.0
# Clock and uptime may differ this much
UPTIME_SLACK = 5.0
START_LINE = re.compile(rb"^\[\d+\] (?:startup|build):", re.M)
STAMPED_LINE = re.compile(rb"^\[\d+\] ", re.M)
BUILD_LINE = re.compile(rb"^\[\d+\] build: (\S+) (\S+)", re.M)
STATE_VERSION = 1
SUMMARY_TOOL = "session-summary.py"
CRASH_DUMP_TOOL = "crash-dump.py"
INPUT_SCRIPT_VALIDATOR_TOOL = "input_script_validate.py"
_INPUT_SCRIPT_VALIDATOR = None
SUMMARY_WINDOWS = 24


@dataclass
class LocalBuild:
    cia: object
    dsx: object
    commit: str


@dataclass
class SessionPlan:
    files: list
    launch: bool
    title: int
    build: object
    against: object
    steps: int


@dataclass
class Watched:
    kind: str
    away: float = 0.0
    restarted: object = None
    uptime: object = None


@dataclass
class Judgement:
    text: bytes
    how: str
    measure: object
    new: bool
    start: bool


def session_script(data, keep_open):
    # Append a quit step two seconds after the last step.
    if keep_open:
        return data, None
    last = 0
    for line in data.split(b"\n"):
        fields = [field for field in re.split(rb"[ \t\r]+", line.split(b"#", 1)[0]) if field]
        if not fields:
            continue
        if fields[1].lower() in (b"quit", b"closegame"):
            return data, None
        last = int(fields[0])
    when = last + 2000
    newline = b"" if not data or data.endswith(b"\n") else b"\n"
    return data + newline + f"{when} quit\n".encode(), when


def session_files(options):
    # (name, bytes) in placement order, and the script's steps
    chosen = {}
    for item in options.set or []:
        name, values = item[0], item[1:]
        if name not in SWITCHES:
            raise ConfigError(f"--set {name}: not a switch; the names are {', '.join(SWITCHES)}")
        if name == SCRIPT_SWITCH:
            raise ConfigError(f"--set {SCRIPT_SWITCH} is not accepted: give the script with --script")
        if name in chosen:
            raise ConfigError(f"--set {name} is given twice")
        chosen[name] = switch_data(name, values)
    steps = 0
    if options.script is not None:
        data, steps = read_script(options.script)
        data, quit_time = session_script(data, options.keep_open)
        if quit_time is not None:
            steps += 1
            say(f"script: quit step appended at {quit_time} ms")
        allow_no_quit = bool(getattr(options, "allow_no_quit", False))
        errors = load_input_script_validator().validate_script_text(
            data.decode("utf-8"),
            require_exit=not allow_no_quit,
            max_text=SCRIPT_MAX_BYTES,
            max_steps=SCRIPT_MAX_STEPS,
            max_line=SCRIPT_MAX_LINE,
        )
        if errors:
            raise ConfigError(f"script {errors[0]}")
        chosen[SCRIPT_SWITCH] = data
        chosen.setdefault(SCRIPT_MARKER, b"")
    # marker last: armed only when the script is there
    marker = chosen.pop(SCRIPT_MARKER, None)
    files = list(chosen.items())
    if marker is not None:
        files.append((SCRIPT_MARKER, marker))
    return files, steps


def read_settings(path):
    # The settings of a start: [Section] and Name=Value lines, a semicolon starts a note
    try:
        data = Path(path).read_bytes()
        lines = data.decode("ascii").splitlines()
    except (OSError, UnicodeDecodeError) as error:
        raise ConfigError(f"--settings {path}: {error}") from None
    section, count = None, 0
    for number, line in enumerate(lines, 1):
        text = line.strip()
        if not text or text.startswith(";"):
            continue
        if re.fullmatch(r"\[[A-Za-z]+\]", text):
            section = text
        elif section and re.fullmatch(r"[A-Za-z0-9]+=\S+", text):
            count += 1
        else:
            raise ConfigError(f"--settings {path}: line {number} is neither [Section] nor Name=Value")
    if not count:
        raise ConfigError(f"--settings {path}: it sets nothing")
    return data


def local_build(options, launch):
    directory = Path(options.build)
    if not directory.is_dir():
        raise ConfigError(f"--build {directory} is not a directory")

    def only(suffix):
        found = sorted(directory.glob("*" + suffix))
        if len(found) > 1:
            raise ConfigError(f"--build {directory} holds {len(found)} {suffix} files; keep one")
        return found[0] if found else None

    cia, dsx = only(".cia"), only(".3dsx")
    if launch and cia is None:
        raise ConfigError(f"--build {directory} holds no .cia, which --launch compares with {options.cia_path}")
    if not launch and options.dsx_path and dsx is None:
        raise ConfigError(f"--build {directory} holds no .3dsx, which --3dsx-path compares with {options.dsx_path}")
    commit = ""
    try:
        words = (directory / "commit.txt").read_text().split()
        commit = words[0] if words else ""
    except OSError:
        pass
    return LocalBuild(cia, dsx, commit)


def load_summary_tool():
    path = Path(__file__).with_name(SUMMARY_TOOL)
    spec = importlib.util.spec_from_file_location("session_summary", path)
    if spec is None or not path.is_file():
        raise ConfigError(f"{path} is missing: the session ends with it")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_crash_dump_tool():
    path = Path(__file__).with_name(CRASH_DUMP_TOOL)
    spec = importlib.util.spec_from_file_location("crash_dump", path)
    if spec is None or not path.is_file():
        raise ConfigError(f"{path} is missing: the session decodes dumps with it")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_input_script_validator():
    global _INPUT_SCRIPT_VALIDATOR
    if _INPUT_SCRIPT_VALIDATOR is not None:
        return _INPUT_SCRIPT_VALIDATOR
    path = Path(__file__).resolve().with_name(INPUT_SCRIPT_VALIDATOR_TOOL)
    spec = importlib.util.spec_from_file_location("input_script_validate", path)
    if spec is None or not path.is_file():
        raise ConfigError(f"{path} is missing: scripts cannot be validated")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    _INPUT_SCRIPT_VALIDATOR = module
    return module


def check_loadsave_slots(console, scripts):
    # Ensure every loadsave N finds a non-empty slot file unless an earlier entry saves it.
    validator = load_input_script_validator()
    needed = []
    created_slots = set()
    for label, data in scripts:
        text = data.decode("utf-8")
        slot = validator.script_loadsave_slot(text)
        if slot is not None and slot not in created_slots:
            needed.append((label, slot))
        created_slots.update(validator.script_savegame_slots(text))
    if not needed:
        return
    listing = {path.lower(): size for path, size in (console.tree(USER_ROOT, 1) or {}).items()}
    for label, slot in needed:
        remote = f"{USER_ROOT}/GTASAsf{slot}.b"
        size = listing.get(remote.lower())
        if size is None or size <= 0:
            raise DeployError(f"{label} starts with 'loadsave {slot}', but {remote} is missing on the card; "
                              "nothing was changed")


def prepare_session(options):
    files, steps = session_files(options)
    title = title_of(options)
    build = local_build(options, options.launch) if options.build is not None else None
    against = None
    if options.against is not None:
        against = Path(options.against)
        tool = load_summary_tool()
        try:
            tool.find_logs(against)
        except tool.SummaryError as error:
            raise ConfigError(f"--against {against}: {error}") from None
    return SessionPlan(files, options.launch, title, build, against, steps)


def log_state(console, algo):
    # size and digest of each log now on the card
    listing = console.tree(USER_ROOT, 1) or {}
    state = {}
    for name in SESSION_LOGS:
        size = listing.get(f"{USER_ROOT}/{name}")
        if size is None:
            continue
        digest = bytes_digest(b"", algo) if size == 0 else console.hash(f"{USER_ROOT}/{name}", size, algo)
        state[name] = {"size": size, "digest": digest}
    return state


def list_dumps(console):
    # Direct files by name and size
    listing = console.tree(DUMP_FOLDER) or {}
    return {posixpath.basename(path): size for path, size in sorted(listing.items())
            if size is not None and posixpath.dirname(path) == DUMP_FOLDER}


def new_log_text(before, log, prev, algo):
    # what the main log gained since `before`, and how that was found
    if log is None and prev is None:
        return b"", "absent"
    old = before.get("headless.log")
    if old is None:
        return (prev or b"") + (log or b""), "whole"
    size = old["size"]
    if log is not None and len(log) >= size and bytes_digest(log[:size], algo) == old["digest"]:
        return log[size:], "appended"
    if prev is not None and len(prev) >= size and bytes_digest(prev[:size], algo) == old["digest"]:
        return prev[size:] + (log or b""), "rotated"
    held = before.get("headless.prev.log")
    changed = prev is not None and (held is None or bytes_digest(prev, algo) != held["digest"])
    return (prev if changed else b"") + (log or b""), "replaced"


def judge_logs(before, found, algo):
    # does the fetched set hold a session the card did not hold at the start
    text, how = new_log_text(before, found.get("headless.log"), found.get("headless.prev.log"), algo)
    measure = found.get("measure.log")
    old = before.get("measure.log")
    fresh = measure is not None and (old is None or bytes_digest(measure, algo) != old["digest"])
    return Judgement(text, how, measure if fresh else None,
                     bool(STAMPED_LINE.search(text)) or fresh, bool(START_LINE.search(text)))


def write_session(destination, judgement):
    directory = destination / SESSION_SUBDIR
    directory.mkdir(parents=True, exist_ok=True)
    if judgement.text:
        (directory / "headless.log").write_bytes(judgement.text)
    if judgement.measure is not None:
        (directory / "measure.log").write_bytes(judgement.measure)
    pages = sorted((destination / "dumps").glob("*.txt"))
    if pages:
        (directory / "dumps").mkdir()
        for page in pages:
            shutil.copyfile(page, directory / "dumps" / page.name)
    return directory


def build_ran(text):
    # (commit, form) of the last build line
    found = BUILD_LINE.findall(text)
    return (found[-1][0].decode("utf-8", "replace"), found[-1][1].decode("utf-8", "replace")) if found else None


def same_commit(ran, wanted):
    ran = ran.rstrip("+")
    return bool(ran) and bool(wanted) and (ran.startswith(wanted) or wanted.startswith(ran))


def uptime_of(info):
    value = info.get("uptime")
    return value if isinstance(value, (int, float)) and not isinstance(value, bool) else None


def restarted(last, now):
    # did the server start again between two readings; None when unreadable
    if last[0] is None or now[0] is None:
        return None
    if now[0] < last[0] + (now[1] - last[1]) - UPTIME_SLACK:
        return True
    # a server that young cannot be told from a new one
    return None if last[0] < UPTIME_SLACK else False


def probe(console):
    # the info answer, or None while the server does not answer
    saved = console.timeout
    console.timeout = PROBE_SECONDS
    try:
        reply = console.exchange("GET", "/:api/info")
    except DeployError:
        return None
    finally:
        console.timeout = saved
    if reply.status in (502, 503, 504):
        return None
    console.check(reply)
    try:
        info = reply.json()
    except ValueError:
        return None
    return info if isinstance(info, dict) else None


def await_server(console, options, mode, reading):
    # mode: launch, hand (the 3dsx started by hand) or resume; reading: the last (uptime, clock)
    leave_wait = options.leave_wait
    if leave_wait is None:
        leave_wait = LEAVE_WAIT_HAND if mode == "hand" else LEAVE_WAIT_LAUNCH
    return_wait = options.return_wait
    began = clock()
    last = reading
    away_since = began if mode == "resume" else None
    next_line = began + LINE_SECONDS
    if mode == "resume":
        say(f"wait: the file server is expected within {format_duration(return_wait)}; a line every minute")
    else:
        say(f"wait: the file server is expected to leave within {format_duration(leave_wait)} and to be back within "
            f"{format_duration(return_wait)} of leaving; a line every minute")
    while True:
        now = clock()
        info = probe(console)
        if info is not None:
            reading = uptime_of(info)
            same = restarted(last, (reading, now))
            if mode == "resume":
                return Watched("up", now - began, same, reading)
            if away_since is not None:
                gone = now - away_since
                if same or (same is None and gone >= AWAY_SECONDS):
                    return Watched("returned", gone, same, reading)
                say(f"the file server answers again after {format_duration(gone)} without a restart: a network "
                    "break, not a session; waiting for the title to start")
                away_since = None
            elif same:
                return Watched("returned", 0.0, True, reading)
            last = (reading, now)
        elif away_since is None:
            away_since = now
            say(f"the file server stopped answering {format_duration(now - began)} after the start")
        if away_since is None:
            if now - began >= leave_wait:
                return Watched("never-left", now - began)
        elif now - away_since >= return_wait:
            return Watched("timeout", now - away_since)
        if now >= next_line:
            next_line += LINE_SECONDS
            if mode == "resume":
                say(f"not answering for {format_duration(now - began)} of up to {format_duration(return_wait)}")
            elif away_since is None:
                say(f"the file server still answers after {format_duration(now - began)} of up to "
                    f"{format_duration(leave_wait)}: the title has not started")
            else:
                say(f"away for {format_duration(now - away_since)} of up to {format_duration(return_wait)}: "
                    "waiting for the file server to return")
        pause(options.poll)


def report_server(console):
    info = console.info()
    say(f"console: {info.get('name')} {info.get('version')}, {info.get('model')}, firmware {info.get('firmware')}")
    battery = info.get("battery")
    power = "no battery reading" if battery is None else f"battery {battery}{' (charging)' if info.get('charging') else ''}"
    say(f"uptime: {format_duration(info.get('uptime', 0))}; wifi {info.get('wifi')} of 3; {power}")
    card = info.get("sd") or {}
    if card:
        say(f"sd card: {card.get('free', 0):,} bytes free of {card.get('total', 0):,}")
    return uptime_of(info)


def check_build(console, options, plan):
    # the build on the card against the play build
    build = plan.build
    if build is None:
        say("build on the card: not compared (no --build)")
        return
    if plan.launch:
        remote, local = options.cia_path, build.cia
    elif getattr(options, "dsx_path", None):
        remote, local = options.dsx_path, build.dsx
    else:
        say("build on the card: the 3dsx is not compared (no --3dsx-path)")
        return
    entry = console.tree(remote, 0)
    held = None if entry is None else entry.get(remote)
    size = local.stat().st_size
    if held is None:
        problem = "absent"
    elif held != size:
        problem = f"{held:,} bytes there, {size:,} here"
    elif console.hash(remote, held, options.algo) != file_digest(local, options.algo):
        problem = "the same size, other content"
    else:
        say(f"build on the card: {remote} is the play build {local.name}"
            f"{', commit ' + build.commit if build.commit else ''}")
        return
    message = f"build on the card: {remote} differs from the play build {local} ({problem})"
    if options.any_build:
        say(message + "; going on with --any-build")
        return
    raise DeployError(message + "; send the play build first (install --put or push-build --put) or pass --any-build")


def check_game_files(console, options, environ):
    # Report required game files missing from the card before launch.
    game, missing, why = card_missing(console, environ)
    if why is not None:
        say(f"game files: the card could not be listed ({why})")
    elif missing:
        say_missing(game, missing)
        if not options.allow_missing:
            raise DeployError(f"{len(missing)} required game files are missing on the card (listed above); nothing was "
                              "changed. Send them with sync-data, or pass --allow-missing")
        say("session: going on with --allow-missing")
    elif game.required:
        say(f"game files: all {len(game.required)} required files are on the card")


def classify_files(console, files):
    # names whose file is on the card already with this content; a file with other content refuses
    sizes, others = read_switches(console)
    kept = []
    for name, data in files:
        size = sizes.get(name)
        if size is None:
            continue
        if size == len(data) and (not data or console.fetch(f"{USER_ROOT}/{name}") == data):
            kept.append(name)
        else:
            raise DeployError(f"{name} is on the card with other content ({describe_switch(console, name, size)}): "
                              f"remove it with switch clear {name} or set it to the same value; nothing was changed")
    named = {name for name, _ in files}
    present = [name for name, size in sizes.items() if size is not None and name not in named]
    return kept, present


def session_state_path(options, started):
    options.out.mkdir(parents=True, exist_ok=True)
    path, number = options.out / f"session-{started}.json", 1
    while path.exists():
        number += 1
        path = options.out / f"session-{started}-{number}.json"
    return path


def save_state(path, state):
    path.write_text(json.dumps(state, indent=2, sort_keys=True) + "\n")


def load_state(path):
    try:
        state = json.loads(Path(path).read_text())
    except (OSError, ValueError) as error:
        raise ConfigError(f"--resume {path}: {error}") from None
    if not isinstance(state, dict) or state.get("version") != STATE_VERSION or not isinstance(state.get("placed"), list):
        raise ConfigError(f"--resume {path}: not a session state of this tool")
    root = state.get("root", STANDARD_ROOT)
    if root != GAME_ROOT:
        raise ConfigError(f"--resume {path}: that session used {root}: give --root {root}")
    if state.get("cleaned"):
        raise ConfigError(f"--resume {path}: that session is finished; its files are off the card")
    return state


def leftovers(state, state_path):
    # what to do for files still on the card
    if state.get("cleaned") or not state.get("placed"):
        return
    names = ", ".join(state["placed"])
    say(f"session: files placed for it are still on the card: {names}")
    root = "" if GAME_ROOT == STANDARD_ROOT else f" --root {GAME_ROOT}"
    say(f"session: when the file server is back, run: console-deploy.py{root} session --out {state['out']} --resume "
        f"{state_path}   (with the same --url and --proxy); a new session before that takes them for files that "
        "were on the card before and leaves them there")


def clean_session(console, state):
    removed = []
    for name in reversed(state["placed"]):
        remove_switch(console, name)
        removed.append(name)
    kept = state.get("kept", [])
    say(f"session: removed {', '.join(removed) if removed else 'nothing'}; "
        f"left as they were: {', '.join(kept) if kept else 'nothing'}")
    report_present(console)
    state["cleaned"] = True


def print_session_plan(options, plan, console, environ=None):
    verdicts = {}
    if console is not None:
        console.wait_idle()
        sizes, _ = read_switches(console)
        for name, data in plan.files:
            size = sizes.get(name)
            if size is None:
                continue
            same = size == len(data) and (not data or console.fetch(f"{USER_ROOT}/{name}") == data)
            verdicts[name] = ("keep", "on the card already, it stays") if same else (
                "refused", "on the card with other content")
    say("plan: session")
    say("  check    the server, idle transfers, the title, the build on the card, the required game files "
        "on the card and the log state (read only)")
    for name, data in plan.files:
        action, note = verdicts.get(name, ("place", "removed after the session"))
        say(f"  {action:<8} {USER_ROOT}/{name}  {len(data):,} bytes  ({note})")
    if plan.launch:
        say(f"  launch   title {plan.title:016X} through the file server; the server stops answering")
    else:
        where = f" ({options.dsx_path})" if options.dsx_path else ""
        say(f"  start    by hand: start the 3dsx from the Homebrew Launcher{where}; this command waits for it")
    leave = options.leave_wait if options.leave_wait is not None else (
        LEAVE_WAIT_LAUNCH if plan.launch else LEAVE_WAIT_HAND)
    say(f"  wait     for the file server to leave (up to {format_duration(leave)}) and to return "
        f"(up to {format_duration(options.return_wait)}), a line every minute")
    say(f"  fetch    the logs into {options.out}/<date>; a new session is what the logs hold beyond their state "
        "at the start")
    say("  remove   the files placed above, listed afterwards; files already on the card stay")
    against = f" against {options.against}" if plan.against is not None else ""
    say(f"  summary  {SUMMARY_TOOL} on the new session{against}")
    if console is not None:
        game, missing, why = card_missing(console, environ)
        if why is not None:
            say(f"game files: the card could not be listed ({why})")
        elif missing:
            say_missing(game, missing)
            say("the session would " + ("go on with --allow-missing" if options.allow_missing else "be refused"))
        elif game.required:
            say(f"game files: all {len(game.required)} required files are on the card")
    say("the console was " + ("read, nothing was sent" if console is not None else "not contacted; nothing was sent"))


def session_elf(options):
    if options.elf is not None:
        return options.elf
    if options.build is not None:
        found = sorted(options.build.glob("*.elf"))
        if len(found) == 1:
            return found[0]
    return None


def dump_summary(text):
    # The short line from a decoded page
    lines = text.splitlines()
    process = next((line[len("process name "):] for line in lines if line.startswith("process name ")), "?")
    title = next((line[len("title id "):] for line in lines if line.startswith("title id ")), "?")
    if "other process: not this title" in lines:
        return f"other process: {process}, title {title}"
    parts = []
    for prefix in ("exception ", "fault address ", "pc "):
        found = next((line for line in lines if line.startswith(prefix)), None)
        if found is not None:
            parts.append(found[len("exception "):] if prefix == "exception " else found)
    return ", ".join(parts) or "not decoded"


def fetch_session_dumps(console, destination, state, options):
    found = list_dumps(console)
    if "dumps" not in state:
        say("dumps: not recorded at the start; none taken as new")
        return
    before = state["dumps"]
    new = [(name, size) for name, size in found.items() if before.get(name) != size]
    if not new:
        say("fault dumps: none new")
        return
    tool = load_crash_dump_tool()
    elf = session_elf(options)
    title = state.get("title", title_of(options))
    target_folder = destination / "dumps"
    target_folder.mkdir(parents=True, exist_ok=True)
    for name, size in new:
        remote = f"{DUMP_FOLDER}/{name}"
        target = target_folder / name
        got = console.download(remote, target)
        if got != size:
            raise DeployError(f"{remote}: received {got:,} bytes, the console lists {size:,}")
        text, _ = tool.page(target, elf=elf, title=title)
        target.with_name(name + ".txt").write_text(text)
        say(f"fault dump: {name}: {dump_summary(text)}")


def finish_session(console, options, state, state_path, watched):
    # the server is back: logs, verdict, clean-up, summary; the exit status
    problems = []
    say(f"session: file server back ({watched.kind})")
    console.wait_idle()
    try:
        found = list_logs(console, ["*.log"])
    except NoLogs as error:
        found = None
        say(f"session: {error}")
    destination, judgement = None, None
    if found is not None:
        destination = download_logs(console, options, found)
        fetched = {name: (destination / name).read_bytes() for name in SESSION_LOGS if (destination / name).is_file()}
        judgement = judge_logs(state["logs"], fetched, state["algo"])
        try:
            fetch_session_dumps(console, destination, state, options)
        except DeployError as error:
            say(f"dumps: {error}")
    clean_session(console, state)
    save_state(state_path, state)
    if judgement is None or not judgement.new:
        say("session: no new session: the logs on the card are the logs it held when the session began")
        return 1
    directory = write_session(destination, judgement)
    say(f"session: new session in {directory} ({judgement.how}, {len(judgement.text):,} bytes of the main log"
        f"{'' if judgement.start else ', no start-up line'}"
        f"{'' if judgement.measure is not None else ', measure.log not written by this session'})")
    if state.get("scripted") and judgement.measure is None:
        problems.append("a script was placed but measure.log did not change: the script did not run")
    ran = build_ran(judgement.text)
    commit = state.get("commit", "")
    if ran is None:
        say("build: the session wrote no build line")
    elif not commit:
        say(f"build: ran {ran[0]} {ran[1]} (no --build: not compared)")
    elif same_commit(ran[0], commit):
        say(f"build: ran {ran[0]} {ran[1]}; the play build is {commit}: the same commit")
    else:
        problems.append(f"the session ran build {ran[0]}, the play build is {commit}")
    expected = "cia" if state.get("launch") else "3dsx"
    if ran is not None and ran[1] != expected:
        problems.append(f"the session ran as {ran[1]}, it was started as a {expected}")
    for line in problems:
        say(f"WARNING: {line}")
    say()
    tool = load_summary_tool()
    arguments = [str(directory)]
    if options.against is not None:
        arguments.append(str(options.against))
    code = tool.main(arguments + ["--windows", str(options.windows)])
    return 1 if problems or code else 0


def run_session(console, options, state, state_path, mode, reading=(None, 0.0)):
    # files placed and the title started: wait, then finish
    watched = await_server(console, options, mode, reading)
    if watched.kind == "timeout":
        say(f"session: the file server did not return within {format_duration(options.return_wait)}")
        leftovers(state, state_path)
        return 1
    if watched.kind == "never-left":
        say(f"session: the file server did not leave within {format_duration(watched.away)}: the title did not start")
        clean_session(console, state)
        save_state(state_path, state)
        return 1
    if watched.kind == "returned":
        how = "it restarted" if watched.restarted else "its uptime could not be compared"
        say(f"session: the file server left and came back ({format_duration(watched.away)} away; {how}; "
            f"uptime now {watched.uptime if watched.uptime is not None else '?'} s)")
    return finish_session(console, options, state, state_path, watched)


def command_session(options, environ):
    if options.resume is not None:
        state = load_state(options.resume)
        console = connect(options, environ)
        state_path = Path(options.resume)
        say(f"session: resuming {state_path}; placed files: {', '.join(state['placed']) or 'none'}")
        return guarded(state, state_path, lambda: run_session(console, options, state, state_path, "resume"))
    plan = prepare_session(options)
    if options.dry_run:
        print_session_plan(options, plan, connect(options, environ) if options.compare else None, environ)
        return 0
    console = connect(options, environ)
    say("session: the console (read only)")
    uptime = report_server(console)
    console.wait_idle()
    say(title_line(console, plan.title))
    if plan.launch and installed_row(console.titles()[1], plan.title) is None:
        raise DeployError(f"title {plan.title:016X} is not installed: run install first; nothing was changed")
    check_build(console, options, plan)
    check_game_files(console, options, environ)
    session_scripts = [(f"script {options.script}", data) for name, data in plan.files if name == SCRIPT_SWITCH]
    check_loadsave_slots(console, session_scripts)
    kept, present = classify_files(console, plan.files)
    before = log_state(console, options.algo)
    held = [f"{name} {item['size']:,} bytes" for name, item in before.items()]
    say(f"logs on the card: {', '.join(held) or 'none'}")
    try:
        dumps = list_dumps(console)
        say(f"dumps on the card: {len(dumps)}")
    except DeployError as error:
        dumps = None
        say(f"dumps: {error}")
    ensure_folder(console, USER_ROOT)
    reading_at = clock()
    started = stamp()
    state = {"version": STATE_VERSION, "started": started, "placed": [], "kept": kept, "logs": before,
             "algo": options.algo, "launch": plan.launch, "scripted": plan.steps > 0,
             "commit": plan.build.commit if plan.build else "", "out": str(options.out), "cleaned": False,
             "title": plan.title, "root": GAME_ROOT}
    if dumps is not None:
        state["dumps"] = dumps
    state_path = session_state_path(options, started)
    save_state(state_path, state)

    def go():
        for name, data in plan.files:
            if name in kept:
                say(f"{name}: on the card already with this content; it stays")
                continue
            place_switch(console, options, name, data)
            state["placed"].append(name)
            save_state(state_path, state)
        if present:
            say("not set by this session, and on the card: " + ", ".join(present))
        if plan.steps:
            say(f"script: {plan.steps} steps placed; the game runs them from player control")
        mode = "launch"
        if plan.launch:
            try:
                launch_title(console, plan.title)
            except LaunchUnanswered as error:
                say(f"session: {error}")
        else:
            mode = "hand"
            where = f" ({options.dsx_path})" if options.dsx_path else ""
            say(f"start: start the 3dsx{where} from the Homebrew Launcher on the console; this command waits")
        return run_session(console, options, state, state_path, mode, (uptime, reading_at))

    return guarded(state, state_path, go)


def guarded(state, state_path, action):
    # files still on the card are named whatever ends the command
    try:
        code = action()
    except BaseException:
        leftovers(state, state_path)
        raise
    return code


QUEUE_DIR_NAME = "test-queue"
QUEUE_MAX_ENTRIES = 32
QUEUE_MAX_PLAN_BYTES = 16384
QUEUE_MAX_TOTAL_FILES = 384
QUEUE_NAME_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,46}$")
QUEUE_STATE_VERSION = 1


def queue_root():
    return f"{USER_ROOT}/{QUEUE_DIR_NAME}"


@dataclass
class QueueEntrySpec:
    name: str
    files: list
    blob_refs: list
    steps: int


@dataclass
class QueuePlan:
    entries: list
    blobs: dict
    managed: list
    launch: bool
    title: int
    build: object
    has_settings: bool


def valid_queue_name(name):
    return isinstance(name, str) and bool(QUEUE_NAME_RE.fullmatch(name)) and ".." not in name


def resolve_manifest_path(raw, manifest_dir):
    path = Path(raw)
    if path.is_absolute():
        return path
    candidate = manifest_dir / path
    return candidate if candidate.exists() else path


def parse_queue_entry_line(line, manifest_path, lineno):
    try:
        tokens = shlex.split(line, comments=True)
    except ValueError as error:
        raise ConfigError(f"{manifest_path}:{lineno}: {error}") from None
    if not tokens:
        return None
    name = tokens[0]
    sets = []
    script = None
    keep_open = False
    settings = None
    idx = 1
    while idx < len(tokens):
        flag = tokens[idx]
        idx += 1
        if flag == "--script":
            if idx >= len(tokens):
                raise ConfigError(f"{manifest_path}:{lineno}: --script needs a file path")
            script = tokens[idx]
            idx += 1
        elif flag == "--keep-open":
            keep_open = True
        elif flag == "--settings":
            if idx >= len(tokens):
                raise ConfigError(f"{manifest_path}:{lineno}: --settings needs a file path")
            settings = tokens[idx]
            idx += 1
        elif flag == "--set":
            if idx >= len(tokens) or tokens[idx].startswith("--"):
                raise ConfigError(f"{manifest_path}:{lineno}: --set needs a switch name")
            item = []
            while idx < len(tokens) and not tokens[idx].startswith("--"):
                item.append(tokens[idx])
                idx += 1
            sets.append(item)
        else:
            raise ConfigError(f"{manifest_path}:{lineno}: unknown option {flag!r}")
    return {"name": name, "set": sets, "script": script, "keep_open": keep_open, "settings": settings}


def parse_manifest_json(text, manifest_path):
    try:
        raw = json.loads(text)
    except ValueError as error:
        raise ConfigError(f"--manifest {manifest_path}: invalid JSON: {error}") from None
    manifest_settings = None
    if isinstance(raw, dict):
        unknown_top = set(raw) - {"entries", "settings"}
        if unknown_top:
            raise ConfigError(f"--manifest {manifest_path}: unknown top-level fields: {', '.join(sorted(unknown_top))}")
        manifest_settings = raw.get("settings")
        raw_entries = raw.get("entries")
    elif isinstance(raw, list):
        raw_entries = raw
    else:
        raise ConfigError(f"--manifest {manifest_path}: expected a JSON object or array of entries")
    if not isinstance(raw_entries, list):
        raise ConfigError(f"--manifest {manifest_path}: 'entries' must be a list")
    parsed = []
    for idx, item in enumerate(raw_entries, 1):
        if not isinstance(item, dict):
            raise ConfigError(f"--manifest {manifest_path}: entry {idx} must be an object")
        allowed = {"name", "script", "keep_open", "keep-open", "settings", "set"}
        unknown = set(item) - allowed
        if unknown:
            raise ConfigError(f"--manifest {manifest_path}: entry {idx} has unknown fields: {', '.join(sorted(unknown))}")
        raw_sets = item.get("set", [])
        sets = []
        if isinstance(raw_sets, dict):
            for switch_name, val in raw_sets.items():
                if val is None or val is True:
                    sets.append([switch_name])
                elif isinstance(val, list):
                    sets.append([switch_name] + [str(v) for v in val])
                else:
                    sets.append([switch_name, str(val)])
        elif isinstance(raw_sets, list):
            for entry_set in raw_sets:
                if isinstance(entry_set, str):
                    sets.append(entry_set.split())
                elif isinstance(entry_set, list) and entry_set:
                    sets.append([str(v) for v in entry_set])
                else:
                    raise ConfigError(f"--manifest {manifest_path}: entry {idx} has an invalid 'set' item")
        else:
            raise ConfigError(f"--manifest {manifest_path}: entry {idx} 'set' must be a list or object")
        keep_open = bool(item.get("keep_open", item.get("keep-open", False)))
        parsed.append({"name": item.get("name"), "set": sets, "script": item.get("script"),
                       "keep_open": keep_open, "settings": item.get("settings")})
    return parsed, manifest_settings


def read_queue_manifest(manifest_path, cli_settings_path, allow_no_quit=False):
    manifest_path = Path(manifest_path)
    try:
        text = manifest_path.read_text(encoding="utf-8")
    except OSError as error:
        raise ConfigError(f"--manifest {manifest_path}: {error.strerror or error}") from None
    manifest_dir = manifest_path.parent
    stripped = text.lstrip()
    manifest_settings = None
    if stripped.startswith(("{", "[")):
        raw_entries, manifest_settings = parse_manifest_json(text, manifest_path)
    else:
        raw_entries = []
        for lineno, line in enumerate(text.splitlines(), 1):
            parsed = parse_queue_entry_line(line, manifest_path, lineno)
            if parsed is not None:
                raw_entries.append(parsed)
    if not raw_entries:
        raise ConfigError(f"--manifest {manifest_path}: no entries defined")
    if len(raw_entries) > QUEUE_MAX_ENTRIES:
        raise ConfigError(f"--manifest {manifest_path}: {len(raw_entries)} entries exceed maximum {QUEUE_MAX_ENTRIES}")

    default_settings_bytes = None
    if cli_settings_path is not None:
        default_settings_bytes = read_settings(cli_settings_path)
    elif manifest_settings is not None:
        default_settings_bytes = read_settings(resolve_manifest_path(manifest_settings, manifest_dir))

    seen_names = set()
    blobs = {}
    managed_set = set()
    entries = []
    total_file_refs = 0
    has_settings = default_settings_bytes is not None

    for idx, item in enumerate(raw_entries, 1):
        name = item.get("name")
        if not valid_queue_name(name):
            raise ConfigError(f"--manifest {manifest_path}: entry {idx} name {name!r} is invalid")
        if name in seen_names:
            raise ConfigError(f"--manifest {manifest_path}: duplicate entry name {name!r}")
        seen_names.add(name)

        script_path = resolve_manifest_path(item["script"], manifest_dir) if item.get("script") else None
        entry_ns = argparse.Namespace(
            set=item.get("set") or [],
            script=script_path,
            keep_open=bool(item.get("keep_open")),
            allow_no_quit=allow_no_quit,
        )
        files, steps = session_files(entry_ns)

        entry_settings = default_settings_bytes
        if item.get("settings"):
            entry_settings = read_settings(resolve_manifest_path(item["settings"], manifest_dir))
            has_settings = True
        if entry_settings is not None:
            files = [(SETTINGS_FILE, entry_settings)] + list(files)

        blob_refs = []
        for dest, data in files:
            digest = hashlib.sha256(data).hexdigest()
            blob_name = f"b-{digest[:16]}"
            blobs.setdefault(blob_name, data)
            blob_refs.append((dest, blob_name))
            managed_set.add(dest)
            total_file_refs += 1
        entries.append(QueueEntrySpec(name, files, blob_refs, steps))

    if has_settings:
        managed_set.add(LIMITS_SWITCH)
    managed = sorted(managed_set)
    if total_file_refs > QUEUE_MAX_TOTAL_FILES:
        raise ConfigError(f"--manifest {manifest_path}: {total_file_refs} staged files exceed maximum {QUEUE_MAX_TOTAL_FILES}")

    # Validate worst-case rendered plan size fits the 3DS parser's 16 KiB cap.
    worst_backups = {name: f"bak-{name}" for name in OWNED_FILES}
    sample_plan = format_queue_plan(entries, managed, "sd:0004000000000000", worst_backups)
    if len(sample_plan) > QUEUE_MAX_PLAN_BYTES:
        raise ConfigError(f"--manifest {manifest_path}: generated plan is {len(sample_plan):,} bytes; "
                          f"at most {QUEUE_MAX_PLAN_BYTES:,} fit")
    return entries, blobs, managed, has_settings


def parse_explicit_return_title(raw, game_title, source_label):
    text = raw.strip()
    low = text.lower()
    if low == "none":
        return "none", f"set to none by {source_label}"
    if low == "auto":
        return "auto", f"set to auto by {source_label}"
    media_override = None
    if low.startswith("sd:"):
        media_override, text = "sd", text[3:]
    elif low.startswith("nand:"):
        media_override, text = "nand", text[5:]
    tid = parse_title(text)
    if (tid >> 32) != 0x00040000:
        raise ConfigError(f"{source_label}: {tid:016X} is not a launchable application title")
    if game_title is not None and tid == game_title:
        raise ConfigError(f"{source_label}: return title {tid:016X} matches the launched title")
    media = media_override or title_media(tid)
    return f"{media}:{tid:016X}", f"given by {source_label}"


def _extract_app_title(value, media_hint, game_title):
    if value is None:
        return None
    if isinstance(value, dict):
        media_hint = value.get("media") or media_hint
        value = value.get("id") or value.get("title_id") or value.get("titleId")
    if isinstance(value, int) and not isinstance(value, bool):
        tid = value
    elif isinstance(value, str):
        digits = value[2:] if value.lower().startswith("0x") else value
        if not re.fullmatch(r"[0-9a-fA-F]{16}", digits):
            return None
        tid = int(digits, 16)
    else:
        return None
    if (tid >> 32) != 0x00040000 or (game_title is not None and tid == game_title):
        return None
    media = media_hint if media_hint in ("sd", "nand") else title_media(tid)
    return f"{media}:{tid:016X}"


def discover_return_title(console, options, environ, game_title, info=None):
    if options.return_title is not None:
        return parse_explicit_return_title(options.return_title, game_title, "--return-title")
    env_val = environ.get(ENV_RETURN_TITLE)
    if env_val is not None and env_val.strip():
        return parse_explicit_return_title(env_val, game_title, ENV_RETURN_TITLE)
    if console is None:
        return "auto", "discovered from console at run time (fallback auto)"

    if info is None:
        info = console.info()
    for key in ("title", "title_id", "titleId"):
        found = _extract_app_title(info.get(key), info.get("media"), game_title)
        if found is not None:
            return found, f"discovered from /:api/info ({key})"

    try:
        _, titles = console.titles()
    except DeployError:
        titles = []

    for row in titles:
        if row.get("running") or row.get("self"):
            found = _extract_app_title(row.get("id"), row.get("media"), game_title)
            if found is not None:
                return found, "discovered from /:api/titles (running/self)"

    server_name = str(info.get("name") or "").strip().lower()
    if server_name:
        matches = []
        for row in titles:
            if row.get("launchable") is False:
                continue
            row_name = str(row.get("name") or "").strip().lower()
            row_product = str(row.get("product") or "").strip().lower()
            if server_name in (row_name, row_product):
                found = _extract_app_title(row.get("id"), row.get("media"), game_title)
                if found is not None:
                    matches.append(found)
        if len(matches) == 1:
            return matches[0], f"discovered from /:api/titles matching {info.get('name')!r}"

    return "auto", "fallback auto (capture caller via APT at entry 0)"


def format_queue_plan(entries, managed, return_spec, backups):
    lines = ["version 1", f"return {return_spec}"]
    if managed:
        lines.append("managed " + " ".join(managed))
    for name in OWNED_FILES:
        if name in backups:
            lines.append(f"backup {name} {backups[name]}")
    for entry in entries:
        lines.append(f"entry {entry.name}")
        for dest, blob in entry.blob_refs:
            lines.append(f"  file {dest} {blob}")
    return ("\n".join(lines) + "\n").encode("ascii")


def format_queue_state(index, phase, return_tid="0000000000000000", return_media=0):
    return (f"version=1\nindex={index}\nphase={phase}\n"
            f"return_tid={return_tid}\nreturn_media={return_media}\n").encode("ascii")


def parse_kv_file(data):
    fields = {}
    for line in data.decode("ascii", "replace").splitlines():
        text = line.strip()
        if not text or text.startswith("#") or "=" not in text:
            continue
        key, value = text.split("=", 1)
        fields[key.strip()] = value.strip()
    return fields


def queue_state_path(options, started):
    options.out.mkdir(parents=True, exist_ok=True)
    path, number = options.out / f"queue-{started}.json", 1
    while path.exists():
        number += 1
        path = options.out / f"queue-{started}-{number}.json"
    return path


def load_queue_state(path):
    try:
        state = json.loads(Path(path).read_text())
    except (OSError, ValueError) as error:
        raise ConfigError(f"--resume {path}: {error}") from None
    if (not isinstance(state, dict) or state.get("kind") != "queue"
            or state.get("version") != QUEUE_STATE_VERSION
            or not isinstance(state.get("entries"), list)):
        raise ConfigError(f"--resume {path}: not a queue state of this tool")
    root = state.get("root", STANDARD_ROOT)
    if root != GAME_ROOT:
        raise ConfigError(f"--resume {path}: that queue used {root}: give --root {root}")
    if state.get("cleaned"):
        raise ConfigError(f"--resume {path}: that queue is finished; its files are off the card")
    return state


def queue_leftovers(state, state_path):
    if state.get("cleaned"):
        return
    say(f"queue: state and test files are still on the card under {queue_root()}")
    root = "" if GAME_ROOT == STANDARD_ROOT else f" --root {GAME_ROOT}"
    say(f"queue: when the file server is back, run: console-deploy.py{root} queue --out {state['out']} "
        f"--resume {state_path}   (with the same --url and --proxy)")


def guarded_queue(state, state_path, action):
    try:
        return action()
    except BaseException:
        queue_leftovers(state, state_path)
        raise


def prepare_queue(options, environ):
    title = title_of(options)
    if options.return_title is not None or (environ.get(ENV_RETURN_TITLE) or "").strip():
        # Validate explicit return title before touching the console.
        discover_return_title(None, options, environ, title)
    entries, blobs, managed, has_settings = read_queue_manifest(
        options.manifest, options.settings, allow_no_quit=bool(getattr(options, "allow_no_quit", False))
    )
    build = local_build(options, options.launch) if options.build is not None else None
    return QueuePlan(entries, blobs, managed, options.launch, title, build, has_settings)


def put_verified_bytes(console, options, remote, data):
    console.put_bytes(remote, data)
    if options.verify == "hash" and console.hash(remote, len(data), options.algo) != bytes_digest(data, options.algo):
        raise DeployError(f"{remote} differs on the console after upload")


def backup_player_files_for_queue(console, options, state, state_path):
    sizes = console.tree(USER_ROOT, 1) or {}
    state["owned"] = {}
    backups = {}
    qfiles = f"{queue_root()}/files"
    for name in OWNED_FILES:
        remote = f"{USER_ROOT}/{name}"
        copy = f"{USER_ROOT}/{name}{OWNED_COPY}"
        if sizes.get(copy) is not None:
            say(f"{name}: an earlier session did not put it back; its copy is the player's file")
            data = console.fetch(copy) if sizes[copy] else b""
        else:
            data = console.fetch(remote) if sizes.get(remote) else b""
        state["owned"][name] = base64.b64encode(data).decode("ascii")
        save_state(state_path, state)
        state_path.with_name(f"{state_path.stem}-{name}").write_bytes(data)
        if data:
            bak_name = f"bak-{name}"
            put_verified_bytes(console, options, f"{qfiles}/{bak_name}", data)
            backups[name] = bak_name
            say(f"{name}: backed up ({len(data)} bytes) locally and as {QUEUE_DIR_NAME}/files/{bak_name}")
        else:
            backups[name] = "absent"
            say(f"{name}: absent on card (recorded for restore)")
    return backups


def stage_entry_on_card(console, options, state, entry_index):
    entry = state["entries"][entry_index]
    keep = {dest for dest, _ in entry["files"]}
    sizes = console.tree(USER_ROOT, 1) or {}
    for name in state["managed"]:
        if name not in keep and sizes.get(f"{USER_ROOT}/{name}") is not None:
            console.delete(f"{USER_ROOT}/{name}")
    # Stage script marker last so test-input is complete before arming.
    ordered = sorted(entry["files"], key=lambda pair: pair[0] == SCRIPT_MARKER)
    for dest, blob_name in ordered:
        data = base64.b64decode(state["blobs"][blob_name])
        place_switch(console, options, dest, data)


def restore_player_files_from_queue(console, state):
    algo = state["algo"]
    sizes = console.tree(USER_ROOT, 1) or {}
    for name in state.get("managed", []):
        if name in OWNED_FILES:
            continue
        remote = f"{USER_ROOT}/{name}"
        if sizes.get(remote) is not None:
            console.delete(remote)
            say(f"{name}: removed")
    for name, text in state.get("owned", {}).items():
        remote = f"{USER_ROOT}/{name}"
        data = base64.b64decode(text)
        held_size = sizes.get(remote)
        if data:
            already_same = (held_size == len(data)
                            and console.hash(remote, len(data), algo) == bytes_digest(data, algo))
            if already_same:
                say(f"{name}: already restored ({len(data)} bytes)")
            else:
                console.put_bytes(remote, data)
                if console.hash(remote, len(data), algo) != bytes_digest(data, algo):
                    raise DeployError(f"{name} differs on the console after restore")
                say(f"{name}: restored ({len(data)} bytes)")
        else:
            if held_size is not None:
                console.delete(remote)
                say(f"{name}: removed (player had none)")
            else:
                say(f"{name}: absent (as player had it)")
        copy = f"{USER_ROOT}/{name}{OWNED_COPY}"
        if sizes.get(copy) is not None:
            console.delete(copy)
    if console.tree(queue_root(), 0) is not None:
        console.delete(queue_root())
        say(f"{QUEUE_DIR_NAME}: removed from card")
    report_present(console)
    state["cleaned"] = True


def make_entry_output_dir(base_dir, started):
    target, number = base_dir / started, 1
    while target.exists():
        number += 1
        target = base_dir / f"{started}-{number}"
    target.mkdir(parents=True, exist_ok=True)
    return target


def build_entry_session_dir(entry_dir):
    session_dir = entry_dir / SESSION_SUBDIR
    session_dir.mkdir(parents=True, exist_ok=True)
    parts = []
    for name in ("headless.prev.log", "headless.log"):
        log_path = entry_dir / name
        if log_path.is_file():
            parts.append(log_path.read_bytes())
    combined = b"".join(parts)
    if combined:
        (session_dir / "headless.log").write_bytes(combined)
    measure_path = entry_dir / "measure.log"
    if measure_path.is_file():
        (session_dir / "measure.log").write_bytes(measure_path.read_bytes())
    pages = sorted((entry_dir / "dumps").glob("*.txt")) if (entry_dir / "dumps").is_dir() else []
    if pages:
        dumps_out = session_dir / "dumps"
        dumps_out.mkdir(exist_ok=True)
        for page in pages:
            shutil.copyfile(page, dumps_out / page.name)
    return session_dir, combined


def fetch_new_dumps_into(console, target_dir, state, options):
    if "dumps" not in state:
        return []
    try:
        found = list_dumps(console)
    except DeployError as error:
        say(f"dumps: {error}")
        return []
    before = state["dumps"]
    new = [(name, size) for name, size in found.items() if before.get(name) != size]
    state["dumps"] = found
    if not new:
        return []
    tool = load_crash_dump_tool()
    elf = session_elf(options)
    title = state.get("title", title_of(options))
    dumps_dir = target_dir / "dumps"
    dumps_dir.mkdir(parents=True, exist_ok=True)
    summaries = []
    for name, size in new:
        remote = f"{DUMP_FOLDER}/{name}"
        dest = dumps_dir / name
        got = console.download(remote, dest)
        if got != size:
            raise DeployError(f"{remote}: received {got:,} bytes, the console lists {size:,}")
        text, _ = tool.page(dest, elf=elf, title=title)
        dest.with_name(name + ".txt").write_text(text)
        summary = dump_summary(text)
        summaries.append(f"{name}: {summary}")
        say(f"fault dump: {name}: {summary}")
    return summaries


def summarize_entry_dir(entry_dir, entry_info, status, reason, dumps=()):
    session_dir, combined = build_entry_session_dir(entry_dir)
    ran = build_ran(combined) if combined else None
    measure_bytes = (entry_dir / "measure.log").stat().st_size if (entry_dir / "measure.log").is_file() else None
    watchdog_tail = ""
    wd_path = entry_dir / "watchdog.log"
    if wd_path.is_file():
        lines = [line for line in wd_path.read_text(encoding="utf-8", errors="replace").splitlines() if line.strip()]
        if lines:
            watchdog_tail = lines[-1]
    return {
        "name": entry_info["name"],
        "status": status,
        "reason": reason,
        "dir": str(entry_dir),
        "session_dir": str(session_dir),
        "build": f"{ran[0]} {ran[1]}" if ran else "-",
        "build_commit": ran[0] if ran else "",
        "build_form": ran[1] if ran else "",
        "measure_bytes": measure_bytes,
        "scripted": bool(entry_info.get("scripted")),
        "watchdog": watchdog_tail,
        "dumps": list(dumps),
    }


def collect_frozen_entry(console, options, state, entry_idx, phase):
    entry_info = state["entries"][entry_idx]
    entry_dir = make_entry_output_dir(Path(state["out"]) / entry_info["name"], state["started"])
    listing = console.tree(USER_ROOT, 1) or {}
    for name in SESSION_LOGS:
        remote = f"{USER_ROOT}/{name}"
        size = listing.get(remote)
        if size is None:
            continue
        dest = entry_dir / name
        got = console.download(remote, dest)
        if got != size:
            raise DeployError(f"{remote}: received {got:,} bytes, the console lists {size:,}")
        say(f"  fetched  {name}  {got:,} bytes (frozen entry {entry_idx:02d}-{entry_info['name']})")
        console.delete(remote)
    reason = "put_back" if phase == "staged" else "freeze"
    (entry_dir / "result.txt").write_text(
        f"entry={entry_info['name']}\nindex={entry_idx}\nstatus=frozen\nreason={reason}\n", encoding="ascii")
    dumps = fetch_new_dumps_into(console, entry_dir, state, options)
    record = summarize_entry_dir(entry_dir, entry_info, "frozen", reason, dumps)
    state.setdefault("fetched", {})[str(entry_idx)] = record
    return record


def fetch_archived_entries(console, options, state):
    out_root = Path(state["out"])
    out_root.mkdir(parents=True, exist_ok=True)
    # Download queue.log for full audit trail when present.
    qlog_remote = f"{queue_root()}/queue.log"
    if console.tree(qlog_remote, 0) is not None:
        qlog_dest = out_root / f"queue-{state['started']}.log"
        console.download(qlog_remote, qlog_dest)
        say(f"  fetched  queue.log -> {qlog_dest}")

    logs_base = f"{queue_root()}/logs"
    logs_tree = console.tree(logs_base) or {}
    fetched = state.setdefault("fetched", {})
    frozen_3ds_dirs = []

    for idx, entry_info in enumerate(state["entries"]):
        key = str(idx)
        if key in fetched:
            continue
        folder_prefix = f"{logs_base}/{idx:02d}-{entry_info['name']}/"
        remote_files = [(path, size) for path, size in sorted(logs_tree.items())
                        if size is not None and path.startswith(folder_prefix)]
        if not remote_files:
            fetched[key] = {
                "name": entry_info["name"],
                "status": "skipped",
                "reason": "not run",
                "dir": "-",
                "session_dir": "-",
                "build": "-",
                "build_commit": "",
                "build_form": "",
                "measure_bytes": None,
                "scripted": bool(entry_info.get("scripted")),
                "watchdog": "",
                "dumps": [],
            }
            continue
        entry_dir = make_entry_output_dir(out_root / entry_info["name"], state["started"])
        for remote, size in remote_files:
            rel = remote[len(folder_prefix):]
            dest = entry_dir.joinpath(*rel.split("/"))
            dest.parent.mkdir(parents=True, exist_ok=True)
            got = console.download(remote, dest)
            if got != size:
                raise DeployError(f"{remote}: received {got:,} bytes, the console lists {size:,}")
            if options.verify == "hash" and console.hash(remote, size, state["algo"]) != file_digest(dest, state["algo"]):
                raise DeployError(f"{remote}: {state['algo']} mismatch after download")
        result_path = entry_dir / "result.txt"
        result_kv = parse_kv_file(result_path.read_bytes()) if result_path.is_file() else {}
        status = result_kv.get("status", "ok")
        reason = result_kv.get("reason", "unknown")
        say(f"  fetched  {idx:02d}-{entry_info['name']}: {len(remote_files)} files -> {entry_dir} ({status})")
        record = summarize_entry_dir(entry_dir, entry_info, status, reason)
        fetched[key] = record
        if status == "frozen":
            frozen_3ds_dirs.append((key, entry_dir, entry_info))

    # Attach any crash dumps left from 3DS-side freeze recoveries.
    target_for_dumps = frozen_3ds_dirs[-1][1] if frozen_3ds_dirs else (out_root / f"queue-{state['started']}-extra")
    extra_dumps = fetch_new_dumps_into(console, target_for_dumps, state, options)
    if extra_dumps and frozen_3ds_dirs:
        key, entry_dir, entry_info = frozen_3ds_dirs[-1]
        fetched[key] = summarize_entry_dir(entry_dir, entry_info, "frozen", fetched[key]["reason"], extra_dumps)


def print_queue_summary(state):
    rows = []
    problems = []
    commit = state.get("commit", "")
    expected_form = "cia" if state.get("launch") else "3dsx"
    fetched = state.get("fetched", {})

    for idx, entry_info in enumerate(state["entries"]):
        rec = fetched.get(str(idx), {})
        status = rec.get("status", "missing")
        reason = rec.get("reason", "-")
        build_text = rec.get("build", "-")
        measure_bytes = rec.get("measure_bytes")
        measure_text = f"{measure_bytes:,} B" if measure_bytes is not None else "-"
        out_text = rec.get("dir", "-")
        rows.append((f"{idx:02d}", entry_info["name"], status, reason, build_text, measure_text, out_text))

        if status != "ok":
            problems.append(f"entry {idx:02d}-{entry_info['name']}: {status} ({reason})")
        if status == "ok" and rec.get("scripted") and measure_bytes is None:
            problems.append(f"entry {idx:02d}-{entry_info['name']}: scripted run wrote no measure.log")
        ran_commit = rec.get("build_commit", "")
        ran_form = rec.get("build_form", "")
        if ran_commit and commit and not same_commit(ran_commit, commit):
            problems.append(f"entry {idx:02d}-{entry_info['name']}: ran build {ran_commit}, expected {commit}")
        if ran_form and ran_form != expected_form:
            problems.append(f"entry {idx:02d}-{entry_info['name']}: ran as {ran_form}, expected {expected_form}")

    headers = ("#", "entry", "status", "reason", "build", "measure", "out")
    widths = [max(len(headers[col]), *(len(row[col]) for row in rows)) for col in range(len(headers))]
    say()
    say("queue summary:")
    say("  " + "  ".join(headers[col].ljust(widths[col]) for col in range(len(headers))).rstrip())
    for row in rows:
        say("  " + "  ".join(row[col].ljust(widths[col]) for col in range(len(headers))).rstrip())

    for idx, entry_info in enumerate(state["entries"]):
        rec = fetched.get(str(idx), {})
        if rec.get("watchdog") and rec.get("status") != "ok":
            say(f"  {idx:02d}-{entry_info['name']} watchdog: {rec['watchdog']}")
        for dump_line in rec.get("dumps") or []:
            say(f"  {idx:02d}-{entry_info['name']} dump: {dump_line}")

    for line in problems:
        say(f"WARNING: {line}")
    return 1 if problems else 0


def entry_started_before_main(console, state):
    # Check whether an entry staged on the card crashed before main() ran.
    old_remote = f"{USER_ROOT}/{LIMITS_SWITCH}"
    if console.tree(old_remote, 0) is not None and b"start=begun" in console.fetch(old_remote):
        return True
    if console.tree(f"{USER_ROOT}/watchdog.log", 0) is not None:
        return True
    if "dumps" in state:
        try:
            current_dumps = list_dumps(console)
            if any(state["dumps"].get(name) != size for name, size in current_dumps.items()):
                return True
        except DeployError:
            pass
    return False


def run_queue(console, options, state, state_path, mode, reading=(None, 0.0)):
    while True:
        watched = await_server(console, options, mode, reading)
        if watched.kind == "timeout":
            say(f"queue: the file server did not return within {format_duration(options.return_wait)}")
            queue_leftovers(state, state_path)
            return 1
        if watched.kind == "never-left":
            say(f"queue: the file server did not leave within {format_duration(watched.away)}: the title did not start")
            restore_player_files_from_queue(console, state)
            save_state(state_path, state)
            return 1
        if watched.kind == "returned":
            how = "it restarted" if watched.restarted else "its uptime could not be compared"
            say(f"queue: the file server left and came back ({format_duration(watched.away)} away; {how}; "
                f"uptime now {watched.uptime if watched.uptime is not None else '?'} s)")
        else:
            say(f"queue: file server back ({watched.kind})")

        console.wait_idle()
        state_remote = f"{queue_root()}/state.txt"
        if console.tree(state_remote, 0) is None:
            say("queue: state.txt absent on card; finishing")
            break
        card_state = parse_kv_file(console.fetch(state_remote))
        phase = card_state.get("phase", "")
        try:
            idx = int(card_state.get("index", "0"))
        except ValueError:
            idx = 0
        say(f"queue: card state index={idx} phase={phase}")

        if phase in ("finished", "aborted") or idx >= len(state["entries"]):
            break

        # Detect whether Entry 0 never ran at all so we avoid an endless relaunch loop.
        if phase == "staged" and idx == 0 and not entry_started_before_main(console, state):
            say("queue: entry 00 did not start before the file server returned")
            break

        # Entry idx froze or crashed before finishing.
        say(f"queue: entry {idx:02d}-{state['entries'][idx]['name']} did not finish (phase={phase}); "
            "collecting partial logs and crash dumps")
        collect_frozen_entry(console, options, state, idx, phase)
        save_state(state_path, state)

        next_idx = idx + 1
        if next_idx < len(state["entries"]) and state.get("launch") and not options.no_continue:
            next_name = state["entries"][next_idx]["name"]
            say(f"queue: staging entry {next_idx:02d}-{next_name} and relaunching")
            stage_entry_on_card(console, options, state, next_idx)
            ret_tid = card_state.get("return_tid", "0000000000000000")
            ret_media = card_state.get("return_media", "0")
            put_verified_bytes(console, options, state_remote,
                               format_queue_state(next_idx, "staged", ret_tid, ret_media))
            info = console.info()
            reading = (uptime_of(info), clock())
            try:
                launch_title(console, state["title"])
            except LaunchUnanswered as error:
                say(f"queue: {error}")
            mode = "launch"
            continue
        break

    fetch_archived_entries(console, options, state)
    restore_player_files_from_queue(console, state)
    save_state(state_path, state)
    return print_queue_summary(state)


def print_queue_plan(options, plan, return_spec, return_how, console, environ):
    say("plan: queue")
    say(f"  entries  {len(plan.entries)}, unique blobs {len(plan.blobs)} "
        f"({sum(len(data) for data in plan.blobs.values()):,} bytes)")
    say(f"  return   {return_spec} ({return_how})")
    say(f"  backup   {', '.join(OWNED_FILES)}: backed up locally and under {queue_root()}/files/")
    for idx, entry in enumerate(plan.entries):
        names = ", ".join(dest for dest, _ in entry.files) or "none"
        say(f"  entry {idx:02d} {entry.name:<20} files: {names}")
    if plan.launch:
        say(f"  launch   title {plan.title:016X} once; entries self-restart on console")
    else:
        say("  start    by hand: start the title on the console; this command waits for return")
    leave = options.leave_wait if options.leave_wait is not None else (
        LEAVE_WAIT_LAUNCH if plan.launch else LEAVE_WAIT_HAND)
    say(f"  wait     leave up to {format_duration(leave)}, return up to {format_duration(options.return_wait)}")
    say(f"  fetch    {queue_root()}/logs/<ii>-<NAME>/* into {options.out}/<NAME>/<date>/")
    if console is not None:
        game, missing, why = card_missing(console, environ)
        if why is not None:
            say(f"game files: the card could not be listed ({why})")
        elif missing:
            say_missing(game, missing)
            say("the queue would " + ("go on with --allow-missing" if options.allow_missing else "be refused"))
        elif game.required:
            say(f"game files: all {len(game.required)} required files are on the card")
    say("the console was " + ("read, nothing was sent" if console is not None else "not contacted; nothing was sent"))


def command_queue(options, environ):
    if options.resume is not None:
        state = load_queue_state(options.resume)
        console = connect(options, environ)
        state_path = Path(options.resume)
        say(f"queue: resuming {state_path} ({len(state['entries'])} entries)")
        return guarded_queue(state, state_path, lambda: run_queue(console, options, state, state_path, "resume"))

    plan = prepare_queue(options, environ)
    if options.dry_run:
        console = connect(options, environ) if options.compare else None
        info = console.info() if console is not None else None
        return_spec, return_how = discover_return_title(console, options, environ, plan.title, info)
        print_queue_plan(options, plan, return_spec, return_how, console, environ)
        return 0

    console = connect(options, environ)
    say("queue: the console (read only)")
    info = console.info()
    say(f"console: {info.get('name')} {info.get('version')}, {info.get('model')}, firmware {info.get('firmware')}")
    uptime = uptime_of(info)
    console.wait_idle()
    say(title_line(console, plan.title))
    if plan.launch and installed_row(console.titles()[1], plan.title) is None:
        raise DeployError(f"title {plan.title:016X} is not installed: run install first; nothing was changed")
    check_build(console, options, plan)
    check_game_files(console, options, environ)
    queue_scripts = [
        (f"queue entry {entry.name}", data)
        for entry in plan.entries
        for name, data in entry.files
        if name == SCRIPT_SWITCH
    ]
    check_loadsave_slots(console, queue_scripts)

    # Refuse to overwrite an active unfinished queue on the card.
    existing_state_remote = f"{queue_root()}/state.txt"
    if console.tree(existing_state_remote, 0) is not None:
        existing_kv = parse_kv_file(console.fetch(existing_state_remote))
        if existing_kv.get("phase") in ("staged", "running"):
            raise DeployError(f"an unfinished queue is already on the card ({queue_root()}/state.txt "
                              f"phase={existing_kv.get('phase')}): resume or remove it first; nothing was changed")

    # Refuse if non-owned managed switches already sit on the card.
    sizes, _ = read_switches(console)
    conflicts = [name for name in plan.managed if name not in OWNED_FILES and sizes.get(name) is not None]
    if conflicts:
        raise DeployError(f"switches already on the card conflict with the queue: {', '.join(conflicts)}; "
                          "clear them first; nothing was changed")

    return_spec, return_how = discover_return_title(console, options, environ, plan.title, info)
    say(f"return title: {return_spec} ({return_how})")

    try:
        dumps = list_dumps(console)
        say(f"dumps on the card: {len(dumps)}")
    except DeployError as error:
        dumps = None
        say(f"dumps: {error}")

    reading_at = clock()
    started = stamp()
    state = {
        "kind": "queue",
        "version": QUEUE_STATE_VERSION,
        "started": started,
        "root": GAME_ROOT,
        "out": str(options.out),
        "algo": options.algo,
        "launch": plan.launch,
        "title": plan.title,
        "commit": plan.build.commit if plan.build else "",
        "return_spec": return_spec,
        "managed": plan.managed,
        "blobs": {name: base64.b64encode(data).decode("ascii") for name, data in sorted(plan.blobs.items())},
        "entries": [{"name": entry.name, "files": entry.blob_refs, "scripted": entry.steps > 0}
                    for entry in plan.entries],
        "owned": {},
        "fetched": {},
        "cleaned": False,
    }
    if dumps is not None:
        state["dumps"] = dumps
    state_path = queue_state_path(options, started)
    save_state(state_path, state)

    def go():
        ensure_folder(console, USER_ROOT)
        ensure_folder(console, queue_root())
        ensure_folder(console, f"{queue_root()}/files")
        ensure_folder(console, f"{queue_root()}/logs")

        backups = backup_player_files_for_queue(console, options, state, state_path)

        for blob_name, data in sorted(plan.blobs.items()):
            put_verified_bytes(console, options, f"{queue_root()}/files/{blob_name}", data)
        say(f"queue: uploaded {len(plan.blobs)} deduplicated payload blobs "
            f"({sum(len(d) for d in plan.blobs.values()):,} bytes)")

        plan_bytes = format_queue_plan(plan.entries, plan.managed, return_spec, backups)
        put_verified_bytes(console, options, f"{queue_root()}/plan.txt", plan_bytes)

        # Pre-stage Entry 0 so startup reads its settings and switches immediately on boot.
        stage_entry_on_card(console, options, state, 0)
        put_verified_bytes(console, options, f"{queue_root()}/state.txt", format_queue_state(0, "staged"))
        say(f"queue: staged entry 00-{plan.entries[0].name} of {len(plan.entries)}")

        mode = "launch"
        if plan.launch:
            try:
                launch_title(console, plan.title)
            except LaunchUnanswered as error:
                say(f"queue: {error}")
        else:
            mode = "hand"
            say("start: launch the title on the console; this command waits for the queue to finish")
        return run_queue(console, options, state, state_path, mode, (uptime, reading_at))

    return guarded_queue(state, state_path, go)


COMMANDS = {"status": command_status, "push-build": command_push_build, "sync-data": command_sync_data,
            "send-file": command_send_file,
            "switch": command_switch, "script": command_script, "fetch-logs": command_fetch_logs,
            "crash-dumps": command_crash_dumps,
            "server-log": command_server_log, "install": command_install, "launch": command_launch,
            "session": command_session, "queue": command_queue}


def switch_help():
    lines = ["switches (a marker is an empty file; the game reads each once at start-up):"]
    width = max(len(name) for name in SWITCHES)
    for name, (kind, note) in SWITCHES.items():
        lines.append(f"  {name:<{width}}  {kind:<7} {note}")
    return "\n".join(lines)


def parse_root(text):
    if not ROOT_NAME.fullmatch(text):
        raise argparse.ArgumentTypeError(f"{text!r} is no folder like /3ds/name")
    return text


def add_global_options(parser, defaults):
    def default(value):
        return value if defaults else argparse.SUPPRESS

    parser.add_argument("--root", type=parse_root, default=default(STANDARD_ROOT), metavar="/3ds/NAME",
                        help="the card folder of a build made with GTASA_3DS_ROOT, whose own title is then meant "
                             f"(default {STANDARD_ROOT})")
    parser.add_argument("--url", default=default(None), help=f"console address, http://HOST[:PORT] (or {ENV_URL})")
    parser.add_argument("--proxy", default=default(None), help=f"HTTP proxy used as a CONNECT tunnel (or {ENV_PROXY})")
    parser.add_argument("--dry-run", action="store_true", default=default(False),
                        help="list the actions, byte totals and an estimate; send nothing")
    parser.add_argument("--compare", action="store_true", default=default(False),
                        help="with --dry-run, read the console's listing first (read-only requests)")
    parser.add_argument("--rate", type=float, default=default(DEFAULT_RATE), metavar="MB/S",
                        help=f"transfer rate for the estimate, decimal MB/s (default {DEFAULT_RATE:g})")
    parser.add_argument("--timeout", type=float, default=default(60.0), metavar="SECONDS",
                        help="socket timeout of one request (default 60)")
    parser.add_argument("--retries", type=int, default=default(4), metavar="N",
                        help="retries of one request after a drop or a busy answer (default 4)")
    parser.add_argument("--wait-idle", type=float, default=default(WAIT_IDLE), metavar="SECONDS",
                        help=f"how long to wait for the console's transfers to end (default {WAIT_IDLE:g}: the console "
                             "ends a stalled upload after 60 s and lists its part for 120 s more)")
    parser.add_argument("--rate-floor", type=float, default=default(RATE_FLOOR), metavar="MB/S",
                        help=f"close a connection that stays below this rate; the console's log decides whether "
                             f"the partial file is discarded or continued (default {RATE_FLOOR:g}; 0 switches it off)")
    parser.add_argument("--rate-window", type=float, default=default(RATE_WINDOW), metavar="SECONDS",
                        help=f"how long the rate must stay below the floor (default {RATE_WINDOW:g})")
    parser.add_argument("--max-reconnects", type=int, default=default(MAX_RECONNECTS), metavar="N",
                        help=f"continuations of one file on a new connection for a low rate (default {MAX_RECONNECTS})")
    parser.add_argument("--max-restarts", type=int, default=default(MAX_RESTARTS), metavar="N",
                        help=f"times one file starts again after a slow partial file is discarded "
                             f"(default {MAX_RESTARTS})")
    parser.add_argument("--max-rate", type=float, default=default(0.0), metavar="MB/S",
                        help="hold the average send rate of a connection at or under this (default: no bound)")
    parser.add_argument("--range-size", type=float, default=default(RANGE_MB), metavar="MB",
                        help=f"a file of at least 1.5 ranges goes up in ranges of this size, the console copying the "
                             f"partial file after each (default {RANGE_MB:g}; 0 switches it off)")
    parser.add_argument("--verify", choices=("hash", "size"), default=default("hash"),
                        help="compare by hash on the console (default) or by size only")
    parser.add_argument("--algo", choices=("sha256", "crc32"), default=default("sha256"),
                        help="hash the console computes (default sha256)")


def add_session_options(session):
    session.add_argument("--out", type=Path, required=True,
                         help="directory that receives the dated log directory and the session's state file")
    session.add_argument("--set", action="append", nargs="+", default=[], metavar=("NAME", "VALUE"),
                         help="a switch for this session only, with its values as for switch set (repeatable, one "
                              "switch each); a file already on the card with the same content stays")
    session.add_argument("--script", type=Path, metavar="FILE",
                         help=f"the scripted input for this session: places {SCRIPT_SWITCH} and {SCRIPT_MARKER}; "
                              "appends quit 2000 ms after the last step when missing")
    session.add_argument("--keep-open", action="store_true",
                         help="place --script unchanged, without appending a quit step")
    session.add_argument("--allow-no-quit", action="store_true",
                         help="allow --keep-open scripts without quit or closegame")
    session.add_argument("--launch", action="store_true",
                         help="start the installed title through the file server; without it the 3dsx is started by "
                              "hand from the Homebrew Launcher")
    session.add_argument("--title", metavar="ID", help="title id to start, 16 hex digits (default: the folder's)")
    session.add_argument("--build", type=Path, metavar="DIR",
                         help="the play build: a folder with the .cia, the .3dsx and commit.txt; the build on the "
                              "card is compared with it and the build the session ran is checked against its commit")
    session.add_argument("--elf", type=Path, metavar="FILE",
                         help="ELF used to decode a fault dump produced by the session")
    session.add_argument("--cia-path", metavar="SDPATH",
                         help=f"the CIA on the card, compared with --build for --launch (default {CIA_PATH}, or "
                              "/cias/gtasa-3ds-NAME.cia with --root /3ds/NAME)")
    session.add_argument("--3dsx-path", dest="dsx_path", metavar="SDPATH",
                         help="the 3dsx on the card, compared with --build when it is started by hand")
    session.add_argument("--any-build", action="store_true", help="go on when the build on the card is not the play build")
    session.add_argument("--allow-missing", action="store_true",
                         help="go on when required game files are missing on the card")
    session.add_argument("--against", type=Path, metavar="DIR",
                         help="an emulator run folder: the summary prints the session beside it")
    session.add_argument("--windows", type=int, default=SUMMARY_WINDOWS, metavar="N",
                         help=f"rows of the summary's window table, 0 for all (default {SUMMARY_WINDOWS})")
    session.add_argument("--leave-wait", type=float, metavar="SECONDS",
                         help=f"how long the file server may keep answering before the title is taken as not "
                              f"started (default {LEAVE_WAIT_LAUNCH:g} with --launch, {LEAVE_WAIT_HAND:g} without)")
    session.add_argument("--return-wait", type=float, default=RETURN_WAIT, metavar="SECONDS",
                         help=f"how long to wait for the file server after it left (default {RETURN_WAIT:g})")
    session.add_argument("--poll", type=float, default=POLL_SECONDS, metavar="SECONDS",
                         help=f"seconds between probes of the file server (default {POLL_SECONDS:g})")
    session.add_argument("--resume", type=Path, metavar="FILE",
                         help="finish a session whose wait ended without the server: wait, fetch, remove, summarise")


def check_session_options(parser, options):
    if options.resume is not None and (options.set or options.script or options.launch or options.build
                                       or options.allow_no_quit):
        parser.error("--resume finishes a session that was started: it takes no --set, --script, --launch, --build "
                     "or --allow-no-quit")
    if options.poll <= 0 or options.return_wait <= 0 or (options.leave_wait is not None and options.leave_wait <= 0):
        parser.error("--poll, --return-wait and --leave-wait must be positive")
    if options.windows < 0:
        parser.error("--windows must not be negative")


def add_queue_options(queue):
    queue.add_argument("--out", type=Path, required=True,
                       help="directory receiving per-entry log folders and the queue state file")
    queue.add_argument("--manifest", type=Path, metavar="FILE",
                       help="queue manifest file (JSON or line-per-entry text)")
    queue.add_argument("--settings", type=Path, metavar="FILE",
                       help=f"default {SETTINGS_FILE} applied to entries that do not set their own")
    queue.add_argument("--return-title", metavar="ID|auto|none",
                       help=f"title id to return to after the last entry, 'auto', or 'none' (or {ENV_RETURN_TITLE})")
    queue.add_argument("--launch", action="store_true",
                       help="launch the installed title once through the file server")
    queue.add_argument("--title", metavar="ID",
                       help="title id to start, 16 hex digits (default: the folder's)")
    queue.add_argument("--build", type=Path, metavar="DIR",
                       help="play build folder with the .cia, .elf and commit.txt")
    queue.add_argument("--elf", type=Path, metavar="FILE",
                       help="ELF used to decode any fault dump produced during the queue")
    queue.add_argument("--cia-path", metavar="SDPATH",
                       help=f"the CIA on the card compared with --build (default {CIA_PATH})")
    queue.add_argument("--any-build", action="store_true",
                       help="go on when the build on the card differs from --build")
    queue.add_argument("--allow-missing", action="store_true",
                       help="go on when required game files are missing on the card")
    queue.add_argument("--leave-wait", type=float, metavar="SECONDS",
                       help=f"seconds to wait for the file server to leave (default {LEAVE_WAIT_LAUNCH:g} with --launch)")
    queue.add_argument("--return-wait", type=float, default=RETURN_WAIT, metavar="SECONDS",
                       help=f"seconds to wait for the file server to return (default {RETURN_WAIT:g})")
    queue.add_argument("--poll", type=float, default=POLL_SECONDS, metavar="SECONDS",
                       help=f"seconds between probes of the file server (default {POLL_SECONDS:g})")
    queue.add_argument("--windows", type=int, default=SUMMARY_WINDOWS, metavar="N",
                       help=f"summary window count limit (default {SUMMARY_WINDOWS})")
    queue.add_argument("--resume", type=Path, metavar="STATE_FILE",
                       help="resume waiting, freeze recovery, log fetch and restore from a queue state file")
    queue.add_argument("--no-continue", action="store_true",
                       help="on freeze return, collect logs and restore without relaunching remaining entries")
    queue.add_argument("--allow-no-quit", action="store_true",
                       help="allow keep_open manifest scripts without quit or closegame")


def check_queue_options(parser, options):
    if options.resume is None and options.manifest is None:
        parser.error("queue requires --manifest or --resume")
    if options.resume is not None and (options.manifest or options.settings or options.return_title is not None or
                                       options.launch or options.build or options.allow_no_quit):
        parser.error("--resume continues a started queue: it takes no --manifest, --settings, --return-title, "
                     "--launch, --build or --allow-no-quit")
    if options.poll <= 0 or options.return_wait <= 0 or (options.leave_wait is not None and options.leave_wait <= 0):
        parser.error("--poll, --return-wait and --leave-wait must be positive")
    if options.windows < 0:
        parser.error("--windows must not be negative")


def parse_args(argv):
    use_root(STANDARD_ROOT)
    common = argparse.ArgumentParser(add_help=False)
    add_global_options(common, False)
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    add_global_options(parser, True)
    commands = parser.add_subparsers(dest="command", required=True)
    status = commands.add_parser("status", parents=[common], help="is the server answering and idle")
    status.add_argument("--title", metavar="ID", help="title id to look up, 16 hex digits (default: the folder's)")
    build = commands.add_parser("push-build", parents=[common], help="upload a .3dsx or .cia")
    build.add_argument("--put", nargs=2, action="append", required=True, metavar=("LOCAL", "SDPATH"),
                       help="a build file and its absolute SD path (repeatable)")
    data = commands.add_parser("sync-data", parents=[common], help="mirror game folders and the texture cache")
    data.add_argument("--game-dir", type=Path, help="directory holding anim, audio, data, models and text")
    data.add_argument("--cache", type=Path, help="textures.cache to send to /3ds/gtasa/texcache")
    data.add_argument("--pack-cache", type=Path, metavar="FILE",
                      help=f"{CACHE_NAME} to pack as a 7z and send as {PACK_REMOTE}; unpack it on the console")
    data.add_argument("--pack-dictionary", type=int, default=PACK_DICTIONARY_MIB, metavar="MIB",
                      help=f"7z dictionary of the packed cache (default {PACK_DICTIONARY_MIB}; the file server "
                           f"advises at most {PACK_ADVISED_MIB})")
    data.add_argument("--pack-dir", type=Path, metavar="DIR",
                      help=f"where {PACK_NAME} is built and kept for the next run (default: a folder of the "
                           "system's temporary directory)")
    data.add_argument("--sevenzip", metavar="PROGRAM",
                      help=f"the 7z program (default: the first of {', '.join(SEVENZIP_NAMES)} on the path)")
    data.add_argument("--copy-from", type=parse_root, metavar="/3ds/NAME",
                      help="copy a file on the card itself when this other folder holds it with the local file's size; "
                           "each copy is compared with the local file by hash")
    data.add_argument("--copy-cache", action="store_true",
                      help=f"with --copy-from, copy that folder's {CACHE_NAME} on the card; it is never sent")
    data.add_argument("--folder", action="append", choices=GAME_FOLDERS, help="only this folder (repeatable)")
    data.add_argument("--exclude", action="append", default=[], metavar="GLOB",
                      help="leave out files whose name or path below the game folder matches, any case "
                           f"(repeatable; always on: {', '.join(DEFAULT_EXCLUDES)})")
    data.add_argument("--no-default-excludes", action="store_true",
                      help=f"send the names {', '.join(DEFAULT_EXCLUDES)} too, unless --exclude names them")
    data.add_argument("--delete-extra", action="store_true",
                      help="list console entries that are not local, and delete them with --yes")
    data.add_argument("--yes", action="store_true", help="confirm --delete-extra")
    data.add_argument("--allow-missing", action="store_true",
                      help="go on when required game files are neither in the game directory nor on the card")
    sending = commands.add_parser("send-file", parents=[common], help="send one file to a path below /3ds/gtasa")
    sending.add_argument("local", type=Path, help="the local file")
    sending.add_argument("remote", metavar="SDPATH", help=f"the absolute SD path, below {GAME_ROOT}/")
    switch = commands.add_parser("switch", parents=[common], help="place or remove a switch file under user/",
                                 description="Place, remove or list the files the game reads under user/ at start-up.",
                                 epilog=switch_help(), formatter_class=argparse.RawDescriptionHelpFormatter)
    switch.add_argument("action", choices=("set", "clear", "list"))
    switch.add_argument("name", nargs="?", choices=tuple(SWITCHES))
    switch.add_argument("value", nargs="*", help="the value: a number, two numbers for memory-caps, a script file")
    script = commands.add_parser("script", parents=[common], help="place or remove the scripted input",
                                 description=f"place puts FILE as {SCRIPT_SWITCH} and the {SCRIPT_MARKER} marker the "
                                 "game needs to read it; remove takes both away.")
    script.add_argument("action", choices=("place", "remove"))
    script.add_argument("file", nargs="?", type=Path, help="the input script, for place")
    script.add_argument("--draw-distance", metavar="SCALE", help="also place the draw-distance file, for place")
    logs = commands.add_parser("fetch-logs", parents=[common], help="download logs into a dated directory")
    logs.add_argument("--out", type=Path, required=True, help="directory that receives the dated directory")
    logs.add_argument("--include", action="append", metavar="PATTERN",
                      help="more names under user/ to fetch, matched like a shell pattern (default *.log)")
    dumps = commands.add_parser("crash-dumps", parents=[common], help="download ARM11 exception dumps")
    dumps.add_argument("--out", type=Path, required=True, help="directory that receives the dumps directory")
    choice = dumps.add_mutually_exclusive_group()
    choice.add_argument("--name", metavar="FILE", help="download this file instead of the highest-numbered one")
    choice.add_argument("--all", action="store_true", help="download every dump file")
    server_log = commands.add_parser("server-log", parents=[common], help="save the file server's log lines")
    server_log.add_argument("--out", type=Path, required=True,
                            help=f"directory that receives {SERVER_LOG_NAME} (the dated directory of fetch-logs, "
                                 "to keep the two together)")
    install = commands.add_parser("install", parents=[common], help="install the CIA on the card")
    install.add_argument("--path", metavar="SDPATH",
                         help=f"the CIA on the card (default {CIA_PATH}, or /cias/gtasa-3ds-NAME.cia with --root "
                              "/3ds/NAME)")
    install.add_argument("--put", type=Path, metavar="LOCAL", help="upload this CIA to --path first")
    install.add_argument("--title", metavar="ID", help="expected title id, 16 hex digits; the CIA header must match")
    install.add_argument("--install-wait", type=float, default=INSTALL_WAIT, metavar="SECONDS",
                         help=f"how long to wait for the install result (default {INSTALL_WAIT:g})")
    launch = commands.add_parser("launch", parents=[common], help="start the installed title")
    launch.add_argument("--title", metavar="ID", help="title id to start, 16 hex digits (default: the folder's)")
    add_session_options(commands.add_parser(
        "session", parents=[common], help="run one console test session",
        description="Check the console, place the session's switches and script, start the title, wait for the "
                    "file server to return, fetch the logs, remove what was placed and print the session summary. "
                    "A script without quit gets one appended unless --keep-open is given."))
    add_queue_options(commands.add_parser(
        "queue", parents=[common], help="run a self-restarting queue of console starts",
        description="Stage a queue manifest under user/test-queue/, pre-stage entry 0, launch once, wait for "
                    "completion (auto-continuing past frozen entries when relaunched), fetch all logs into "
                    "per-entry session folders, restore player files and print a summary table."))
    options = parser.parse_args(argv)
    use_root(options.root)
    if options.command == "install" and options.path is None:
        options.path = CIA_PATH
    if options.command in ("session", "queue") and options.cia_path is None:
        options.cia_path = CIA_PATH
    if options.command == "sync-data" and options.copy_from == options.root:
        parser.error("--copy-from names the folder the files go to: give the other one")
    if options.compare and not options.dry_run:
        parser.error("--compare needs --dry-run")
    if options.rate <= 0:
        parser.error("--rate must be positive")
    if options.range_size < 0:
        parser.error("--range-size must not be negative")
    if options.command == "session":
        check_session_options(parser, options)
    if options.command == "queue":
        check_queue_options(parser, options)
    return options


def main(argv=None, environ=None):
    options = parse_args(sys.argv[1:] if argv is None else argv)
    environ = os.environ if environ is None else environ
    try:
        return COMMANDS[options.command](options, environ)
    except ConfigError as error:
        print(f"console-deploy: refused: {error}", file=sys.stderr)
        return 2
    except Dropped as error:
        print(f"console-deploy: {error}\nconsole-deploy: run the command again: finished files are skipped "
              "and a partly sent file continues", file=sys.stderr)
        return 1
    except DeployError as error:
        print(f"console-deploy: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("console-deploy: interrupted; run the command again to continue", file=sys.stderr)
        return 130


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *_: sys.exit("stopped"))
    sys.exit(main())
