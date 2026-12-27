#include "world_texture_3ds.h"

#include "texcache.h"

namespace {

const size_t CHUNK_HEADER_BYTES = 12;

bool ReadChunk(const uint8_t *data, size_t bytes, size_t offset, uint32_t *type, size_t *body, size_t *end)
{
    if (bytes < CHUNK_HEADER_BYTES || offset > bytes - CHUNK_HEADER_BYTES)
        return false;
    *type = TexCache::Read32(data + offset);
    *body = offset + CHUNK_HEADER_BYTES;
    const uint32_t length = TexCache::Read32(data + offset + 4);
    if (length > bytes - *body)
        return false;
    *end = *body + length;
    return true;
}

}  // namespace

size_t PortWorldDictionaryBytes(const void *dictionary, size_t bytes)
{
    const uint8_t *data = (const uint8_t *)dictionary;
    uint32_t type;
    size_t offset, end, body, next;
    if (!ReadChunk(data, bytes, 0, &type, &offset, &end) || type != TexCache::RW_TEXDICTIONARY)
        return bytes;
    size_t leftOut = 0;
    for (; ReadChunk(data, end, offset, &type, &body, &next); offset = next) {
        if (type != TexCache::RW_TEXTURENATIVE)
            continue;
        size_t head, headEnd;
        TexCache::NativeHeader header;
        if (!ReadChunk(data, next, body, &type, &head, &headEnd) ||
            TexCache::ReadNativeHeader(data + head, headEnd - head, &header) != TexCache::OK)
            break;
        leftOut += TexCache::LevelOffset(TexCache::Level0Bytes(header.gpuFormat, header.width, header.height),
                                         PortWorldTextureSkip(header.width, header.height, header.levels));
    }
    return bytes - leftOut;
}
