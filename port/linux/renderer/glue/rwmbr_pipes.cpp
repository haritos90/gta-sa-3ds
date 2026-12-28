// PC's RenderWare 3.6 asks its D3D9 driver for the world's, the atomics' and
// Im3D's pipeline nodes and lights, by the D3D9 driver's names
// (world/pipe/p2/mbr/wrldpipe.c, src/pipe/p2/d3d9/im3dpipe.c: generic units the
// port compiles as they are). With the GL ES 2 renderer those names answer with
// RWMBR's OpenGL ones (Android's world/pipe/p2/mbr and src/pipe/p2/mbr, copied
// into RWMBR/SDK), which are what Android's own wrldpipe.cpp and im3dpipe.cpp
// build the same pipelines from:
//  - the default world-sector and atomic pipelines:
//  nodeOpenGLWorldSectorAllInOne, nodeOpenGLAtomicAllInOne (in
//    place of nodeD3D9WorldSectorAllInOne.c, nodeD3D9AtomicAllInOne.c);
//  - Im3D: nodeOpenGLSubmitNoLight.cpp's OpenGLImmInstance and
//  OpenGLSubmitNoLight (in place of the D3D9 driver's
//    nodeD3D9SubmitNoLight.c and its Im3D vertex buffer, _rwD3D9Im3DRenderOpen:
//    the emulator's immediate mode needs none);
//  - lights: opengllights.cpp (in place of D3D9lights.c).
//  - skin2's plain pipeline (skind3d9pipesshared.c's
//  _rpSkinD3D9CreatePlainPipe, which PC's skind3d9plain.c makes
//    the generic skin pipeline of): Android's plugin/skin2/mbr skinned pipeline
//    (skinmbr.cpp), with no render callback of its own (PC's skinned atomics
//    draw with the default one, matfx or not). matfx's platform functions are
//    plugin/matfx/mbr's (effectPipesMBR.cpp), which rpmatfx.c calls by the same
//    names.
// The D3D9 vertex shader cache (wrldpipe.c's _rpD3D9VertexShaderCache*) and the
// device restore callback stay render_null.cpp's: GL has neither.
#include <rpworld.h>
#include <rwcore.h>

#include "../RWMBR/SDK/plugin/skin2/mbr/skinmbr.h"
#include "../RWMBR/SDK/src/pipe/p2/mbr/nodeOpenGLSubmitNoLight.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/nodeOpenGLAtomicAllInOne.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/nodeOpenGLWorldSectorAllInOne.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/opengllights.h"

extern "C" {

RxNodeDefinition *RxNodeDefinitionGetD3D9WorldSectorAllInOne(void) {
  return RxNodeDefinitionGetOpenGLWorldSectorAllInOne();
}

RxNodeDefinition *RxNodeDefinitionGetD3D9AtomicAllInOne(void) {
  return RxNodeDefinitionGetOpenGLAtomicAllInOne();
}

RxNodeDefinition *RxNodeDefinitionGetD3D9ImmInstance(void) {
  return RxNodeDefinitionGetOpenGLImmInstance();
}

RxNodeDefinition *RxNodeDefinitionGetD3D9SubmitNoLight(void) {
  return RxNodeDefinitionGetOpenGLSubmitNoLight();
}

RwBool _rwD3D9Im3DRenderOpen(void) { return TRUE; }
void _rwD3D9Im3DRenderClose(void) {}

RwBool _rpD3D9LightPluginAttach(void) { return _rpOpenGLLightPluginAttach(); }
RwBool _rwD3D9LightsOpen(void) { return _rwOpenGLLightsOpen(); }
void _rwD3D9LightsClose(void) { _rwOpenGLLightsClose(); }

RxPipeline *_rpSkinD3D9CreatePlainPipe(void) {
  return _rpSkinOpenGLPipelineCreate(rpSKINTYPEGENERIC, nullptr);
}

} // extern "C"
