"""Conversion of RenderWare models from the PlayStation 2's native geometry to the PC's plain form.

The disc stores each mesh as a DMA chain whose VIF commands unpack batches of strip vertices.
The converter reads those batches, joins equal vertices and writes positions, texture coordinates,
colours, normals, bone weights, triangles and index strips as a PC model holds them.
"""

import math
import struct

STRUCT = 0x01
EXTENSION = 0x03
TEXTURE = 0x06
MATERIAL = 0x07
MATERIAL_LIST = 0x08
FRAME_LIST = 0x0E
GEOMETRY = 0x0F
CLUMP = 0x10
LIGHT = 0x12
ATOMIC = 0x14
GEOMETRY_LIST = 0x1A
RIGHT_TO_RENDER = 0x1F
SKY_MIPMAP = 0x110
SKIN = 0x116
MATERIAL_EFFECTS = 0x120
SKY_PIPELINE = 0x131
SKY_STRIP_FLAGS = 0x134
MESH_LIST = 0x50E
NATIVE_DATA = 0x510
PIPELINE_ID = 0x253F2F3
NIGHT_COLOURS = 0x253F2F9
COLLISION = 0x253F2FA

CONTAINERS = {EXTENSION, TEXTURE, MATERIAL, MATERIAL_LIST, FRAME_LIST, GEOMETRY, CLUMP, LIGHT, ATOMIC, GEOMETRY_LIST}
PLATFORM_PS2 = 4

FLAG_STRIP = 0x01
FLAG_POSITIONS = 0x02
FLAG_TEXTURED = 0x04
FLAG_PRELIT = 0x08
FLAG_NORMALS = 0x10
FLAG_NATIVE = 0x01000000

# Pipeline codes of the disc's atomics and the code of the PC's reflective pipeline
SKY_BUILDING_PIPES = (0x53F20080, 0x53F20082)
SKY_REFLECTIVE_PIPE = 0x53F20084
PC_REFLECTIVE_PIPE = 0x53F2009A

# Steps of a stored position in one metre, by the way the model is drawn
BUILDING_STEPS = 128
OBJECT_STEPS = 1024
TEXCOORD_STEPS = 4096

VIF_UNPACK_FORMATS = {
    0x4: ("f", 2),
    0x5: ("h", 2),
    0x8: ("f", 3),
    0xA: ("b", 3),
    0xC: ("f", 4),
    0xD: ("h", 4),
    0xE: ("B", 4),
}
SHORT4, BYTE4, BYTE3, FLOAT4 = 0xD, 0xE, 0xA, 0xC
COMPONENT_BYTES = {"f": 4, "h": 2, "b": 1, "B": 1}
VIF_SET_COUNT = 0x04
VIF_ROW, VIF_COLUMN = 0x30, 0x31
VIF_MASK = 0x20
VIF_PLAIN = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x13, 0x14, 0x15, 0x17}
SLOT_POSITION, SLOT_TEXCOORD, SLOT_COLOUR, SLOT_NORMAL, SLOT_WEIGHT = range(5)
SKIP_TRIANGLE = 0x8000


class ModelError(Exception):
    """The model does not have the structure this converter knows."""


class Chunk:
    """One RenderWare chunk: its bytes, or its children when it is a container."""

    def __init__(self, kind, version, data=b"", children=None):
        self.kind = kind
        self.version = version
        self.data = data
        self.children = children

    def child(self, kind):
        for chunk in self.children or ():
            if chunk.kind == kind:
                return chunk
        return None

    def all(self, kind):
        return [chunk for chunk in self.children or () if chunk.kind == kind]

    def pack(self):
        data = self.data if self.children is None else b"".join(chunk.pack() for chunk in self.children)
        return struct.pack("<III", self.kind, len(data), self.version) + data


def parse_chunks(data, offset, end, containers=CONTAINERS):
    """Return the chunks of data[offset:end]; padding after the last one ends the list."""
    chunks = []
    while offset + 12 <= end:
        kind, size, version = struct.unpack_from("<III", data, offset)
        if not kind and not size:
            break
        offset += 12
        if offset + size > end:
            raise ModelError(f"chunk {kind:#x} at {offset - 12:#x} is longer than its parent")
        if kind in containers:
            children = parse_chunks(data, offset, offset + size, containers)
            chunks.append(Chunk(kind, version, children=children))
        else:
            chunks.append(Chunk(kind, version, data[offset : offset + size]))
        offset += size
    return chunks


