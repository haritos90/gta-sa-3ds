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

struct PortIm2DBufferVertex {
    RwUInt32 position[4];
    RwUInt32 color[4];
    RwUInt32 texCoord[2];
};

// Quantize float32 bits to PICA200 float24 precision so buffered and immediate draws match:
// - exponents outside f24 range map to signed zero or infinity like f32tof24
inline RwUInt32 PortIm2DF24Bits(RwUInt32 bits)
{
    const RwUInt32 exponent = (bits >> 23) & 0xff;
    if (exponent - 64u < 127u)
        return bits & 0xffffff80u;
    return exponent < 64u ? bits & 0x80000000u : (bits & 0x80000000u) | 0x7f800000u;
}

// Zero for an rhw that is subnormal or infinite in f24
inline RwUInt32 PortIm2DRhwBits(RwUInt32 bits)
{
    return ((bits >> 23) & 0xff) - 64u < 127u ? bits & 0xffffff80u : 0u;
}

// CHANNELS holds the f24 bits of 0/255 to 255/255.
// The words stay in integer registers, as moves from the float unit stall this processor.
inline void PortIm2DWriteVertex(PortIm2DBufferVertex *out, const RwIm2DVertex &input, const RwUInt32 *channels)
{
    RwUInt32 in[7];
    memcpy(in, &input, sizeof(in));
    const RwUInt32 color = in[4];
    out->position[0] = PortIm2DF24Bits(in[0]);
    out->position[1] = PortIm2DF24Bits(in[1]);
    out->position[2] = PortIm2DF24Bits(in[2]);
    out->position[3] = PortIm2DRhwBits(in[3]);
    out->color[0] = channels[(color >> 16) & 0xff];
    out->color[1] = channels[(color >> 8) & 0xff];
    out->color[2] = channels[color & 0xff];
    out->color[3] = channels[color >> 24];
    out->texCoord[0] = PortIm2DF24Bits(in[5]);
    out->texCoord[1] = PortIm2DF24Bits(in[6]);
}

#endif
