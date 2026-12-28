#ifndef GTASA_3DS_COLL_SELECT_H
#define GTASA_3DS_COLL_SELECT_H

#include <stddef.h>

// Short lists of the triangles a moving bound sphere can touch in one collision model:
// - a list is taken for a wider sphere, in the order of the full scan
// - it serves every sphere that lies inside the wider one
// - each use runs the full scan's own tests on the listed triangles
// - a triangle left out fails those tests for every sphere served

// Entries are kept in pairs, 64 of them, splitting hot tags from triangle pools.
const int PORT_COLL_SELECT_SETS = 32;
const int PORT_COLL_SELECT_WAYS = 2;
const int PORT_COLL_SELECT_TRIANGLES = 32;
const int PORT_COLL_SELECT_SECTIONS = 8;
// Models with fewer triangles are always scanned.
const int PORT_COLL_SELECT_MIN_TRIANGLES = 24;
// Widening of the sphere in metres.
const float PORT_COLL_SELECT_MARGIN = 1.0f;
const float PORT_COLL_SELECT_SMALL_RADIUS = 1.2f;
const float PORT_COLL_SELECT_SMALL_MARGIN = 0.5f;
// More widening for the scan alone, far above the rounding of its tests.
const float PORT_COLL_SELECT_SLACK = 0.02f;
// Radii in metres past which the full scan is used.
const float PORT_COLL_SELECT_MAX_RADIUS = 64.0f;
// Uses that make taking the next list at once worth its scan.
const int PORT_COLL_SELECT_WORTH = 2;

enum PortCollSelectUse {
    // Run the full scan
    PORT_COLL_SELECT_SCAN,
    // Take a new list, then use it
    PORT_COLL_SELECT_FILL,
    // Use the list
    PORT_COLL_SELECT_REUSE
};

enum PortCollSelectState {
    // Only the place is known, from one full scan
    PORT_COLL_SELECT_SEEN,
    PORT_COLL_SELECT_LISTED,
    // More triangles or sections than fit
    PORT_COLL_SELECT_FULL
};

struct PortCollSelectTag {
    // The mover is a hint for the search and proves nothing.
    const void *mover;
    const void *model;
    const void *planes;
    float x, y, z;
    // Radius of the wider sphere
    float reach;
    unsigned char state;
    unsigned char uses;
    unsigned char sections;
    unsigned char triangles;
};

struct PortCollSelectPool {
    unsigned short section[PORT_COLL_SELECT_SECTIONS];
    // End of each section's triangles in the list
    unsigned char end[PORT_COLL_SELECT_SECTIONS];
    unsigned short triangle[PORT_COLL_SELECT_TRIANGLES];
};

struct PortCollSelectTable {
    PortCollSelectTag tags[PORT_COLL_SELECT_SETS][PORT_COLL_SELECT_WAYS];
    PortCollSelectPool pools[PORT_COLL_SELECT_SETS][PORT_COLL_SELECT_WAYS];
    // The way used last in each pair
    unsigned char recent[PORT_COLL_SELECT_SETS];
};

#if defined(PLATFORM_3DS) && !defined(PLATFORM_LINUX)
typedef char PortCollSelectTagSizeCheck[sizeof(PortCollSelectTag) <= 40 ? 1 : -1];
typedef char PortCollSelectTableSizeCheck[sizeof(PortCollSelectTable) <= 8192 ? 1 : -1];
#endif

inline float PortCollSelectMargin(float radius)
{
    return (radius <= PORT_COLL_SELECT_SMALL_RADIUS) ? PORT_COLL_SELECT_SMALL_MARGIN : PORT_COLL_SELECT_MARGIN;
}

inline int PortCollSelectSet(const void *mover, const void *model)
{
    unsigned hash = (unsigned)((size_t)mover >> 4) * 2654435761u;
    hash = (hash ^ (unsigned)((size_t)model >> 4)) * 2654435761u;
    return (int)(hash >> 16) & (PORT_COLL_SELECT_SETS - 1);
}

inline bool PortCollSelectHolds(const PortCollSelectTag &tag, float x, float y, float z, float radius)
{
    const float spare = tag.reach - radius;
    const float dx = x - tag.x, dy = y - tag.y, dz = z - tag.z;
    // A value that is not a number fails here.
    return radius >= 0.0f && spare >= 0.0f && dx * dx + dy * dy + dz * dz <= spare * spare;
}