def parse_file(data, containers=CONTAINERS):
    """Return the chunks of an archive entry, whose padding may hold leftovers of other files."""
    version = data[8:12]
    end = 0
    while end + 12 <= len(data) and data[end + 8 : end + 12] == version:
        following = end + 12 + struct.unpack_from("<I", data, end + 4)[0]
        if following > len(data):
            break
        end = following
    return parse_chunks(data, 0, end, containers)


class Batch:
    """The vertices of one batch: a list of tuples for each attribute slot that it holds."""

    def __init__(self, count, slots):
        self.count = count
        self.slots = slots


def mesh_batches(data):
    """Return the batches of one native mesh, whose DMA chain starts at the first byte."""
    batches = []
    slots = {}
    last = None

    def commands(offset, end):
        nonlocal slots, last
        while offset + 4 <= end:
            word = struct.unpack_from("<I", data, offset)[0]
            offset += 4
            command = word >> 24 & 0x7F
            number = word >> 16 & 0xFF
            immediate = word & 0xFFFF
            if command >= 0x60:
                kind = command & 15
                if kind not in VIF_UNPACK_FORMATS:
                    raise ModelError(f"unknown vertex format {kind:#x}")
                letter, parts = VIF_UNPACK_FORMATS[kind]
                last = immediate & 15
                slots[last] = [kind, number or 256, offset]
                offset += ((number or 256) * parts * COMPONENT_BYTES[letter] + 3) & ~3
            elif command == VIF_SET_COUNT:
                batches.append(read_batch(data, immediate, slots))
                slots = {}
                last = None
            elif command == VIF_MASK:
                offset += 4
            elif command in (VIF_ROW, VIF_COLUMN):
                offset += 16
            elif command not in VIF_PLAIN:
                raise ModelError(f"unknown VIF command {command:#x}")

    position = 0
    while position + 16 <= len(data):
        tag, address = struct.unpack_from("<II", data, position)
        quads = tag & 0xFFFF
        kind = tag >> 28 & 7
        # The unpack command stands in the tag, its data elsewhere in the mesh
        commands(position + 8, position + 16)
        if kind == 3:
            if last is None:
                raise ModelError("data reference without an unpack command")
            slots[last][2] = address * 16
            position += 16
        elif kind in (1, 6, 7):
            commands(position + 16, position + 16 + quads * 16)
            position += 16 + quads * 16
            if kind != 1:
                break
        else:
            raise ModelError(f"unknown DMA tag {tag:#x}")
    return batches


def read_batch(data, count, slots):
    values = {}
    for slot, (kind, number, offset) in slots.items():
        letter, parts = VIF_UNPACK_FORMATS[kind]
        if number < count:
            raise ModelError(f"slot {slot} holds {number} of {count} vertices")
        size = parts * COMPONENT_BYTES[letter]
        if offset + count * size > len(data):
            raise ModelError("vertex data lies outside the mesh")
        values[slot] = kind, list(struct.iter_unpack(f"<{parts}{letter}", data[offset : offset + count * size]))
    if SLOT_POSITION not in values:
        raise ModelError("a batch has no positions")
    return Batch(count, values)


def native_meshes(chunk):
    """Return the data of each mesh of a native geometry chunk."""
    data = chunk.data
    if struct.unpack_from("<I", data, 12)[0] != PLATFORM_PS2:
        raise ModelError("the native geometry is not the PlayStation 2's")
    meshes = []
    offset = 16
    while offset + 8 <= len(data):
        size, _ = struct.unpack_from("<II", data, offset)
        offset += 8
        meshes.append(data[offset : offset + size])
        offset += size
    return meshes


def weights_and_bones(values):
    """Split the four values of a skinned vertex: the low bits of each weight hold its bone."""
    pairs = []
    for value in values:
        bits = struct.unpack("<I", struct.pack("<f", value))[0]
        weight = struct.unpack("<f", struct.pack("<I", bits & ~0x3FF))[0]
        bone = (bits & 0x3FF) // 4 - 1
        if weight > 0 and bone >= 0:
            pairs.append((weight, bone))
    total = sum(weight for weight, _ in pairs)
    if not total:
        return (0,) * 4, (1.0, 0.0, 0.0, 0.0)
    pairs += [(0.0, 0)] * (4 - len(pairs))
    return tuple(bone for _, bone in pairs), tuple(weight / total for weight, _ in pairs)


