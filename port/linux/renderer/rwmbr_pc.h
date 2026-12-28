// RWMBR's driver on PC's RenderWare 3.6 (docs/linux-port.md#renderer): the one
// header the copied RWMBR units see in place of RWMBR's own core headers
// (src/*.h, src/plcore/*.h, os/mbr/ostypes.h), each of which is a one-line shim
// to this. PC's core is RenderWare 3.6's C (src/RenderWare), with the SDK's
// public headers (d3d9's, as the rest of the port), which declare it with C
// linkage for RWMBR's C++; this adds what RWMBR's core has that PC's doesn't.
#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include <stddef.h>
#include <string.h>

#include "OSWrapper/arch64define.h"

// RWMBR's platform ids for its ES 2 texture formats, after PC's rwID_PCD3D9
// (RWMBR's batype.h)
#define rwID_ES2_DXT ((RwPlatformID)(rwID_PCD3D9 + 1))
#define rwID_ES2_PVR ((RwPlatformID)(rwID_PCD3D9 + 2))
#define rwID_ES2_ATC ((RwPlatformID)(rwID_PCD3D9 + 3))
#define rwID_ES2_UNC ((RwPlatformID)(rwID_PCD3D9 + 4))

// RWMBR's raster private flags past PC's (RWMBR's baraster.h: 16 to 1024, in a
// 16-bit privateFlags), and its rwRASTERSKIPRENDER (1, where PC's driver keeps
// rwRASTERPIXELLOCKEDREAD). PC's raster has an 8-bit privateFlags whose 0x20 is
// rwRASTERPIXELLOCKEDRAW, and PC's game sets none of these: they're 0 here, so
// the driver's tests of them are false and its sets do nothing
#define rwRASTERFORCEZOFF 0
#define rwRASTERCAMERANORMALS 0
#define rwRASTERDETAILTEXTURE 0
#define rwRASTERENHANCEDDETAIL 0
#define rwRASTERDECALZ 0
#define rwRASTERNOALPHATEST 0
#define rwRASTERSKIPRENDER 0
// ... except rwRASTERMAINTAINCPU, a raster that keeps its pixels in memory
// after it's unlocked: D3D9's managed textures can be locked for reading at any
// time (the runtime keeps a copy), and PC's game reads its textures so (the
// clothes builder blends CJ's skin from the player's TXDs). It takes 0x40, a
// bit PC's 8-bit privateFlags doesn't use (0x01 gamma corrected, 0x02-0x20 the
// locks), and every texture raster has it (_rwOpenGLRasterCreate, #4450)
#define rwRASTERMAINTAINCPU 0x40

// RenderWare's error macro (RWMBR's baerr.h, the SDK's rpdbgerr.h without its
// debug message)
#define RWERROR(ecode)                                                         \
  do {                                                                         \
    RwError _rwErrorCode;                                                      \
    _rwErrorCode.pluginID = 0;                                                 \
    _rwErrorCode.errorCode = _rwerror ecode;                                   \
    RwErrorSet(&_rwErrorCode);                                                 \
  } while (0)

// RWMBR's 2D vertex is PC's (RwD3D9Vertex): x, y, z, rhw, a D3DCOLOR (B, G, R,
// A in memory), u, v. The driver's Im2D draws from a copy with red and blue
// swapped (baim2dgl.cpp)
using RwOpenGLVertex = RwIm2DVertex;
