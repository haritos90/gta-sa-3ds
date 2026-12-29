"""Read-only access to PlayStation 2 ISO 9660 disc images and IMG archives."""

from dataclasses import dataclass
from pathlib import Path
import re
import struct
from typing import Optional

DISC_SECTOR = 2048
IMG_SECTOR = 2048
IMG_MAGIC = b"VER2"
IMG_ENTRY = struct.Struct("<IHH24s")
DIRECTORY_FLAG = 2
MULTI_EXTENT_FLAG = 0x80
MAX_DIR_DEPTH = 64
MAX_DIR_BYTES = 16 * 1024 * 1024
MAX_TOTAL_DIR_BYTES = 64 * 1024 * 1024
PAK_FILE_RECORD_SIZE = 52
STRM_PAK_RECORD_SIZE = 16
PACK_NAME_PATTERN = re.compile(r"^[A-Z0-9_-]{1,8}$")

# Official GTA San Andreas PlayStation 2 disc serial numbers and regions.
ACCEPTED_SERIALS = {
    "SLUS-20946": "NTSC-U",
    "SLES-52541": "PAL",
    "SLES-52927": "PAL (Germany)",
    "SLPM-65984": "NTSC-J",
    "SLPM-66788": "NTSC-J",
    "SLPM-55092": "NTSC-J",
    "SLPM-55292": "NTSC-J",
}

# Disc serial and SYSTEM.CNF VER combinations already verified on this port.
VERIFIED_RELEASES = frozenset({
    ("SLUS-20946", "3.00"),
    ("SLES-52541", "2.01"),
})

SERIAL_PATTERN = re.compile(r"^([A-Z]{4})[_-]?(\d{3})\.?(\d{2})$")

# Core files required on a disc image for standalone conversion.
REQUIRED_DISC_FILES = (
    "STREAM.INI",
    "ANIM/CUTS.IMG",
    "ANIM/PED.IFP",
    "AUDIO/CONFIG/BANKLKUP.DAT",
    "AUDIO/CONFIG/BANKSLOT.DAT",
    "AUDIO/CONFIG/EVENTVOL.DAT",
    "AUDIO/CONFIG/PAKFILES.DAT",
    "AUDIO/CONFIG/STRMPAKS.DAT",
    "AUDIO/CONFIG/TRAKLKUP.DAT",
    "DATA/DEFAULT.DAT",
    "DATA/DEFAULT.IDE",
    "DATA/GTA.DAT",
    "DATA/HANDLING.CFG",
    "DATA/PEDS.IDE",
    "DATA/VEHICLES.IDE",
    "DATA/PATHS/CARREC.IMG",
    "DATA/SCRIPT/MAIN.SCM",
    "DATA/SCRIPT/SCRIPT.IMG",
    "MODELS/COLL/PEDS.COL",
    "MODELS/COLL/WEAPONS.COL",
    "MODELS/CUTSCENE.IMG",
    "MODELS/EFFECTS.FXP",
    "MODELS/EFFECTS.TXD",
    "MODELS/FONTS.TXD",
    "MODELS/FRONTEN1.TXD",
    "MODELS/FRONTEN2.TXD",
    "MODELS/GENERIC/VEHICLE.TXD",
    "MODELS/GRASS/GRASS0_1.DFF",
    "MODELS/GRASS/GRASS0_2.DFF",
    "MODELS/GRASS/GRASS0_3.DFF",
    "MODELS/GRASS/GRASS0_4.DFF",
    "MODELS/GRASS/GRASS1_1.DFF",
    "MODELS/GRASS/GRASS1_2.DFF",
    "MODELS/GRASS/GRASS1_3.DFF",
    "MODELS/GRASS/GRASS1_4.DFF",
    "MODELS/GTA3.IMG",
    "MODELS/GTA_INT.IMG",
    "MODELS/HUD.TXD",
    "MODELS/PARTICLE.TXD",
    "MODELS/PLAYER.IMG",
    "MODELS/PS2BTNS.TXD",
    "TEXT/AMERICAN.GXT",
)

# File groups where at least one regional variant must exist on disc.
REQUIRED_DISC_ALTERNATIVES = (
    ("CUTSCENE.NM", "CUTSCENE.PM"),
    ("MODELS/TXD/LOADSCS.TXD", "MODELS/TXD/LOADSUK.TXD"),
)


class DiscError(Exception):
    """The image or an archive in it does not have the expected structure."""


