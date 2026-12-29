#ifndef GTASA_3DS_TEXCACHE_GENERATE_3DS_H
#define GTASA_3DS_TEXCACHE_GENERATE_3DS_H

#include <stdint.h>

// Return the active texture cache file path on SD:
// - user/textures.cache under the texcache-test switch
const char *PortTexCachePath();

// Source texture asset set detected for cache-builder progress copy.
enum PortTexCacheDataSet {
    PORT_TEXCACHE_DATASET_UNKNOWN = 0,
    PORT_TEXCACHE_DATASET_PC = 1,
    PORT_TEXCACHE_DATASET_PS2 = 2,
};

// Return the localization key for the cache-builder subtitle text.
const char *PortTexCacheSubtitleKey(PortTexCacheDataSet dataSet, bool resuming);

// Return the data set detected during the most recent cache run.
PortTexCacheDataSet PortTexCacheDetectedDataSet();

// Two-phase cache planning before and after RenderWare initialization.
enum PortTexCachePlanResult {
    PORT_TEXCACHE_DONE = 0,
    PORT_TEXCACHE_NEEDS_UI = 1,
};

// Fast read-only plan/open before RW init
PortTexCachePlanResult PortTexCachePlan();

// Return the usable bytes of a cache whose copy stopped early, else 0:
// - known once PortTexCachePlan has run
uint64_t PortTexCacheCopiedBytes();

// Runs conversion or modal notice after rsCAMERASIZE
// - false: exit requested meanwhile, the game must end
bool PortTexCacheRun();

#endif