def signed_byte(value):
    return value - 256 if value > 127 else value


def unit_normal(values):
    x, y, z = values
    length = math.sqrt(x * x + y * y + z * z)
    return (x / length, y / length, z / length) if length else (0.0, 0.0, 0.0)


class Vertices:
    """The distinct vertices of a geometry in the order of their first use."""

    def __init__(self, flags, layers, night, skinned, steps):
        self.prelit = bool(flags & FLAG_PRELIT)
        self.normals = bool(flags & FLAG_NORMALS)
        self.layers = layers
        self.night = night
        self.skinned = skinned
        self.steps = steps
        self.index = {}
        self.table = []
        self.lacks_night = False
        self.lacks_normals = False

    def add_batch(self, batch):
        """Return the index of each vertex of a batch and whether its triangle is left out."""
        count = batch.count
        kind, positions = batch.slots[SLOT_POSITION]
        if kind == SHORT4:
            places = [(x, y, z) for x, y, z, _ in positions]
            skipped = [bool(w & SKIP_TRIANGLE) for _, _, _, w in positions]
        else:
            places = positions
            skipped = [False] * count
        nothing = [None] * count
        coordinates = colours = normals = weights = nothing
        if self.layers:
            coordinates = batch.slots.get(SLOT_TEXCOORD, (0, nothing))[1]
        third = batch.slots.get(SLOT_COLOUR)
        fourth = batch.slots.get(SLOT_NORMAL)
        weighted = batch.slots.get(SLOT_WEIGHT)
        if self.skinned and fourth and fourth[0] == FLOAT4:
            weighted, fourth = fourth, None
        if self.prelit:
            if not third:
                raise ModelError("a prelit geometry has no colours")
            colours = third[1]
            if self.night and third[0] != SHORT4:
                self.lacks_night = True
        if self.normals:
            source = fourth
            if not source and not self.prelit and third and third[0] == BYTE4:
                source = third
            if source and source[0] in (BYTE4, BYTE3):
                normals = [tuple(map(signed_byte, values[:3])) for values in source[1]]
            else:
                self.lacks_normals = True
        if self.skinned:
            if not weighted:
                raise ModelError("a skinned geometry has no weights")
            weights = weighted[1]
        indices = []
        index = self.index
        table = self.table
        for key in zip(places, coordinates, colours, normals, weights):
            number = index.get(key)
            if number is None:
                number = index[key] = len(table)
                table.append(key)
            indices.append(number)
        return indices, skipped

    def positions(self):
        if self.table and isinstance(self.table[0][0][0], int):
            steps = self.steps
            return [(x / steps, y / steps, z / steps) for (x, y, z), *_ in self.table]
        return [vertex[0] for vertex in self.table]

    def texcoords(self, layer):
        out = []
        for _, values, *_ in self.table:
            if values is None or len(values) < 2 * layer + 2:
                out.append((0.0, 0.0))
            elif isinstance(values[0], int):
                out.append((values[2 * layer] / TEXCOORD_STEPS, values[2 * layer + 1] / TEXCOORD_STEPS))
            else:
                out.append(values[2 * layer : 2 * layer + 2])
        return out

    def day_colours(self):
        return b"".join(bytes(value & 255 for value in vertex[2]) for vertex in self.table)

    def night_colours(self):
        return b"".join(bytes(value >> 8 & 255 for value in vertex[2]) for vertex in self.table)


class Strip:
    """One material's index strip, joined from the batches' strips."""

    def __init__(self):
        self.indices = []
        self.triangles = []

    def add(self, batch, skipped):
        """Append a batch; its triangle i ends at vertex i and turns with the parity of i."""
        first = 2
        while first < len(batch):
            if skipped[first]:
                first += 1
                continue
            last = first
            while last + 1 < len(batch) and not skipped[last + 1]:
                last += 1
            self._run(batch, first, last)
            first = last + 1

    def _run(self, batch, first, last):
        for end in range(first, last + 1):
            a, b, c = batch[end - 2 : end + 1]
            if a != b and b != c and a != c:
                self.triangles.append((a, b, c) if not end & 1 else (b, a, c))
        run = batch[first - 2 : last + 1]
        indices = self.indices
        odd = first & 1
        if indices[-2:] == run[:2] and len(indices) & 1 == odd:
            indices += run[2:]
            return
        if indices:
            # Repeated indices make empty triangles and keep the turning of the next run
            indices += (indices[-1], run[0])
        if len(indices) & 1 != odd:
            indices.append(run[0])
        indices += run


