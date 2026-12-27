#ifndef GTASA_IM2D_PRIM_3DS_H
#define GTASA_IM2D_PRIM_3DS_H

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "rwplcore.h"

// Return true if the native Im2D path supports this primitive.
inline bool PortIm2DSupportedPrimitive(RwPrimitiveType type)
{
    return type == rwPRIMTYPETRILIST || type == rwPRIMTYPETRISTRIP || type == rwPRIMTYPETRIFAN ||
           type == rwPRIMTYPELINELIST || type == rwPRIMTYPEPOLYLINE || type == rwPRIMTYPEPOINTLIST;
}

// Lines and points expand into screen-space quads
inline bool PortIm2DIsExpandedPrimitive(RwPrimitiveType type)
{
    return type == rwPRIMTYPELINELIST || type == rwPRIMTYPEPOLYLINE || type == rwPRIMTYPEPOINTLIST;
}

inline RwInt32 PortIm2DPrimitiveCount(RwPrimitiveType type, RwInt32 count)
{
    if (count <= 0)
        return 0;
    switch (type) {
    case rwPRIMTYPELINELIST:
        return count / 2;
    case rwPRIMTYPEPOLYLINE:
        return count > 1 ? count - 1 : 0;
    case rwPRIMTYPEPOINTLIST:
        return count;
    default:
        return 0;
    }
}

inline RwInt32 PortIm2DTriangleCount(RwPrimitiveType type, RwInt32 count)
{
    if (count <= 0)
        return 0;
    switch (type) {
    case rwPRIMTYPETRILIST:
        return count / 3;
    case rwPRIMTYPETRISTRIP:
    case rwPRIMTYPETRIFAN:
        return count > 2 ? count - 2 : 0;
    case rwPRIMTYPELINELIST:
    case rwPRIMTYPEPOLYLINE:
    case rwPRIMTYPEPOINTLIST:
        return PortIm2DPrimitiveCount(type, count) * 2;
    default:
        return 0;
    }
}

// One screen pixel quad covering [x, x + px] x [y, y + py]
inline void PortIm2DExpandPoint(const RwIm2DVertex &point, float pixelX, float pixelY, RwIm2DVertex out[6])
{
    float px = pixelX > 0.0f ? pixelX : 1.0f;
    float py = pixelY > 0.0f ? pixelY : 1.0f;
    RwIm2DVertex v00 = point;
    RwIm2DVertex v10 = point;
    RwIm2DVertex v11 = point;
    RwIm2DVertex v01 = point;
    v10.x = point.x + px;
    v11.x = point.x + px;
    v11.y = point.y + py;
    v01.y = point.y + py;
    out[0] = v00;
    out[1] = v10;
    out[2] = v11;
    out[3] = v00;
    out[4] = v11;
    out[5] = v01;
}

// One-pixel screen-space quad along a -> b, endpoints included
inline void PortIm2DExpandLine(const RwIm2DVertex &a, const RwIm2DVertex &b, float pixelX, float pixelY,
                               RwIm2DVertex out[6])
{
    float px = pixelX > 0.0f ? pixelX : 1.0f;
    float py = pixelY > 0.0f ? pixelY : 1.0f;
    float dx = (b.x - a.x) / px;
    float dy = (b.y - a.y) / py;
    float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-8f) {
        PortIm2DExpandPoint(a, px, py, out);
        return;
    }
    float invLen = 1.0f / sqrtf(lenSq);
    float tx = dx * invLen;
    float ty = dy * invLen;
    float nx = -ty;
    float ny = tx;
    float ex = tx * 0.5f * px;
    float ey = ty * 0.5f * py;
    float ox = nx * 0.5f * px;
    float oy = ny * 0.5f * py;
    float ax = a.x + 0.5f * px - ex;
    float ay = a.y + 0.5f * py - ey;
    float bx = b.x + 0.5f * px + ex;
    float by = b.y + 0.5f * py + ey;
    RwIm2DVertex a0 = a;
    RwIm2DVertex a1 = a;
    RwIm2DVertex b0 = b;
    RwIm2DVertex b1 = b;
    a0.x = ax - ox;
    a0.y = ay - oy;
    a1.x = ax + ox;
    a1.y = ay + oy;
    b0.x = bx - ox;
    b0.y = by - oy;
    b1.x = bx + ox;
    b1.y = by + oy;
    out[0] = a0;
    out[1] = a1;
    out[2] = b1;
    out[3] = a0;
    out[4] = b1;
    out[5] = b0;
}

