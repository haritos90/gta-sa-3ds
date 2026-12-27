#include "texcache.h"
#include "world_texture_3ds.h"

#include <stdio.h>
#include <string.h>

#include <vector>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// Levels that the cache stores, down to 8 texels
static unsigned StoredLevels(unsigned width, unsigned height)
{
    unsigned levels = 1;
    while ((width >> levels) >= TexCache::MIN_SIZE && (height >> levels) >= TexCache::MIN_SIZE)
        levels++;
    return levels;
}

// Whether a stored texture starts at the given size
static bool Keeps(unsigned width, unsigned height, unsigned largeSide, unsigned keptWidth, unsigned keptHeight)
{
    const unsigned skip = PortWorldTextureSkip(width, height, StoredLevels(width, height), largeSide);
    return (width >> skip) == keptWidth && (height >> skip) == keptHeight;
}

static void CheckKeptSizes()
{
    // Each side of 512 or more keeps 128 or 256, and the other textures are the same for both.
    for (unsigned large = 128; large <= 256; large *= 2) {
        CHECK(Keeps(8, 8, large, 8, 8));
        CHECK(Keeps(64, 64, large, 64, 64));
        CHECK(Keeps(128, 128, large, 128, 128));
        CHECK(Keeps(128, 16, large, 128, 16));
        CHECK(Keeps(256, 256, large, 128, 128));
        CHECK(Keeps(256, 128, large, 128, 64));
        CHECK(Keeps(64, 256, large, 32, 128));
        CHECK(Keeps(512, 512, large, large, large));
        CHECK(Keeps(512, 256, large, large, large / 2));
        CHECK(Keeps(128, 512, large, large / 4, large));
        CHECK(Keeps(1024, 1024, large, large, large));
    }

    // A narrow texture stops where its short side has 8 texels.
    CHECK(Keeps(16, 512, 128, 8, 256));
    CHECK(Keeps(8, 512, 128, 8, 512));

    // A texture without smaller levels, as an archive can hold one, stays whole.
    CHECK(PortWorldTextureSkip(256, 256, 1) == 0);
    CHECK(PortWorldTextureSkip(512, 512, 2) == 1);

    CHECK(PORT_WORLD_TEXTURE_SIDE == 128 && PORT_WORLD_TEXTURE_LARGE_SIDE == 128);
}

static void AddChunk(std::vector<uint8_t> *data, uint32_t type, const std::vector<uint8_t> &body)
{
    uint8_t head[12];
    TexCache::Write32(head, type);
    TexCache::Write32(head + 4, (uint32_t)body.size());
    TexCache::Write32(head + 8, 0);
    data->insert(data->end(), head, head + 12);
    data->insert(data->end(), body.begin(), body.end());
}

static void AddTexture(std::vector<uint8_t> *data, unsigned size)
{
    TexCache::NativeHeader header;
    memset(&header, 0, sizeof(header));
    strcpy(header.name, "wall");
    header.width = header.height = header.sourceWidth = header.sourceHeight = (uint16_t)size;
    header.gpuFormat = TexCache::GPU_FORMAT_ETC1;
    header.levels = header.sourceLevels = (uint8_t)StoredLevels(size, size);
    header.payloadBytes =
        TexCache::ChainBytes(TexCache::Level0Bytes(TexCache::GPU_FORMAT_ETC1, size, size), header.levels);
    std::vector<uint8_t> body(TexCache::NATIVE_HEADER_BYTES + header.payloadBytes), native;
    TexCache::WriteNativeHeader(header, &body[0]);
    AddChunk(&native, TexCache::RW_STRUCT, body);
    AddChunk(&native, TexCache::RW_EXTENSION, std::vector<uint8_t>());
    AddChunk(data, TexCache::RW_TEXTURENATIVE, native);
}

static void CheckDictionaryRoom()
{
    std::vector<uint8_t> body, count(4), data;
    count[0] = 3;
    AddChunk(&body, TexCache::RW_STRUCT, count);
    AddTexture(&body, 64);
    AddTexture(&body, 256);
    AddTexture(&body, 512);
    AddChunk(&body, TexCache::RW_EXTENSION, std::vector<uint8_t>());
    AddChunk(&data, TexCache::RW_TEXDICTIONARY, body);
    CHECK(TexCache::CheckDictionary(&data[0], data.size()) == TexCache::OK);
    // Streaming reads whole sectors.
    data.resize((data.size() + 2047) / 2048 * 2048);

    // The 256 texture leaves out one level, the 512 one two.
    CHECK(PortWorldDictionaryBytes(&data[0], data.size()) == data.size() - 32768 - (131072 + 32768));
    // Damaged data counts whole.
    CHECK(PortWorldDictionaryBytes(&data[0], 20) == 20);
    std::vector<uint8_t> blank(4096);
    CHECK(PortWorldDictionaryBytes(&blank[0], blank.size()) == blank.size());
}

static void CheckExemptDictionaries()
{
    static PortWorldDictionaries<8> dictionaries;
    enum { HOUSE, SHARED_WALLS, PERSON, CAR, CAR_WITH_PROP, RADAR_TILE };
    dictionaries.Add(HOUSE, true);
    dictionaries.Add(HOUSE, true);
    // A dictionary that the house's builds on
    dictionaries.Add(SHARED_WALLS, true);
    // People, vehicles, weapons and cutscene objects add theirs as well.
    dictionaries.Add(PERSON, false);
    dictionaries.Add(CAR, false);
    dictionaries.Add(CAR_WITH_PROP, true);
    dictionaries.Add(CAR_WITH_PROP, false);
    CHECK(dictionaries.Holds(HOUSE) && dictionaries.Holds(SHARED_WALLS));
    CHECK(!dictionaries.Holds(PERSON) && !dictionaries.Holds(CAR) && !dictionaries.Holds(CAR_WITH_PROP));
    // No model names the radar tiles, the player's clothes and the people of the story.
    CHECK(!dictionaries.Holds(RADAR_TILE));
    CHECK(dictionaries.Count() == 2);

    // Models without a dictionary
    dictionaries.Add(-1, true);
    dictionaries.Add(8, true);
    CHECK(!dictionaries.Holds(-1) && !dictionaries.Holds(8) && dictionaries.Count() == 2);
}

int main()
{
    CheckKeptSizes();
    CheckDictionaryRoom();
    CheckExemptDictionaries();
    if (failures)
        fprintf(stderr, "%d failures\n", failures);
    return failures ? 1 : 0;
}