def pick_steps(pipeline, skinned):
    """Return the steps in a metre of a model's 16-bit positions."""
    return BUILDING_STEPS if pipeline in SKY_BUILDING_PIPES and not skinned else OBJECT_STEPS


class Report:
    """What the conversion of a model met, by name."""

    def __init__(self):
        self.counts = {}

    def add(self, name, number=1):
        self.counts[name] = self.counts.get(name, 0) + number


def convert_skin(chunk, vertices):
    data = chunk.data
    if struct.unpack_from("<I", data, 12)[0] != PLATFORM_PS2:
        raise ModelError("the skin is not the PlayStation 2's")
    bones, used, weights = data[16], data[17], data[18]
    used_list = data[20 : 20 + used]
    matrices = data[20 + used : 20 + used + bones * 64]
    if len(matrices) != bones * 64:
        raise ModelError("the skin has no complete set of matrices")
    indices = []
    values = []
    for vertex in vertices.table:
        bone, weight = weights_and_bones(vertex[4])
        if max(bone) >= bones:
            raise ModelError("a vertex names a bone that the skin does not have")
        indices.append(bytes(bone))
        values.append(struct.pack("<4f", *weight))
    # No bone splitting: limit, meshes and run lengths are zero
    head = struct.pack("<4B", bones, used, weights, 0)
    return head + used_list + b"".join(indices) + b"".join(values) + matrices + bytes(12)


def convert_geometry(geometry, pipeline, report):
    """Replace the native data of a geometry chunk by the PC's plain form."""
    head = geometry.child(STRUCT)
    flags, triangle_count, vertex_count, morphs = struct.unpack_from("<4I", head.data, 0)
    if not flags & FLAG_NATIVE:
        raise ModelError("the geometry is not native")
    if morphs != 1 or len(head.data) != 40:
        raise ModelError("the geometry has more than one shape")
    sphere = head.data[16:32]
    extension = geometry.child(EXTENSION)
    native = extension.child(NATIVE_DATA)
    mesh_list = extension.child(MESH_LIST)
    skin = extension.child(SKIN)
    night = extension.child(NIGHT_COLOURS)
    if not native or not mesh_list:
        raise ModelError("the geometry has no native data")
    layers = flags >> 16 & 0xFF
    vertices = Vertices(flags, layers, night is not None, skin is not None, pick_steps(pipeline, skin is not None))
    _, meshes, _ = struct.unpack_from("<3I", mesh_list.data, 0)
    materials = [struct.unpack_from("<II", mesh_list.data, 12 + 8 * mesh)[1] for mesh in range(meshes)]
    data = native_meshes(native)
    if len(data) != meshes:
        raise ModelError(f"{len(data)} native meshes for {meshes} in the list")
    strips = []
    for mesh in data:
        strip = Strip()
        for batch in mesh_batches(mesh):
            indices, skipped = vertices.add_batch(batch)
            strip.add(indices, skipped)
        strips.append(strip)
    count = len(vertices.table)
    if count > 0xFFFF:
        raise ModelError(f"{count} vertices do not fit 16-bit indices")

    out_flags = flags & ~FLAG_NATIVE
    if vertices.lacks_normals:
        out_flags &= ~FLAG_NORMALS
        report.add("geometries without the normals they announce")
    prelit = out_flags & FLAG_PRELIT
    normals = out_flags & FLAG_NORMALS
    triangles = [
        struct.pack("<4H", b, a, material, c)
        for strip, material in zip(strips, materials)
        for a, b, c in strip.triangles
    ]
    body = [struct.pack("<4I", out_flags, len(triangles), count, 1)]
    if prelit:
        body.append(vertices.day_colours())
    for layer in range(layers):
        body.append(b"".join(struct.pack("<2f", *pair) for pair in vertices.texcoords(layer)))
    body += triangles
    body.append(sphere + struct.pack("<2I", 1, 1 if normals else 0))
    body.append(b"".join(struct.pack("<3f", *place) for place in vertices.positions()))
    if normals:
        body.append(b"".join(struct.pack("<3f", *unit_normal(vertex[3])) for vertex in vertices.table))
    head.data = b"".join(body)

    strip_data = [struct.pack("<3I", 1, meshes, sum(len(strip.indices) for strip in strips))]
    for strip, material in zip(strips, materials):
        strip_data.append(struct.pack(f"<II{len(strip.indices)}I", len(strip.indices), material, *strip.indices))
    mesh_list.data = b"".join(strip_data)

    kept = []
    for chunk in extension.children:
        if chunk.kind in (NATIVE_DATA, SKY_STRIP_FLAGS):
            continue
        if chunk.kind == SKIN:
            chunk.data = convert_skin(chunk, vertices)
        elif chunk.kind == NIGHT_COLOURS:
            if not prelit or vertices.lacks_night:
                report.add("geometries without packed night colours")
                continue
            chunk.data = struct.pack("<I", 1) + vertices.night_colours()
        kept.append(chunk)
    extension.children = kept

    report.add("geometries")
    report.add("vertices", count)
    report.add("stated vertices", vertex_count)
    report.add("triangles", len(triangles))
    report.add("stated triangles", triangle_count)
    report.add("strip indices", sum(len(strip.indices) for strip in strips))
    if count > vertex_count:
        report.add("geometries with more vertices than stated")


