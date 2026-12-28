// not PC's: the RenderWare gtasamf's UI draws with (GtasamfUi.h). RwIm2DVertex
// is PC's RwD3D9Vertex on every target (RWMBR uses it too), and a locked 8888
// raster is D3D9's A8R8G8B8 (B, G, R, A in memory) everywhere: RWMBR converts
// on unlock
#include "GtasamfUi.h"

#include "../Renderer/sprite2d.h"
#include <rwcore.h>

static void *GtasamfRasterCreate(int width, int height, int depth, int flags) {
  return RwRasterCreate(width, height, depth, flags);
}

static unsigned char *GtasamfRasterLock(void *raster, int level, int flags) {
  return RwRasterLock((RwRaster *)raster, (RwUInt8)level, flags);
}

static void GtasamfRasterUnlock(void *raster) {
  RwRasterUnlock((RwRaster *)raster);
}

static void GtasamfRasterDestroy(void *raster) {
  RwRasterDestroy((RwRaster *)raster);
}

static int GtasamfRasterStride(void *raster) {
  return RwRasterGetStride((RwRaster *)raster);
}

static int GtasamfRenderStateSet(int state, void *value) {
  return RwRenderStateSet((RwRenderState)state, value);
}

static int GtasamfRenderStateGet(int state, void *value) {
  return RwRenderStateGet((RwRenderState)state, value);
}

static int GtasamfIm2DRenderIndexed(int prim, void *verts, int nverts,
                                    unsigned short *indices, int nindices) {
  return RwIm2DRenderIndexedPrimitive(
      (RwPrimitiveType)prim, (RwIm2DVertex *)verts, nverts, indices, nindices);
}

static float GtasamfNearScreenZ(void) { return CSprite2d::NearScreenZ; }

static float GtasamfRecipNearZ(void) { return CSprite2d::RecipNearClip; }

static void GtasamfWriteVertex(void *dst, float x, float y, float z, float rhw,
                               gtasamf_u32 argb, float u, float v) {
  RwIm2DVertex *vert = (RwIm2DVertex *)dst;
  RwIm2DVertexSetScreenX(vert, x);
  RwIm2DVertexSetScreenY(vert, y);
  RwIm2DVertexSetScreenZ(vert, z);
  RwIm2DVertexSetRecipCameraZ(vert, rhw);
  vert->emissiveColor = argb; // D3D9's colour: 0xAARRGGBB
  vert->u = u;
  vert->v = v;
}

const gtasamf_embed_rw *GtasamfRwTable() {
  static gtasamf_embed_rw table = {
      sizeof(gtasamf_embed_rw),
      GtasamfRasterCreate,
      GtasamfRasterLock,
      GtasamfRasterUnlock,
      GtasamfRasterDestroy,
      GtasamfRasterStride,
      GtasamfRenderStateSet,
      GtasamfRenderStateGet,
      GtasamfIm2DRenderIndexed,
      GtasamfNearScreenZ,
      GtasamfRecipNearZ,
      sizeof(RwIm2DVertex),
      GtasamfWriteVertex,
      rwRASTERFORMAT8888,
      0, // B, G, R, A
  };
  return &table;
}
