#include "skytexread.h"

#include <stdlib.h>
#include <string.h>

/* #5949: the PS2's native textures in every renderer (skytexread.h). */

/* The native texture's first struct: the platform, then the filter and
   addressing modes (basky.c's SkyNativeTextureReadHeader) */
typedef struct SkyNativeTextureHeader SkyNativeTextureHeader;
struct SkyNativeTextureHeader {
  RwUInt32 platform; /* "PS2" and its terminator */
  RwUInt32 filterAddressing;
};

/* skyNativeTexturePlatform: "PS2" read as a little-endian word */
#define SKYNATIVETEXTUREPLATFORM 0x00325350 /* real name unknown */

/* The stream's chunk header: type, length, library version */
#define SKYCHUNKHEADERSIZE 12 /* real name unknown */

RwBool _rwSkyNativeTextureIsNext(RwStream *stream) {
  const RwUInt8 *next;
  RwUInt32 type, platform;

  if (stream->type != rwSTREAMMEMORY ||
      stream->Type.memory.nSize < SKYCHUNKHEADERSIZE + 4 ||
      stream->Type.memory.position >
          stream->Type.memory.nSize - (SKYCHUNKHEADERSIZE + 4))
    return FALSE;

  next = stream->Type.memory.memBlock + stream->Type.memory.position;
  memcpy(&type, next, sizeof(type));
  memcpy(&platform, next + SKYCHUNKHEADERSIZE, sizeof(platform));

  return type == rwID_STRUCT && platform == SKYNATIVETEXTUREPLATFORM;
}

/* A raster's pixel format for its texels: 888 where every one is opaque, so
   the renderer doesn't take it as translucent (the D3D9 driver's alpha flag,
   which sorts what's drawn), else 8888 */
static RwBool SkyHasAlpha(const RwUInt8 *rgba, RwInt32 count) {
  RwInt32 i;

  for (i = 0; i < count; i++) {
    if (rgba[i * 4 + 3] != 255)
      return TRUE;
  }

  return FALSE;
}

static RwBool SkyReadStringChunk(RwChar *dst, RwUInt32 cap, RwStream *stream) {
  RwChunkHeaderInfo chunk;

  if (cap == 0)
    return FALSE;
  dst[0] = '\0';

  while (RwStreamReadChunkHeaderInfo(stream, &chunk)) {
    const RwBool valid = (chunk.version >= rwLIBRARYBASEVERSION) &&
                         (chunk.version <= rwLIBRARYCURRENTVERSION);

    if (!valid)
      return FALSE;

    if (stream->type == rwSTREAMMEMORY &&
        (stream->Type.memory.position > stream->Type.memory.nSize ||
         chunk.length >
             stream->Type.memory.nSize - stream->Type.memory.position))
      return FALSE;

    if (chunk.type == rwID_STRING) {
      RwUInt32 toCopy = (chunk.length < cap - 1) ? chunk.length : (cap - 1);

      if (toCopy && RwStreamRead(stream, dst, toCopy) != toCopy)
        return FALSE;
      dst[toCopy] = '\0';
      dst[cap - 1] = '\0';
      if (chunk.length > toCopy && !RwStreamSkip(stream, chunk.length - toCopy))
        return FALSE;
      return TRUE;
    }

    if (chunk.type == rwID_UNICODESTRING) {
      RwUInt16 buf[64];
      RwUInt32 remaining = chunk.length;
      RwUInt32 out = 0;

      while (remaining > 0) {
        RwUInt32 bytes = (remaining > (RwUInt32)sizeof(buf))
                             ? (RwUInt32)sizeof(buf)
                             : remaining;
        RwUInt32 chars, i;

        if (RwStreamRead(stream, buf, bytes) != bytes)
          return FALSE;
        remaining -= bytes;
        chars = bytes >> 1;
        for (i = 0; i < chars; i++) {
          if (out < cap - 1)
            dst[out++] = (RwChar)buf[i];
        }
      }
      dst[out] = '\0';
      dst[cap - 1] = '\0';
      return TRUE;
    }

    if (!RwStreamSkip(stream, chunk.length))
      return FALSE;
  }

  return FALSE;
}

