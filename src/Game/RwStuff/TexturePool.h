// PC only: the D3D9 texture and index buffer pools (TexturePool.cpp).
// libGTASA's TexturePool.cpp has no code, and Android has no header for it;
// these are the functions the other units call.
#pragma once

#include <rwcore.h>

// real names unknown: named from what they do (PC only, the Direct3D resource
// pools) (was sub_730830, sub_730900, sub_730a00, dummy_730AC0, sub_7305e0 and
// sub_730740)
void D3DPoolsInitialise();
void D3DPoolsShutdown();
void D3DPoolsClear();
void D3DPoolsSetEnabled(RwInt32 enabled);
void D3DPoolsReleaseTextures(RwInt32 count);
void D3DPoolsReleaseIndexBuffers(RwInt32 count);

// The pools' own create and destroy functions, which the game's copies of
// RenderWare's D3D9 driver (d3d9raster.c, d3d9texdic.c) call in place of
// Direct3D's. They take Direct3D's types, so they're here only for a reader of
// d3d9.h, as rwcore.h has its D3D9 part
#ifdef _D3D9_H_
#ifdef __cplusplus
extern "C" {
#endif
HRESULT gtaD3D9CreateTexture(RwInt32 width, RwInt32 height, RwInt32 levels,
                             D3DFORMAT format, IDirect3DTexture9 **texture);
HRESULT gtaD3D9IndexBufferCreate(RwUInt32 numIndices, D3DFORMAT format,
                                 IDirect3DIndexBuffer9 **indexBuffer);
void gtaD3D9TextureDestroy(IDirect3DTexture9 *pTexture);
void gtaD3D9IndexBufferDestroy(IDirect3DIndexBuffer9 *pBuffer);
#ifdef __cplusplus
}
#endif
#endif
