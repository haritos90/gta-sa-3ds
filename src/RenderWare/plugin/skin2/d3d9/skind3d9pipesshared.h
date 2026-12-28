#ifndef SKIND3D9PIPESSHARED_H
#define SKIND3D9PIPESSHARED_H

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in skind3d9pipesshared.c) that other files use, not in the
 * SDK's headers */
void _rpD3D9SkinVertexShaderBeginCallBack(void *object, RwUInt32 type,
                                          _rpD3D9VertexShaderDescriptor *desc);
RxPipeline *_rpSkinD3D9CreatePlainPipe(void);

#endif