RwBool _rwSkyNativeTextureRead(RwStream *stream, RwTexture **texture) {
  SkyNativeTextureHeader nativeTexture;
  SkyNativeRasterHeader header;
  RwChar name[rwTEXTUREBASENAMELENGTH * 4];
  RwChar mask[rwTEXTUREBASENAMELENGTH * 4];
  RwUInt32 length, version;
  RwUInt8 *data;
  RwImage *image;
  RwRaster *raster;
  RwInt32 filter, u, v;
  RwBool alpha;

  *texture = NULL;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &length, &version) ||
      length != sizeof(nativeTexture) ||
      RwStreamRead(stream, &nativeTexture, sizeof(nativeTexture)) !=
          sizeof(nativeTexture) ||
      nativeTexture.platform != SKYNATIVETEXTUREPLATFORM)
    return FALSE;

  if (!SkyReadStringChunk(name, sizeof(name), stream) ||
      !SkyReadStringChunk(mask, sizeof(mask), stream))
    return FALSE;

  /* the raster: its header's struct, then its pixels' */
  if (!RwStreamFindChunk(stream, rwID_STRUCT, NULL, NULL) ||
      !RwStreamFindChunk(stream, rwID_STRUCT, &length, &version))
    return FALSE;
  memset(&header, 0, sizeof(header));
  if (stream->type == rwSTREAMMEMORY &&
      (stream->Type.memory.position > stream->Type.memory.nSize ||
       length > stream->Type.memory.nSize - stream->Type.memory.position))
    return FALSE;
  if (length > sizeof(header)) {
    if (RwStreamRead(stream, &header, sizeof(header)) != sizeof(header) ||
        !RwStreamSkip(stream, length - sizeof(header)))
      return FALSE;
  } else if (RwStreamRead(stream, &header, length) != length) {
    return FALSE;
  }
  if (header.version != 2 || header.width <= 0 || header.height <= 0 ||
      header.width > SKYMAXRASTERSIZE || header.height > SKYMAXRASTERSIZE)
    return FALSE;
  if (!RwStreamFindChunk(stream, rwID_STRUCT, &length, &version))
    return FALSE;
  if (stream->type == rwSTREAMMEMORY &&
      (stream->Type.memory.position > stream->Type.memory.nSize ||
       length > stream->Type.memory.nSize - stream->Type.memory.position))
    return FALSE;

  data = (RwUInt8 *)malloc(length ? length : 1);
  if (data == NULL)
    return FALSE;
  if (RwStreamRead(stream, data, length) != length) {
    free(data);
    return FALSE;
  }

  image = RwImageCreate(header.width, header.height, 32);
  if (image == NULL || !RwImageAllocatePixels(image)) {
    if (image)
      RwImageDestroy(image);
    free(data);
    return FALSE;
  }

  if (!_rwSkyRasterDecodeRGBA(&header, data, length, image->cpPixels)) {
    RwImageDestroy(image);
    free(data);
    return FALSE;
  }
  free(data);

  /* the renderer makes the mip levels from the top one (#5949: built when
     read; the PS2's own textures mostly have none) */
  alpha = SkyHasAlpha(image->cpPixels, header.width * header.height);
  raster = RwRasterCreate(header.width, header.height, 32,
                          rwRASTERTYPETEXTURE |
                              (alpha ? rwRASTERFORMAT8888 : rwRASTERFORMAT888) |
                              rwRASTERFORMATMIPMAP | rwRASTERFORMATAUTOMIPMAP);
  if (raster == NULL) {
    RwImageDestroy(image);
    return FALSE;
  }
  if (!RwRasterSetFromImage(raster, image)) {
    RwRasterDestroy(raster);
    RwImageDestroy(image);
    return FALSE;
  }
  RwImageDestroy(image);

  *texture = RwTextureCreate(raster);
  if (*texture == NULL) {
    RwRasterDestroy(raster);
    return FALSE;
  }

  RwTextureSetName(*texture, name);
  RwTextureSetMaskName(*texture, mask);

  /* the filter as the PS2's, with the mip levels it now has sampled */
  filter = (RwInt32)(nativeTexture.filterAddressing & rwTEXTUREFILTERMODEMASK);
  if (filter == rwFILTERLINEAR || filter == rwFILTERLINEARMIPNEAREST)
    filter = rwFILTERLINEARMIPLINEAR;
  else if (filter == rwFILTERNEAREST)
    filter = rwFILTERMIPNEAREST;
  RwTextureSetFilterMode(*texture, (RwTextureFilterMode)filter);
  u = (RwInt32)((nativeTexture.filterAddressing >> 8) & 0xF);
  v = (RwInt32)((nativeTexture.filterAddressing >> 12) & 0xF);
  if (v == 0)
    v = u;
  RwTextureSetAddressingU(*texture, (RwTextureAddressMode)u);
  RwTextureSetAddressingV(*texture, (RwTextureAddressMode)v);

  return TRUE;
}
