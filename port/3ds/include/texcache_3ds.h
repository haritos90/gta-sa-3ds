#ifndef GTASA_3DS_TEXCACHE_H
#define GTASA_3DS_TEXCACHE_H

#include <stddef.h>

struct RwStream;

// Stream converted native ETC1 textures from the texture cache:
// - open registers the cache as a streaming image
// - remap points an IMG dictionary at the cache
// - loose dictionaries open through the cache
void PortTexCacheOpen();
bool PortTexCacheRemap(const char *imagePath, const char *stem, unsigned int posn, unsigned int size, int *image,
                       unsigned int *nativePosn, unsigned int *nativeSize);
void PortTexCacheDirectoriesLoaded();
// Find the dictionaries of world textures, once every model has its dictionary.
void PortTexCacheFindWorldDictionaries();
// Texture pool room that a dictionary needs, given what was read for it.
size_t PortTexCachePoolDemand(int txd, int image, const void *data, unsigned int bytes);
// Keep the archive place of a remapped dictionary for a cache entry that fails.
void PortTexCacheNoteArchive(int txd, int image, unsigned int posn, unsigned int size);
bool PortTexCacheIsImage(int image);
// Check what was read for a dictionary; true for one from an archive.
bool PortTexCacheDictionaryWhole(int txd, const void *data, unsigned int bytes);
// Give up a dictionary's cache entry for this session:
// - returns its archive place, or false when it has no entry
bool PortTexCacheLeaveEntry(int txd, int *image, unsigned int *posn, unsigned int *size);
// Open an archive at a dictionary's sector, or return NULL.
RwStream *PortTexCacheOpenArchive(const char *archive, unsigned int posn);
RwStream *PortTexCacheOpenTxd(const char *path);
// Suspend cache opens while conversion runs after RenderWare initialization.
void PortTexCacheSetSuspended(bool suspended);

#endif
