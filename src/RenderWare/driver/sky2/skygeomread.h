#ifndef SKYGEOMREAD_H
#define SKYGEOMREAD_H

#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

/* #5949: the PlayStation 2's native geometry (the Sky driver's PS2All
   instanced meshes, platform 4), read from a player's own PS2 gta3.img. Each
   mesh's DMA chain of VIF unpacks (the game's material pipelines' clusters) is
   decoded into an ordinary RpGeometry: positions, texture coordinates, prelit
   and night colours, normals, skin weights, and triangles from the batches'
   strips. The renderers then instance it as any other, so D3D9 and the ports'
   Vulkan, GL ES 2 and Metal each get their own vertex data. The formats are
   gtasa-ps2-matching's: RenderWare's world/pipe/p2/sky2/native.c (the stream),
   the game's Pipes (each material pipeline's clusters and their fixed point)
   and the skin plugin's packed weights (rpskinapi.c). */

#ifdef __cplusplus
extern "C" {
#endif

/* the PS2's PDS plugin, whose rights name a pipeline (a material's or an
   atomic's) */
#define rwID_PDSPLUGIN 0x131 /* RenderWare's name */

/* the PS2 platform's ID in a native data chunk */
#define rwPLATFORM_SKY2 4 /* real name unknown */

/* Registers the material extension that keeps the PS2 material pipeline each
   material's rights name */
RwBool _rpSkyMaterialPipePluginAttach(void);

/* the PS2 material pipeline a material was streamed with (0 for none) */
RwUInt32 _rpSkyMaterialGetPipeId(const RpMaterial *material);

/* Whether the next chunk of a memory stream is a PS2 geometry's native data */
RwBool _rpSkyGeometryNativeIsNext(RwStream *stream);

/* Reads a PS2 geometry's native data (the stream at its struct) into the
   geometry, which is no longer native after it */
RpGeometry *_rpSkyGeometryNativeRead(RwStream *stream, RpGeometry *geometry);

/* What the geometry's later plugins take from its native data, once: the night
   colours (the day/night building pipeline's packed second colour), and the
   skin's weights and bone indices (RwMatrixWeights and four indices a byte
   each, per vertex). Each array is the caller's to free with RwFree; NULL for
   none, or for another geometry than the last one read */
RwRGBA *_rpSkyGeometryTakeNightColours(const RpGeometry *geometry);
RwBool _rpSkyGeometryTakeSkinWeights(const RpGeometry *geometry,
                                     RwMatrixWeights **weights,
                                     RwUInt32 **indices);

/* The end of a geometry's stream read: what its plugins didn't take is freed
   (RpGeometryStreamRead calls it for every geometry) */
void _rpSkyGeometryReadDone(const RpGeometry *geometry);

/* Whether the geometry was read from the PS2's native data (its night colour
   and skin chunks are the PS2's then); only while the geometry is being read */
RwBool _rpSkyGeometryIsDecoded(const RpGeometry *geometry);

#ifdef __cplusplus
}
#endif

#endif