def resolve_output_path(output_root, rel_path):
    """Resolve rel_path under output_root and reject paths escaping the root."""
    if "\0" in str(output_root) or "\0" in str(rel_path):
        raise DiscError(f"output path contains a NUL byte: {rel_path!r}")
    try:
        root = Path(output_root).resolve()
        target = (root / rel_path).resolve()
        rel = target.relative_to(root)
    except ValueError:
        raise DiscError(f"output path escapes destination directory: {rel_path!r}") from None
    if not rel.parts:
        raise DiscError(f"output path points to destination root: {rel_path!r}")
    return target


@dataclass(frozen=True)
class DiscInfo:
    """Identification details parsed from a PlayStation 2 disc image."""

    serial: str
    version: str
    boot_file: str
    vmode: str = ""
    region: str = ""
    verified: bool = False
    warning: Optional[str] = None


class DiscImage:
    """The files of an ISO 9660 image by upper-case path, without mounting it."""

    def __init__(self, path):
        self.path = Path(path)
        self.size = self.path.stat().st_size
        self.file = self.path.open("rb")
        try:
            self.file.seek(16 * DISC_SECTOR)
            volume = self.file.read(DISC_SECTOR)
            if len(volume) != DISC_SECTOR or volume[0] != 1 or volume[1:6] != b"CD001":
                raise DiscError(f"{path} is not an ISO 9660 image")
            volume_sectors = struct.unpack_from("<I", volume, 80)[0]
            self.volume_size = volume_sectors * DISC_SECTOR
            root_len = volume[156]
            root_flags = volume[156 + 25]
            root_sector, root_size = struct.unpack_from("<I4xI", volume, 156 + 2)
            if root_len < 34 or 156 + root_len > DISC_SECTOR:
                raise DiscError(
                    f"corrupt primary volume descriptor: invalid root record length {root_len}"
                )
            if not (root_flags & DIRECTORY_FLAG):
                raise DiscError("corrupt primary volume descriptor: root entry is not a directory")
            if root_flags & MULTI_EXTENT_FLAG:
                raise DiscError("unsupported multi-extent root directory")
            if root_sector < 17:
                raise DiscError(
                    f"corrupt primary volume descriptor: root directory sector {root_sector} < 17"
                )
            self.files = {}
            self._total_dir_bytes = 0
            self._walk(root_sector, root_size, "", [], set(), 0)
        except BaseException:
            self.file.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()

    def _walk(self, sector, size, prefix, visited=None, seen_paths=None, depth=0):
        if visited is None:
            visited = []
            self._total_dir_bytes = 0
        if seen_paths is None:
            seen_paths = set()
        label = prefix.rstrip("/") or "/"
        if depth > MAX_DIR_DEPTH:
            raise DiscError(f"corrupt directory tree: recursion depth exceeds {MAX_DIR_DEPTH} at {label}")
        if sector < 17:
            raise DiscError(f"corrupt directory tree: directory {label} at invalid sector {sector}")
        if size > MAX_DIR_BYTES:
            raise DiscError(
                f"corrupt directory tree: directory {label} size {size} exceeds {MAX_DIR_BYTES} bytes"
            )
        start_offset = sector * DISC_SECTOR
        if start_offset + size > self.size:
            raise DiscError(
                f"image is truncated: directory {label} requires {start_offset + size} bytes, "
                f"image is {self.size} bytes"
            )
        if self._total_dir_bytes + size > MAX_TOTAL_DIR_BYTES:
            raise DiscError(
                f"corrupt directory tree: cumulative directory bytes exceed {MAX_TOTAL_DIR_BYTES} at {label}"
            )
        sector_count = max(1, (size + DISC_SECTOR - 1) // DISC_SECTOR)
        end_sector = sector + sector_count
        for lo, hi in visited:
            if sector < hi and lo < end_sector:
                overlap = max(sector, lo)
                raise DiscError(
                    f"corrupt directory tree: cycle or overlap at directory {label} (sector {overlap})"
                )
        visited.append((sector, end_sector))
        self._total_dir_bytes += size
        self.file.seek(start_offset)
        data = self.file.read(size)
        if len(data) != size:
            raise DiscError(f"image is truncated while reading directory {label}")
        offset = 0
        while offset < len(data):
            length = data[offset]
            if not length:
                # Directory records never span sectors, so advance to the next sector.
                offset = (offset // DISC_SECTOR + 1) * DISC_SECTOR
                continue
            sector_end = (offset // DISC_SECTOR + 1) * DISC_SECTOR
            if length < 34 or offset + length > len(data) or offset + length > sector_end:
                raise DiscError(
                    f"corrupt directory {label}: invalid record length {length} at offset {offset}"
                )
            name_len = data[offset + 32]
            if 33 + name_len > length:
                raise DiscError(
                    f"corrupt directory {label}: name length {name_len} exceeds record length {length}"
                )
            flags = data[offset + 25]
            if flags & MULTI_EXTENT_FLAG:
                raise DiscError(f"unsupported multi-extent record in directory {label} at offset {offset}")
            start, bytes_ = struct.unpack_from("<I4xI", data, offset + 2)
            name = data[offset + 33 : offset + 33 + name_len]
            if name not in (b"\0", b"\1"):
                raw_name = name.decode("latin1")
                if any(ord(ch) < 32 for ch in raw_name):
                    raise DiscError(
                        f"corrupt directory {label}: control character in entry name {raw_name!r}"
                    )
                base_name = raw_name.split(";", 1)[0]
                segment = base_name.rstrip(".").upper()
                if (
                    not segment
                    or segment in (".", "..")
                    or base_name in (".", "..")
                    or any(ch in segment for ch in ("/", "\\", ":"))
                ):
                    raise DiscError(
                        f"corrupt directory {label}: invalid entry name {raw_name!r}"
                    )
                path = prefix + segment
                if path in seen_paths:
                    raise DiscError(f"corrupt directory {label}: duplicate path {path}")
                seen_paths.add(path)
                if flags & DIRECTORY_FLAG:
                    self._walk(start, bytes_, path + "/", visited, seen_paths, depth + 1)
                else:
                    if start < 17:
                        raise DiscError(
                            f"corrupt directory {label}: file {path} at invalid sector {start}"
                        )
                    self.files[path] = (start * DISC_SECTOR, bytes_)
            offset += length

    def span(self, path):
        """Return the offset and size of a file inside the image."""
        try:
            return self.files[path.upper()]
        except KeyError:
            raise DiscError(f"{path} is not on the disc") from None

    def read(self, path):
        offset, size = self.span(path)
        if offset + size > self.size:
            raise DiscError(
                f"image is truncated: {path} requires {offset + size} bytes, "
                f"image is {self.size} bytes"
            )
        self.file.seek(offset)
        data = self.file.read(size)
        if len(data) != size:
            raise DiscError(f"image is truncated while reading {path}")
        return data

    def close(self):
        self.file.close()


def normalize_serial(boot_file):
    """Normalize a PlayStation 2 boot executable name into XXXX-NNNNN form."""
    basename = boot_file.rsplit("/", 1)[-1].upper()
    match = SERIAL_PATTERN.match(basename)
    if match:
        return f"{match.group(1)}-{match.group(2)}{match.group(3)}"
    return basename


def parse_system_cnf(data):
    """Parse BOOT2 path, normalized serial, VER, and VMODE from SYSTEM.CNF bytes."""
    entries = {}
    for line in data.decode("latin1").splitlines():
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        entries[key.strip().upper()] = value.strip()

    boot_raw = entries.get("BOOT2", "")
    if not boot_raw:
        raise DiscError("not a PlayStation 2 disc image: SYSTEM.CNF has no BOOT2 entry")
    boot_part = boot_raw.split(";", 1)[0].strip()
    if ":" in boot_part:
        boot_part = boot_part.split(":", 1)[1]
    boot_file = boot_part.lstrip("\\/").replace("\\", "/").upper()
    if not boot_file:
        raise DiscError("not a PlayStation 2 disc image: SYSTEM.CNF has an empty BOOT2 entry")

    serial = normalize_serial(boot_file)
    version = entries.get("VER", "").strip()
    vmode = entries.get("VMODE", "").strip().upper()
    return boot_file, serial, version, vmode


def _open_disc(image):
    if isinstance(image, DiscImage):
        return image, False
    return DiscImage(image), True


def identify_disc(image):
    """Identify a PlayStation 2 disc image from SYSTEM.CNF without hashing file contents."""
    source, should_close = _open_disc(image)
    try:
        if "SYSTEM.CNF" not in source.files:
            raise DiscError("not a PlayStation 2 disc image: missing SYSTEM.CNF")
        boot_file, serial, version, vmode = parse_system_cnf(source.read("SYSTEM.CNF"))
        region = ACCEPTED_SERIALS.get(serial, "")
        verified = (serial, version) in VERIFIED_RELEASES
        warning = None
        if serial in ACCEPTED_SERIALS and not verified:
            ver_label = f"VER {version}" if version else "unknown version"
            warning = (
                f"unverified GTA San Andreas release {serial} ({ver_label}); "
                f"conversion will proceed, but this release has not been verified on this port"
            )
        return DiscInfo(
            serial=serial,
            version=version,
            boot_file=boot_file,
            vmode=vmode,
            region=region,
            verified=verified,
            warning=warning,
        )
    finally:
        if should_close:
            source.close()


def _parse_audio_pack_names(raw_bytes, record_size, label):
    """Extract upper-case base audio pack names from PAKFILES.DAT or STRMPAKS.DAT."""
    if not raw_bytes or len(raw_bytes) % record_size != 0:
        raise DiscError(f"incomplete disc image: {label} has invalid size {len(raw_bytes)}")
    names = []
    seen = set()
    for offset in range(0, len(raw_bytes), record_size):
        raw_name = raw_bytes[offset : offset + 9].split(b"\x00", 1)[0].decode("latin1").strip().upper()
        if raw_name.endswith("01.PAK"):
            raw_name = raw_name[:-6]
        elif raw_name.endswith(".PAK"):
            raw_name = raw_name[:-4]
        if not raw_name or not PACK_NAME_PATTERN.match(raw_name):
            raise DiscError(f"corrupt pack table: invalid pack entry {raw_name!r} in {label}")
        if raw_name in seen:
            raise DiscError(f"corrupt pack table: duplicate pack entry {raw_name!r} in {label}")
        seen.add(raw_name)
        names.append(raw_name)
    return names


def validate_disc(image, required_files=None, required_alternatives=None):
    """Verify serial acceptance, full image bounds, and standalone required disc files."""
    source, should_close = _open_disc(image)
    try:
        info = identify_disc(source)
        if info.serial not in ACCEPTED_SERIALS:
            raise DiscError(
                f"not a GTA San Andreas PS2 disc image: found {info.serial} ({info.boot_file})"
            )

        # Reject images cut short before the declared volume size or any file extent.
        for path, (offset, size) in sorted(source.files.items()):
            if offset + size > source.size:
                raise DiscError(
                    f"image is truncated: {path} ends at byte {offset + size}, "
                    f"but image size is {source.size} bytes"
                )
        if source.volume_size and source.volume_size > source.size:
            raise DiscError(
                f"image is truncated: volume header declares {source.volume_size} bytes, "
                f"but image size is {source.size} bytes"
            )

        expected_files = REQUIRED_DISC_FILES if required_files is None else required_files
        expected_alts = (
            REQUIRED_DISC_ALTERNATIVES if required_alternatives is None else required_alternatives
        )

        missing = []
        if info.boot_file not in source.files:
            missing.append(info.boot_file)
        for path in expected_files:
            if path.upper() not in source.files:
                missing.append(path)
        for group in expected_alts:
            if not any(candidate.upper() in source.files for candidate in group):
                missing.append(" or ".join(group))

        if required_files is None:
            if "AUDIO/CONFIG/PAKFILES.DAT" in source.files:
                sfx_names = _parse_audio_pack_names(
                    source.read("AUDIO/CONFIG/PAKFILES.DAT"),
                    PAK_FILE_RECORD_SIZE,
                    "AUDIO/CONFIG/PAKFILES.DAT",
                )
                for name in sfx_names:
                    pak_path = f"AUDIO/SFX/{name}01.PAK"
                    if pak_path not in source.files:
                        missing.append(pak_path)
            if "AUDIO/CONFIG/STRMPAKS.DAT" in source.files:
                strm_names = _parse_audio_pack_names(
                    source.read("AUDIO/CONFIG/STRMPAKS.DAT"),
                    STRM_PAK_RECORD_SIZE,
                    "AUDIO/CONFIG/STRMPAKS.DAT",
                )
                for name in strm_names:
                    pak_path = f"AUDIO/STREAMS/{name}.PAK"
                    if pak_path not in source.files:
                        missing.append(pak_path)

        if missing:
            raise DiscError(f"incomplete disc image: missing {', '.join(missing)}")
        return info
    finally:
        if should_close:
            source.close()


class Archive:
    """The entries of an IMG archive that starts at an offset of a file."""

    def __init__(self, path, offset=0, size=None):
        self.path = Path(path)
        self.size = self.path.stat().st_size
        if offset < 0:
            raise DiscError(f"negative archive offset {offset} for {path}")
        if size is not None:
            if size < 0:
                raise DiscError(f"negative archive size {size} for {path}")
            end = offset + size
            if end > self.size:
                raise DiscError(
                    f"archive span [{offset}, {end}) exceeds file size {self.size} of {path}"
                )
            self.end = end
        else:
            self.end = self.size
        self.file = self.path.open("rb")
        try:
            self.offset = offset
            if offset + 8 > self.end:
                raise DiscError(f"truncated archive header at {offset} of {path}")
            self.file.seek(offset)
            header = self.file.read(8)
            if len(header) != 8:
                raise DiscError(f"truncated archive header at {offset} of {path}")
            magic, count = struct.unpack("<4sI", header)
            if magic != IMG_MAGIC:
                raise DiscError(f"no archive at {offset} of {path}")
            dir_bytes = count * IMG_ENTRY.size
            if offset + 8 + dir_bytes > self.end:
                raise DiscError(
                    f"truncated archive directory at {offset} of {path}: "
                    f"requires {offset + 8 + dir_bytes} bytes, archive ends at {self.end} bytes"
                )
            directory = self.file.read(dir_bytes)
            if len(directory) != dir_bytes:
                raise DiscError(f"truncated archive directory at {offset} of {path}")
            header_end = 8 + dir_bytes
            self.entries = []
            for sector, streaming_size, real_size, name in IMG_ENTRY.iter_unpack(directory):
                sectors = real_size or streaming_size
                entry_name = name.split(b"\0", 1)[0].decode("latin1")
                if sector * IMG_SECTOR < header_end:
                    raise DiscError(
                        f"archive entry {entry_name} at sector {sector} overlaps header/directory"
                    )
                self.entries.append((entry_name, sector, sectors))
        except BaseException:
            self.file.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()

    def read(self, entry):
        name, sector, sectors = entry
        if sector < 0 or sectors < 0:
            raise DiscError(f"archive entry {name} has negative span ({sector}, {sectors})")
        expected = sectors * IMG_SECTOR
        start = self.offset + sector * IMG_SECTOR
        if start + expected > self.end:
            raise DiscError(
                f"archive entry {name} is truncated: requires {start + expected} bytes, "
                f"archive ends at {self.end} bytes"
            )
        self.file.seek(start)
        data = self.file.read(expected)
        if len(data) != expected:
            raise DiscError(
                f"archive entry {name} is truncated: read {len(data)} of {expected} bytes"
            )
        return data

    def close(self):
        self.file.close()


class ArchiveWriter:
    """Writes an IMG archive entry by entry, in the order the entries are given."""

    def __init__(self, path, count):
        if count < 0:
            raise DiscError(f"negative archive entry count {count}")
        self.path = Path(path)
        self._closed = False
        self.file = self.path.open("wb")
        try:
            self.count = count
            self.directory = []
            self.sector = (8 + count * IMG_ENTRY.size + IMG_SECTOR - 1) // IMG_SECTOR
            self.file.write(bytes(self.sector * IMG_SECTOR))
        except BaseException:
            self._closed = True
            self.file.close()
            self.path.unlink(missing_ok=True)
            raise

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        if exc_type is not None:
            self.abort()
        else:
            self.close()

    def abort(self):
        """Close the handle and remove the incomplete archive file."""
        if not self._closed:
            self._closed = True
            self.file.close()
            self.path.unlink(missing_ok=True)

    def add(self, name, data):
        if "\0" in name:
            raise DiscError(f"{name!r} contains a NUL byte")
        try:
            encoded = name.encode("latin1")
        except UnicodeEncodeError:
            raise DiscError(f"{name!r} cannot be encoded in Latin-1 for an archive entry") from None
        if not encoded or len(encoded) > 23:
            raise DiscError(f"{name} is too long for an archive entry")
        if self._closed or self.file.closed:
            raise DiscError("archive writer is already closed")
        if len(self.directory) >= self.count:
            raise DiscError(f"cannot add {name}: archive already has {self.count} entries")
        sectors = (len(data) + IMG_SECTOR - 1) // IMG_SECTOR
        if sectors > 0xFFFF:
            raise DiscError(f"{name} is too large for an archive entry")
        if self.sector > 0xFFFFFFFF or self.sector + sectors > 0xFFFFFFFF:
            raise DiscError(f"{name} exceeds 32-bit archive sector limit")
        try:
            self.directory.append(IMG_ENTRY.pack(self.sector, sectors, 0, encoded))
            self.file.write(data)
            self.file.write(bytes(sectors * IMG_SECTOR - len(data)))
            self.sector += sectors
        except BaseException:
            self.abort()
            raise

    def close(self):
        if self._closed:
            return
        self._closed = True
        failed = False
        try:
            if len(self.directory) != self.count:
                failed = True
                raise DiscError(f"{len(self.directory)} entries written, {self.count} announced")
            self.file.seek(0)
            self.file.write(struct.pack("<4sI", IMG_MAGIC, self.count) + b"".join(self.directory))
        except BaseException:
            failed = True
            raise
        finally:
            self.file.close()
            if failed:
                self.path.unlink(missing_ok=True)
