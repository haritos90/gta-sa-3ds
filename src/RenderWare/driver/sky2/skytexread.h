#ifndef SKYTEXREAD_H
#define SKYTEXREAD_H

#include <rwcore.h>

/* #5949: the PlayStation 2's native textures (the Sky driver's, platform
   "PS2"), read from a player's own PS2 gta3.img in every renderer. The pixels
   are decoded from the GS layout the PS2 stores them in (its 8 and 4-bit
   palettised formats twiddled for a 32 or 16-bit upload, the 8-bit palette's
   CLUT order, alpha with 128 as opaque) into an ordinary 32-bit raster with its
   mip levels made by the renderer, so D3D9 and the ports' Vulkan, GL ES 2 and
   Metal each get it as their own texture. The ports of the PS2's own code are
   from gtasa-ps2-matching's driver/sky2 (basky.c, skyconv.c) */

#ifdef __cplusplus
extern "C" {
#endif

/* The Sky driver's device ID, which its texture dictionaries carry */
#define rwDEVICE_SKY2 6 /* real name unknown */

/* The largest raster read: the PS2's own are 512 at most, and the
   untwiddles' row buffers hold 1024 pixels */
#define SKYMAXRASTERSIZE 1024 /* real name unknown */

/* The native raster's header in the stream (basky.c's SkyNativeRasterHeader) */
typedef struct SkyNativeRasterHeader SkyNativeRasterHeader;
struct SkyNativeRasterHeader {
  RwInt32 width;
  RwInt32 height;
  RwInt32 depth;
  RwUInt16 rasterFormat; /* the raster's cType, then its cFormat */
  RwUInt16 version;
  RwUInt32 lsb; /* GS TEX0's low word */
  RwUInt32 msb; /* and its high word */
  RwUInt32 palOffset;
  RwUInt32 maxMipLevel; /* the last level, times 4 */
  RwUInt32 miptbp1Lsb;
  RwUInt32 miptbp1Msb;
  RwUInt32 miptbp2Lsb;
  RwUInt32 miptbp2Msb;
  RwUInt32 sysMemSize;    /* the pixels' bytes, the levels' GIF headers in */
  RwUInt32 sysMemPalSize; /* the palette's, its GIF header in */
  RwUInt32 nTexCacheSize;
  RwUInt32 mipmapKL;
};

/* Whether the next chunk of a memory stream is a native texture of the PS2's
   (a file stream can't be looked ahead in, and the PS2's files only come from
   its image, through memory streams) */
RwBool _rwSkyNativeTextureIsNext(RwStream *stream);

/* Reads a PS2 native texture, its rwID_TEXTURENATIVE chunk's header already
   read, into a 32-bit texture of the running renderer's */
RwBool _rwSkyNativeTextureRead(RwStream *stream, RwTexture **texture);

/* Decodes the top level of a PS2 native raster into RGBA bytes, width x height
   x 4 of them; the renderer-free part, for tests. FALSE for a raster it can't
   decode */
RwBool _rwSkyRasterDecodeRGBA(const SkyNativeRasterHeader *header,
                              const RwUInt8 *data, RwUInt32 size,
                              RwUInt8 *rgba);

#ifdef __cplusplus
}
#endif

#endif
