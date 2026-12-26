"""Conversion of RenderWare texture dictionaries from the PlayStation 2's form to the PC's.

The disc stores 4-bit and 8-bit pictures as uploads of wider pixels, so their indices lie in
the graphics memory's block order. The converter puts them back into rows and keeps the palette,
or expands the picture to 32-bit pixels for dictionaries that the game reads itself.
"""

import struct
from operator import itemgetter

from models import EXTENSION, STRUCT, Chunk, parse_chunks, parse_file

DICTIONARY = 0x16
NATIVE_TEXTURE = 0x15
PLATFORM_PS2 = b"PS2\0"
PLATFORM_D3D9 = 9
DEVICE_D3D9 = 2

RASTER_HAS_HEADERS = 0x20000
RASTER_MIPMAP = 0x8000
RASTER_PALETTE_8 = 0x2000
RASTER_PALETTE_4 = 0x4000
RASTER_8888 = 0x0500
RASTER_888 = 0x0600
D3D_A8R8G8B8 = 21
D3D_X8R8G8B8 = 22
RASTER_TYPE_TEXTURE = 4
FLAG_ALPHA = 1

# A GIF tag, three register writes and the image tag stand before each uploaded picture
UPLOAD_HEADER = 80
REGISTER_TRANSFER_SIZE = 0x52
OPAQUE = 128


class TextureError(Exception):
    """The dictionary does not have the structure this converter knows."""


class Texture:
    """A decoded picture: palette and indices for each level, or 32-bit pixels without a palette."""

    def __init__(self, name, mask, filtering, width, height, depth, palette, levels):
        self.name = name
        self.mask = mask
        self.filtering = filtering
        self.width = width
        self.height = height
        self.depth = depth
        self.palette = palette
        self.levels = levels

    def has_alpha(self):
        if self.palette is None:
            return any(value < 255 for value in self.levels[0][3::4])
        return any(self.palette[4 * index + 3] < 255 for index in set(self.levels[0]))


_orders = {}


def block_order(width, height):
    """Return for each pixel of a row-ordered picture its place in the uploaded data."""
    if (width, height) not in _orders:
        inside = (0, 16, 2, 18, 17, 1, 19, 3)
        row_shift = (0, 1, -1, 0)
        places = [0] * (width * height)
        for y in range(height):
            odd = y & 1
            for x in range(width):
                column = x // 4
                shift = (4 if not column & 1 else -4) if y // 4 & 1 else 0
                target = (y + row_shift[y % 4]) * width + x + shift
                places[target] = inside[column % 4 + 4 * odd] + x * 4 % 16 + x // 16 * 32 + (y - odd) * width
        _orders[width, height] = itemgetter(*places)
    return _orders[width, height]


_nibbles = [bytes((value & 15, value >> 4)) for value in range(256)]


def split_nibbles(data):
    return b"".join([_nibbles[value] for value in data])


