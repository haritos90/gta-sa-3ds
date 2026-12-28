#pragma once

#include <rwcore.h>

/* functions (defined in nodeD3D9SubmitNoLight.c) that other files use, not in
 * the SDK's headers */
void _rwD3D9Im3DRenderClose(void);
RwBool _rwD3D9Im3DRenderOpen(void);
RxNodeDefinition *RxNodeDefinitionGetD3D9ImmInstance(void);
RxNodeDefinition *RxNodeDefinitionGetD3D9SubmitNoLight(void);
