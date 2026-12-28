#pragma once

#include <rwcore.h>

/* functions and globals (defined in d3d9vertexshader.c) that other files use,
 * not in the SDK's headers */
void _rpD3D9VertexShaderCacheOpen(void);

/* The constants the all-in-one nodes build before setting them from register 0
   on (the transform, the ambient and the lights): one RwV4d for each constant
   register */
#define D3D9VSCONSTANTSBUFFERSIZE 128 /* real name unknown */

extern RwV4d _rxD3D9VertexShaderConstants[D3D9VSCONSTANTSBUFFERSIZE];
extern RwUInt32 _rwD3D9VertexShaderMaxConstants;
