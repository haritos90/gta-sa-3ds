#include "../rq/RQTexture.h"
#include "emuinternal.h"
#include "stubbedgl.h"

extern "C" bool emu_TrilinearEnabled = true;
extern "C" bool emu_4444Conversion = true;
extern "C" float detailTilingFactor = 8.0f;

void emu_TexturingSetTrilinear(GLboolean enabled) {
  emu_TrilinearEnabled = enabled;
}

// PC: no enhanced detail (item 6, its -1.5 LOD bias): PC's rasters have no
// rwRASTERENHANCEDDETAIL (0 in rwmbr_pc.h), and nothing is set
void emu_TexturingSetEnhancedDetail(GLboolean with) {}

GLboolean emu_TexturingGetEnhancedDetail() {
  return (curShaderStateFlags & SHADERFLAG_ENHANCEDDETAIL) != 0;
}

// PC: no detail textures (item 8): they're the texture database's, which PC's
// RenderWare doesn't have; barstate.cpp only ever passes NULL here, and nothing
// is set
void emu_TextureSetDetailTexture(void *texture, unsigned int tiling) {}

void emu_TexturingSet4444Conversion(GLboolean enabled) {
  emu_4444Conversion = enabled == GL_TRUE;
}

GLboolean emu_TexturingGet4444Conversion() { return emu_4444Conversion; }
