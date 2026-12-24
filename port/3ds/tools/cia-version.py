#!/usr/bin/env python3
"""Write MAJOR.MINOR.PATCH into the ticket and the title metadata of a CIA.

makerom 0.19.0 drops the middle part of the title version it is given.
The signatures are not renewed: custom firmware does not check them.
"""

import argparse
import re
import sys

HEADER_BYTES = 0x2020
SIGNATURE_FIRST = 0x10000
SIGNATURE_SIZES = (0x240, 0x140, 0x80, 0x240, 0x140, 0x80)
TICKET_VERSION_AT = 0xA6
TMD_VERSION_AT = 0x9C
PART_LIMITS = (63, 63, 15)


class VersionError(Exception):
    pass


def pack_version(text):
    found = re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", text)
    if not found:
        raise VersionError(f"{text!r} is not MAJOR.MINOR.PATCH")
    parts = [int(part) for part in found.groups()]
    if any(part > limit for part, limit in zip(parts, PART_LIMITS)):
        raise VersionError(f"{text} does not fit a title version: the limits are 63.63.15")
    return parts[0] << 10 | parts[1] << 4 | parts[2]


def version_places(data):
    """Return the offsets of the ticket's and the title metadata's version."""
    if len(data) < HEADER_BYTES or int.from_bytes(data[0:4], "little") != HEADER_BYTES:
        raise VersionError("not a CIA: its header is not the 0x2020 byte one")

    def align(count):
        return (count + 63) & ~63

    def body(at, name):
        kind = int.from_bytes(data[at:at + 4], "big") - SIGNATURE_FIRST
        if not 0 <= kind < len(SIGNATURE_SIZES):
            raise VersionError(f"the CIA's {name} has an unknown signature type")
        return at + SIGNATURE_SIZES[kind]

    certificates, ticket_bytes = (int.from_bytes(data[at:at + 4], "little") for at in (8, 12))
    ticket = align(HEADER_BYTES) + align(certificates)
    metadata = ticket + align(ticket_bytes)
    places = body(ticket, "ticket") + TICKET_VERSION_AT, body(metadata, "title metadata") + TMD_VERSION_AT
    if len(data) < max(places) + 2:
        raise VersionError("the CIA ends before its title version")
    return places


def read_versions(data):
    return tuple(int.from_bytes(data[at:at + 2], "big") for at in version_places(data))


def write_version(path, version):
    with open(path, "r+b") as handle:
        for at in version_places(handle.read()):
            handle.seek(at)
            handle.write(version.to_bytes(2, "big"))
    with open(path, "rb") as handle:
        if read_versions(handle.read()) != (version, version):
            raise VersionError(f"{path} does not hold the version just written")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cia")
    parser.add_argument("version", help="MAJOR.MINOR.PATCH, at most 63.63.15")
    options = parser.parse_args(argv)
    try:
        write_version(options.cia, pack_version(options.version))
    except (OSError, VersionError) as error:
        print(f"cia-version: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
