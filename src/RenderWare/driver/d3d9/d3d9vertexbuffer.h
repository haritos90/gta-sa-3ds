#pragma once

#include <rwcore.h>

/* functions (defined in d3d9vertexbuffer.c) that other files use, not in the
 * SDK's headers */
void _rwD3D9VertexBufferManagerClose(void);
RwBool _rwD3D9VertexBufferManagerOpen(void);
void _rwD3D9DynamicVertexBufferRelease(void);
RwBool _rwD3D9DynamicVertexBufferRestore(void);
void _rwD3D9DynamicVertexBufferManagerForceDiscard(void);
