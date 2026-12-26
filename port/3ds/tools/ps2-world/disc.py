"""Read-only access to the files of an ISO 9660 disc image and to IMG archives inside it."""

import struct
from pathlib import Path

DISC_SECTOR = 2048
IMG_SECTOR = 2048
IMG_MAGIC = b"VER2"
IMG_ENTRY = struct.Struct("<IHH24s")
DIRECTORY_FLAG = 2


class DiscError(Exception):
    """The image or an archive in it does not have the expected structure."""


class DiscImage:
    """The files of an ISO 9660 image by upper-case path, without mounting it."""

    def __init__(self, path):
        self.path = Path(path)
        self.file = self.path.open("rb")
        self.file.seek(16 * DISC_SECTOR)
        volume = self.file.read(DISC_SECTOR)
        if len(volume) != DISC_SECTOR or volume[0] != 1 or volume[1:6] != b"CD001":
            self.file.close()
            raise DiscError(f"{path} is not an ISO 9660 image")
        self.files = {}
        self._walk(*struct.unpack_from("<I4xI", volume, 156 + 2), "")

    def _walk(self, sector, size, prefix):
        self.file.seek(sector * DISC_SECTOR)
        data = self.file.read(size)
        offset = 0
        while offset < len(data):
            length = data[offset]
            if not length:
                # Records do not cross sectors: the rest of this one is empty
                offset = (offset // DISC_SECTOR + 1) * DISC_SECTOR
                continue
            start, bytes_ = struct.unpack_from("<I4xI", data, offset + 2)
            name = data[offset + 33 : offset + 33 + data[offset + 32]]
            if name not in (b"\0", b"\1"):
                path = prefix + name.decode("latin1").split(";")[0].rstrip(".").upper()
                if data[offset + 25] & DIRECTORY_FLAG:
                    self._walk(start, bytes_, path + "/")
                else:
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
        self.file.seek(offset)
        return self.file.read(size)

    def close(self):
        self.file.close()


class Archive:
    """The entries of an IMG archive that starts at an offset of a file."""

    def __init__(self, path, offset=0):
        self.file = Path(path).open("rb")
        self.offset = offset
        self.file.seek(offset)
        magic, count = struct.unpack("<4sI", self.file.read(8))
        if magic != IMG_MAGIC:
            self.file.close()
            raise DiscError(f"no archive at {offset} of {path}")
        directory = self.file.read(count * IMG_ENTRY.size)
        self.entries = []
        for sector, sectors, _, name in IMG_ENTRY.iter_unpack(directory):
            self.entries.append((name.split(b"\0")[0].decode("latin1"), sector, sectors))

    def read(self, entry):
        _, sector, sectors = entry
        self.file.seek(self.offset + sector * IMG_SECTOR)
        return self.file.read(sectors * IMG_SECTOR)

    def close(self):
        self.file.close()


class ArchiveWriter:
    """Writes an IMG archive entry by entry, in the order the entries are given."""

    def __init__(self, path, count):
        self.file = Path(path).open("wb")
        self.count = count
        self.directory = []
        self.sector = (8 + count * IMG_ENTRY.size + IMG_SECTOR - 1) // IMG_SECTOR
        self.file.write(bytes(self.sector * IMG_SECTOR))

    def add(self, name, data):
        sectors = (len(data) + IMG_SECTOR - 1) // IMG_SECTOR
        if sectors > 0xFFFF:
            raise DiscError(f"{name} is too large for an archive entry")
        encoded = name.encode("latin1")
        if len(encoded) > 23:
            raise DiscError(f"{name} is too long for an archive entry")
        self.directory.append(IMG_ENTRY.pack(self.sector, sectors, 0, encoded))
        self.file.write(data)
        self.file.write(bytes(sectors * IMG_SECTOR - len(data)))
        self.sector += sectors

    def close(self):
        if len(self.directory) != self.count:
            raise DiscError(f"{len(self.directory)} entries written, {self.count} announced")
        self.file.seek(0)
        self.file.write(struct.pack("<4sI", IMG_MAGIC, self.count) + b"".join(self.directory))
        self.file.close()
