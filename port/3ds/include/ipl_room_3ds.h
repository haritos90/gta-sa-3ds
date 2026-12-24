#ifndef GTASA_3DS_IPL_ROOM_H
#define GTASA_3DS_IPL_ROOM_H

#include <math.h>

// Pools that the objects of a streamed map section take slots from.
enum PortIplPool
{
    PORT_IPL_BUILDINGS,
    PORT_IPL_DUMMIES,
    PORT_IPL_SINGLE_NODES,
    PORT_IPL_DOUBLE_NODES,
    PORT_IPL_MATRICES,
    PORT_IPL_POOLS
};

// Slots a section leaves free, because people, cars and objects take them at any time.
const int PORT_IPL_SPARE[PORT_IPL_POOLS] = {100, 0, 1000, 300, 150};

// World sectors as the entity lists have them, in metres.
const float PORT_IPL_WORLD_HALF = 3000.0f;
const float PORT_IPL_SECTOR = 50.0f;
// Allowance in metres, far above any rounding of an object's bounds.
const float PORT_IPL_REACH_SLACK = 0.1f;

// Slots that all objects of one map section take together.
struct PortIplNeed {
    unsigned short count[PORT_IPL_POOLS];
};

inline int PortIplSectorsAlong(float centre, float reach)
{
    float low = centre - reach - PORT_IPL_REACH_SLACK + PORT_IPL_WORLD_HALF;
    float high = centre + reach + PORT_IPL_REACH_SLACK + PORT_IPL_WORLD_HALF;
    const float last = 2.0f * PORT_IPL_WORLD_HALF - 1.0f;
    low = low < 0.0f ? 0.0f : low > last ? last : low;
    high = high < 0.0f ? 0.0f : high > last ? last : high;
    return (int)floorf(high / PORT_IPL_SECTOR) - (int)floorf(low / PORT_IPL_SECTOR) + 1;
}

// Counts one object by the middle of its bounds and their half width along each axis.
inline void PortIplNeedAdd(PortIplNeed *need, bool dummy, bool matrix, float x, float y, float reachX, float reachY)
{
    const int sectors = PortIplSectorsAlong(x, reachX) * PortIplSectorsAlong(y, reachY);
    need->count[dummy ? PORT_IPL_DUMMIES : PORT_IPL_BUILDINGS]++;
    need->count[dummy ? PORT_IPL_DOUBLE_NODES : PORT_IPL_SINGLE_NODES] += (unsigned short)sectors;
    if (matrix)
        need->count[PORT_IPL_MATRICES]++;
}

// Whether a pool has count free slots:
// - new objects take the lowest free slot, so the search starts at the end
template <class Pool>
inline bool PortIplPoolHasFree(Pool &pool, int count)
{
    for (int i = pool.GetSize() - 1; i >= 0 && count > 0; i--)
        if (pool.GetIsFree(i))
            count--;
    return count <= 0;
}

// The first pool without room for a section and the spare slots, or -1:
// - room.Has(pool, count) tells whether a pool has count slots free
template <class Room>
inline int PortIplShortPool(const PortIplNeed &need, Room &room)
{
    for (int pool = 0; pool < PORT_IPL_POOLS; pool++)
        if (need.count[pool] && !room.Has(pool, need.count[pool] + PORT_IPL_SPARE[pool]))
            return pool;
    return -1;
}

#endif
