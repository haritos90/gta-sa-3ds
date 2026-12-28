#pragma once

#include <rwcore.h>

/* functions (defined in d3d92drend.c) that other files use, not in the SDK's
 * headers */
void _rwD3D9Im2DRenderClose(void);
RwBool _rwD3D9Im2DRenderOpen(void);
RwBool _rwD3D9Im2DRenderLine(RwIm2DVertex *verts, RwInt32 numVerts,
                             RwInt32 vert1, RwInt32 vert2);
RwBool _rwD3D9Im2DRenderTriangle(RwIm2DVertex *verts, RwInt32 numVerts,
                                 RwInt32 vert1, RwInt32 vert2, RwInt32 vert3);
RwBool _rwD3D9Im2DRenderPrimitive(RwPrimitiveType primType, RwIm2DVertex *verts,
                                  RwInt32 numVerts);
RwBool _rwD3D9Im2DRenderIndexedPrimitive(RwPrimitiveType primType,
                                         RwIm2DVertex *verts, RwInt32 numVerts,
                                         RwImVertexIndex *indices,
                                         RwInt32 numIndices);