def convert_alpha(colours):
    """Scale alpha from the disc's 0 to 128 to 0 to 255."""
    out = bytearray(colours)
    out[3::4] = bytes(min(255, (value * 255 + 64) // OPAQUE) for value in out[3::4])
    return bytes(out)


def read_palette(data, depth):
    if depth == 4:
        return convert_alpha(data[:64])
    # The 256 colours are uploaded as a 16 x 16 picture whose middle columns are exchanged
    order = [index & ~0x18 | (index & 8) << 1 | (index & 16) >> 1 for index in range(256)]
    return convert_alpha(b"".join(data[4 * index : 4 * index + 4] for index in order))


def read_upload(data, offset):
    """Return the transfer size in pixels, the picture's bytes and the end of one upload."""
    registers = struct.unpack_from("<QQQQQQ", data, offset + 16)
    if registers[3] != REGISTER_TRANSFER_SIZE:
        raise TextureError("a picture has no transfer size")
    size = registers[2]
    quads = struct.unpack_from("<I", data, offset + 64)[0] & 0x7FFF
    start = offset + UPLOAD_HEADER
    end = start + quads * 16
    if end > len(data):
        raise TextureError("a picture is longer than its texture")
    return size & 0xFFF, size >> 32 & 0xFFF, data[start:end], end


def read_level(pixels, across, down, width, height, depth):
    """Return one level's indices or 32-bit pixels in rows."""
    if depth == 32:
        if len(pixels) < width * height * 4:
            raise TextureError("a 32-bit picture is too short")
        return convert_alpha(pixels[: width * height * 4])
    # An index picture is uploaded at half its width and height, and small ones are padded
    full_width, full_height = 2 * across, 2 * down
    indices = split_nibbles(pixels) if depth == 4 else pixels
    if len(indices) != full_width * full_height or full_width < width or full_height < height:
        raise TextureError(f"{len(pixels)} bytes do not hold {width} x {height} pixels of {depth} bits")
    rows = bytes(block_order(full_width, full_height)(indices))
    if full_width == width:
        return rows[: width * height]
    return b"".join(rows[y * full_width : y * full_width + width] for y in range(height))


def text(data):
    return data.split(b"\0")[0]


def read_texture(native):
    parts = [chunk for chunk in native.children if chunk.kind != EXTENSION]
    if len(parts) != 4 or parts[0].data[:4] != PLATFORM_PS2:
        raise TextureError("the texture is not the PlayStation 2's")
    filtering = struct.unpack_from("<I", parts[0].data, 4)[0]
    body = parts[3]
    head, pixels = body.children
    width, height, depth, raster = struct.unpack_from("<4I", head.data, 0)
    texel_bytes, palette_bytes = struct.unpack_from("<2I", head.data, 48)
    data = pixels.data
    if depth not in (4, 8, 32) or not raster & RASTER_HAS_HEADERS or len(data) != texel_bytes + palette_bytes:
        raise TextureError(f"unknown picture form: {depth} bits, raster {raster:#x}")
    levels = []
    offset = 0
    while offset < texel_bytes:
        across, down, upload, offset = read_upload(data, offset)
        level = len(levels)
        levels.append(read_level(upload, across, down, max(1, width >> level), max(1, height >> level), depth))
    if len(levels) > 1 and not raster & RASTER_MIPMAP:
        raise TextureError("a picture without levels holds several")
    palette = read_palette(data[texel_bytes + UPLOAD_HEADER :], depth) if depth <= 8 else None
    return Texture(text(parts[1].data), text(parts[2].data), filtering, width, height, depth, palette, levels)


def read_dictionary(data):
    """Return the textures of a dictionary of the disc."""
    chunks = parse_file(data, {DICTIONARY, NATIVE_TEXTURE})
    if not chunks or chunks[0].kind != DICTIONARY:
        raise TextureError("the file holds no texture dictionary")
    dictionary = chunks[0]
    textures = []
    for native in dictionary.all(NATIVE_TEXTURE):
        # The last structure holds the header and the pixels as structures of its own
        body = [chunk for chunk in native.children if chunk.kind == STRUCT][-1]
        body.children = parse_chunks(body.data, 0, len(body.data), set())
        textures.append(read_texture(native))
    return textures


def true_colours(texture):
    """Return the largest level as rows of blue, green, red and alpha."""
    if texture.palette is None:
        colours = texture.levels[0]
        out = bytearray(colours)
        out[0::4], out[2::4] = colours[2::4], colours[0::4]
        return bytes(out)
    palette = texture.palette
    table = [
        bytes((palette[i + 2], palette[i + 1], palette[i], palette[i + 3])) for i in range(0, len(palette), 4)
    ]
    return b"".join([table[index] for index in texture.levels[0]])


def pack_nibbles(indices):
    return bytes(low | high << 4 for low, high in zip(indices[0::2], indices[1::2]))


def write_texture(texture, plain, version):
    alpha = texture.has_alpha()
    raster = RASTER_8888 if alpha else RASTER_888
    d3d_format = D3D_A8R8G8B8 if alpha else D3D_X8R8G8B8
    if plain or texture.palette is None:
        depth, palette, levels = 32, b"", [true_colours(texture)]
        if not plain:
            levels = [true_colours(Texture(b"", b"", 0, 0, 0, 32, None, [level])) for level in texture.levels]
    elif texture.depth == 4:
        # The cache converter reads 32 palette entries before a 4-bit picture
        depth, raster = 4, raster | RASTER_PALETTE_4
        palette = texture.palette.ljust(128, b"\0")
        levels = [pack_nibbles(level) for level in texture.levels]
    else:
        depth, palette, levels = 8, texture.palette, texture.levels
        raster |= RASTER_PALETTE_8
    if len(levels) > 1:
        raster |= RASTER_MIPMAP
    head = struct.pack(
        "<II32s32sIIHHBBBB",
        PLATFORM_D3D9,
        texture.filtering,
        texture.name[:31],
        texture.mask[:31],
        raster,
        d3d_format,
        texture.width,
        texture.height,
        depth,
        len(levels),
        RASTER_TYPE_TEXTURE,
        FLAG_ALPHA if alpha else 0,
    )
    body = head + palette + b"".join(struct.pack("<I", len(level)) + level for level in levels)
    return Chunk(NATIVE_TEXTURE, version, children=[Chunk(STRUCT, version, body), Chunk(EXTENSION, version)])


def convert_dictionary(data, report, plain=False):
    """Return the PC form of a dictionary; plain gives 32-bit pixels without a palette."""
    textures = read_dictionary(data)
    version = struct.unpack_from("<I", data, 8)[0]
    children = [Chunk(STRUCT, version, struct.pack("<HH", len(textures), DEVICE_D3D9))]
    for texture in textures:
        children.append(write_texture(texture, plain, version))
        report.add("textures")
        report.add(f"textures of {texture.depth} bits")
        if texture.has_alpha():
            report.add("textures with alpha")
        if len(texture.levels) > 1:
            report.add("textures with levels of their own")
    children.append(Chunk(EXTENSION, version))
    report.add("dictionaries converted")
    return Chunk(DICTIONARY, version, children=children).pack()
