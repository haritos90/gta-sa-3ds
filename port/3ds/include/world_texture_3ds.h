#ifndef GTASA_3DS_WORLD_TEXTURE_H
#define GTASA_3DS_WORLD_TEXTURE_H

#include <stddef.h>
#include <stdint.h>

// World textures are those of the map's models: buildings, roads, plants, props and interiors.
// Longest side in texels that a world texture keeps in memory:
// - the levels above it show only close up, and they fill most of the texture pool
const unsigned PORT_WORLD_TEXTURE_SIDE = 128u;
// The same for a texture with a side of 512 or more:
// - 256 would keep the grain of roads close up, and fill the texture pool sooner
const unsigned PORT_WORLD_TEXTURE_LARGE_SIDE = 128u;

// Largest levels that a world texture leaves out:
// - levels counts the stored ones, and the last of them always stays
// - no side goes below 8 texels, the smallest texture side of the GPU
inline unsigned PortWorldTextureSkip(unsigned width, unsigned height, unsigned levels,
                                     unsigned largeSide = PORT_WORLD_TEXTURE_LARGE_SIDE)
{
    const unsigned side = width >= 512u || height >= 512u ? largeSide : PORT_WORLD_TEXTURE_SIDE;
    unsigned skip = 0u;
    while (((width >> skip) > side || (height >> skip) > side) && skip + 1u < levels &&
           (width >> (skip + 1u)) >= 8u && (height >> (skip + 1u)) >= 8u)
        skip++;
    return skip;
}

// Bytes of a dictionary of the texture cache without the levels that world textures leave out:
// - a dictionary that does not read to its end counts whole from there on
size_t PortWorldDictionaryBytes(const void *data, size_t bytes);

// Which texture dictionaries hold world textures:
// - each model adds its dictionary, and the ones which that dictionary builds on
// - a dictionary that also serves another kind of model keeps its full size
template <int COUNT> struct PortWorldDictionaries {
    uint8_t users[COUNT];

    void Add(int dictionary, bool worldModel)
    {
        if (dictionary >= 0 && dictionary < COUNT)
            users[dictionary] |= worldModel ? 1u : 2u;
    }
    bool Holds(int dictionary) const { return dictionary >= 0 && dictionary < COUNT && users[dictionary] == 1u; }
    int Count() const
    {
        int count = 0;
        for (int i = 0; i < COUNT; i++)
            count += Holds(i);
        return count;
    }
};

#endif