// Finds what to do for a sphere, and the tag and pool to do it with.
inline PortCollSelectUse PortCollSelectFind(PortCollSelectTable *table, const void *mover, const void *model,
                                            const void *planes, float x, float y, float z, float radius,
                                            PortCollSelectTag **foundTag, PortCollSelectPool **foundPool)
{
    *foundTag = NULL;
    *foundPool = NULL;
    if (!(radius >= 0.0f && radius <= PORT_COLL_SELECT_MAX_RADIUS))
        return PORT_COLL_SELECT_SCAN;
    const int set = PortCollSelectSet(mover, model);
    int matchedWay = -1;
    for (int way = 0; way < PORT_COLL_SELECT_WAYS && matchedWay < 0; way++) {
        PortCollSelectTag *kept = &table->tags[set][way];
        if (kept->mover == mover && kept->model == model && kept->planes == planes) {
            matchedWay = way;
            table->recent[set] = (unsigned char)way;
        }
    }
    PortCollSelectTag *tag = NULL;
    PortCollSelectPool *pool = NULL;
    bool fill = false;
    if (matchedWay < 0) {
        const int way = table->recent[set] ? 0 : 1;
        table->recent[set] = (unsigned char)way;
        tag = &table->tags[set][way];
        pool = &table->pools[set][way];
    } else {
        tag = &table->tags[set][matchedWay];
        pool = &table->pools[set][matchedWay];
        if (PortCollSelectHolds(*tag, x, y, z, radius)) {
            *foundTag = tag;
            *foundPool = pool;
            if (tag->state == PORT_COLL_SELECT_FULL)
                return PORT_COLL_SELECT_SCAN;
            if (tag->state == PORT_COLL_SELECT_LISTED) {
                if (tag->uses < 255)
                    tag->uses++;
                return PORT_COLL_SELECT_REUSE;
            }
            fill = true;
        } else {
            fill = tag->state == PORT_COLL_SELECT_LISTED && tag->uses >= PORT_COLL_SELECT_WORTH;
        }
    }
    *foundTag = tag;
    *foundPool = pool;
    tag->mover = mover;
    tag->model = model;
    tag->planes = planes;
    tag->x = x;
    tag->y = y;
    tag->z = z;
    tag->reach = radius + PortCollSelectMargin(radius);
    tag->state = fill ? PORT_COLL_SELECT_LISTED : PORT_COLL_SELECT_SEEN;
    tag->uses = 0;
    tag->sections = 0;
    tag->triangles = 0;
    return fill ? PORT_COLL_SELECT_FILL : PORT_COLL_SELECT_SCAN;
}

// Adds a triangle of the scan; false when the list cannot hold it, which ends the list.
inline bool PortCollSelectAdd(PortCollSelectTag *tag, PortCollSelectPool *pool, int section, int triangle)
{
    const bool open = tag->sections && pool->section[tag->sections - 1] == section;
    if (tag->triangles >= PORT_COLL_SELECT_TRIANGLES || triangle > 0xffff || section > 0xffff ||
        (!open && tag->sections >= PORT_COLL_SELECT_SECTIONS)) {
        tag->state = PORT_COLL_SELECT_FULL;
        return false;
    }
    if (!open)
        pool->section[tag->sections++] = (unsigned short)section;
    pool->triangle[tag->triangles++] = (unsigned short)triangle;
    pool->end[tag->sections - 1] = tag->triangles;
    return true;
}

// Drops the lists of a model whose triangles or planes change or go.
inline void PortCollSelectForget(PortCollSelectTable *table, const void *model)
{
    for (int set = 0; set < PORT_COLL_SELECT_SETS; set++)
        for (int way = 0; way < PORT_COLL_SELECT_WAYS; way++)
            if (table->tags[set][way].model == model)
                table->tags[set][way].model = NULL;
}

#ifdef GTASA_3DS_COLL_SELECT
void PortCollSelectModelChanged(const void *model);
void PortCollSelectModelPlanesAdded(const void *model);
#define PORT_COLL_SELECT_CHANGED(model) PortCollSelectModelChanged(model)
#define PORT_COLL_SELECT_PLANES_ADDED(model) PortCollSelectModelPlanesAdded(model)
#else
#define PORT_COLL_SELECT_CHANGED(model)
#define PORT_COLL_SELECT_PLANES_ADDED(model)
#endif

#ifdef GTASA_3DS_COLL_SELECT_CHECK
// Check builds run both selections every time, use the full one and count where they differ.
void PortCollSelectCheckCount(PortCollSelectUse use, int scanned, int looked, int picked, bool differ);
// Logs the counts since the start of the run.
void PortCollSelectCheckWrite(const char *label);
#endif

#endif
