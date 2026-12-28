#ifndef GTASA_3DS_TEXCACHE_READER_H
#define GTASA_3DS_TEXCACHE_READER_H

#include <stddef.h>
#include <stdint.h>

struct RwRaster;
struct RwStream;
struct RwTexture;

// Reads one native texture after its 88-byte head
// - returns -1 when the head is not a cache texture
// - otherwise 1 on success, 0 on failure
int PortTexCacheReadTexture(RwStream *stream, unsigned int length, const void *head, unsigned int headBytes,
                            RwTexture **texture);

// Logs the cache totals under a stage name
// Periodic: batched; otherwise written at once
void PortTexCacheReport(const char *stage, bool periodic);

// Remove a destroyed substituted raster from the refill queue in O(1).
void PortTexCacheForgetSubstituted(RwRaster *raster, int32_t slot);
// Record memory pressure so refill waits through its cooldown window.
void PortTexCacheNotePressure();
// Count a degraded texture that cannot be refilled from an IMG dictionary.
void PortTexCacheNoteUnrefillable();
// Stop any active refill read and clear queued entries at shutdown.
void PortTexCacheShutdown();
// Whether a texture to decode belongs in the cache, or there is no cache:
// - such a texture gives up detail to save memory
bool PortTexCacheMissed(RwStream *stream, const char *texture);
// Largest levels that a texture of this stream leaves out, 0 unless it is a world texture.
unsigned PortTexCacheWorldSkip(RwStream *stream, unsigned width, unsigned height, unsigned levels);

// Renderer side, in render_textures_3ds.cpp
// - storage is NULL when even the smallest cached mip could not allocate
// - dropOut is nonzero when a smaller cached mip loaded in place of level 0
RwRaster *Port3dsCreateEtcRaster(const char *name, int width, int height, int storedLevels, int desiredLevels,
                                 bool declaredAlpha, bool storedAlpha, void **storage, size_t *bytes,
                                 uint32_t *skipBytes, uint8_t *dropOut);
void Port3dsEtcRasterLoaded(RwRaster *raster);
bool Port3dsRefillEtcRaster(RwRaster *raster, int width, int height, int levels, bool alpha, bool etc1a4,
                            const void *payload, size_t payloadBytes);
void PortRenderSetRasterRefillSlot(RwRaster *raster, int32_t slot);
uint32_t PortRenderSubstitutedNow();
void PortRenderRefuseEtcForMs(uint32_t durationMs);
void PortRenderSetRefuseEtcAfterWarpMs(uint32_t durationMs);
void PortRenderNotifyWarp();
bool PortRenderRefusingEtc();

#endif