def convert_materials(geometry):
    """Drop the disc's pipeline codes and texture filter values, which no PC plugin reads."""
    materials = geometry.child(MATERIAL_LIST)
    for material in materials.all(MATERIAL):
        extension = material.child(EXTENSION)
        if extension:
            extension.children = [chunk for chunk in extension.children if chunk.kind != RIGHT_TO_RENDER]
        for texture in material.all(TEXTURE):
            convert_texture_reference(texture)


def convert_texture_reference(texture):
    head = texture.child(STRUCT)
    head.data = head.data[:2] + bytes(2)
    extension = texture.child(EXTENSION)
    if extension:
        extension.children = [chunk for chunk in extension.children if chunk.kind != SKY_MIPMAP]


def atomic_pipeline(atomic):
    extension = atomic.child(EXTENSION)
    for chunk in extension.all(RIGHT_TO_RENDER) if extension else ():
        plugin, code = struct.unpack_from("<II", chunk.data, 0)
        if plugin == SKY_PIPELINE:
            return code
    return 0


def convert_atomic(atomic, skinned, reflective):
    extension = atomic.child(EXTENSION)
    children = [chunk for chunk in extension.children if chunk.kind != RIGHT_TO_RENDER]
    version = atomic.version
    effects = extension.child(MATERIAL_EFFECTS)
    if skinned:
        children.insert(0, Chunk(RIGHT_TO_RENDER, version, struct.pack("<II", SKIN, 1)))
    elif effects:
        children.insert(0, Chunk(RIGHT_TO_RENDER, version, struct.pack("<II", MATERIAL_EFFECTS, 0)))
    if reflective:
        children.append(Chunk(PIPELINE_ID, version, struct.pack("<I", PC_REFLECTIVE_PIPE)))
    extension.children = children


def clump_geometries(clump):
    geometries = clump.child(GEOMETRY_LIST)
    return geometries.all(GEOMETRY) if geometries else []


def convert_model(data, report):
    """Return the PC form of a model file whose geometry is native."""
    chunks = parse_file(data)
    clumps = [chunk for chunk in chunks if chunk.kind == CLUMP]
    if not clumps:
        raise ModelError("the file holds no model")
    for clump in clumps:
        geometries = clump_geometries(clump)
        pipelines = {}
        skinned = {}
        for number, geometry in enumerate(geometries):
            skinned[number] = geometry.child(EXTENSION).child(SKIN) is not None
        for atomic in clump.all(ATOMIC):
            number = struct.unpack_from("<4I", atomic.child(STRUCT).data, 0)[1]
            pipelines[number] = atomic_pipeline(atomic)
        vehicle = any(chunk.kind == COLLISION for chunk in (clump.child(EXTENSION) or clump).children)
        for number, geometry in enumerate(geometries):
            convert_geometry(geometry, pipelines.get(number, 0), report)
            convert_materials(geometry)
        for atomic in clump.all(ATOMIC):
            number = struct.unpack_from("<4I", atomic.child(STRUCT).data, 0)[1]
            # The PC marks reflective map models; models with a collision of their own are vehicles
            reflective = not vehicle and pipelines[number] == SKY_REFLECTIVE_PIPE
            convert_atomic(atomic, skinned[number], reflective)
            if reflective:
                report.add("reflective map atomics")
    report.add("models converted")
    return b"".join(chunk.pack() for chunk in chunks)