// Expand segment or point i into two triangle-list quads
inline bool PortIm2DExpandPrimitive(RwPrimitiveType type, const RwIm2DVertex *vertices, const RwImVertexIndex *indices,
                                    RwInt32 index, float pixelX, float pixelY, RwIm2DVertex out[6])
{
    if (!vertices || index < 0)
        return false;
    if (type == rwPRIMTYPEPOINTLIST) {
        RwInt32 source = indices ? (RwInt32)indices[index] : index;
        PortIm2DExpandPoint(vertices[source], pixelX, pixelY, out);
        return true;
    }
    if (type == rwPRIMTYPELINELIST) {
        RwInt32 s0 = indices ? (RwInt32)indices[index * 2] : index * 2;
        RwInt32 s1 = indices ? (RwInt32)indices[index * 2 + 1] : index * 2 + 1;
        PortIm2DExpandLine(vertices[s0], vertices[s1], pixelX, pixelY, out);
        return true;
    }
    if (type == rwPRIMTYPEPOLYLINE) {
        RwInt32 s0 = indices ? (RwInt32)indices[index] : index;
        RwInt32 s1 = indices ? (RwInt32)indices[index + 1] : index + 1;
        PortIm2DExpandLine(vertices[s0], vertices[s1], pixelX, pixelY, out);
        return true;
    }
    return false;
}

// Native 28-byte RwIm2DVertex buffer layout sent straight to im2d.v.pica:
// - attribute 0: float3 screen position at offset 0
// - 4-byte padding nibble (0xC) skips rhw at offset 12
// - attribute 1: ubyte4 BGRA color at offset 16 (shader swizzles .zyxw and scales by 1/255)
// - attribute 2: float2 texture coordinates at offset 20
const size_t PORT_IM2D_VERTEX_BYTES = 28u;
const int PORT_IM2D_BUFFER_COMPONENTS = 4;
const unsigned long long PORT_IM2D_BUFFER_PERMUTATION = 0x21C0ULL;

typedef char PortIm2DVertexSizeCheck[sizeof(RwIm2DVertex) == PORT_IM2D_VERTEX_BYTES ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetXCheck[offsetof(RwIm2DVertex, x) == 0 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetYCheck[offsetof(RwIm2DVertex, y) == 4 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetZCheck[offsetof(RwIm2DVertex, z) == 8 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetRhwCheck[offsetof(RwIm2DVertex, rhw) == 12 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetColorCheck[offsetof(RwIm2DVertex, emissiveColor) == 16 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetUCheck[offsetof(RwIm2DVertex, u) == 20 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DVertexOffsetVCheck[offsetof(RwIm2DVertex, v) == 24 ? 1 : -1] __attribute__((unused));
typedef char PortIm2DIndexSizeCheck[sizeof(RwImVertexIndex) == sizeof(RwUInt16) ? 1 : -1] __attribute__((unused));

// Fill triangle-list indices equivalent to an unindexed fan of up to maxVertices vertices.
inline void PortIm2DBuildFanIndices(RwUInt16 *out, RwInt32 maxVertices)
{
    if (!out || maxVertices < 3)
        return;
    const RwInt32 triangles = maxVertices - 2;
    for (RwInt32 t = 0; t < triangles; t++) {
        out[t * 3 + 0] = 0;
        out[t * 3 + 1] = (RwUInt16)(t + 1);
        out[t * 3 + 2] = (RwUInt16)(t + 2);
    }
}

// Fill triangle-list indices equivalent to an unindexed strip of up to maxVertices vertices.
inline void PortIm2DBuildStripIndices(RwUInt16 *out, RwInt32 maxVertices)
{
    if (!out || maxVertices < 3)
        return;
    const RwInt32 triangles = maxVertices - 2;
    for (RwInt32 t = 0; t < triangles; t++) {
        if ((t & 1) == 0) {
            out[t * 3 + 0] = (RwUInt16)t;
            out[t * 3 + 1] = (RwUInt16)(t + 1);
            out[t * 3 + 2] = (RwUInt16)(t + 2);
        } else {
            out[t * 3 + 0] = (RwUInt16)(t + 1);
            out[t * 3 + 1] = (RwUInt16)t;
            out[t * 3 + 2] = (RwUInt16)(t + 2);
        }
    }
}

#endif
