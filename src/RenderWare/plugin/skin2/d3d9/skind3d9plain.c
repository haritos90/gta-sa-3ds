#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

#include "../skin.h"
#include "skind3d9.h"
#include "skind3d9pipesshared.h"
#include "skind3d9plain.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@@@(#)$Id: //RenderWare/dev/rwsdk/plugin/skin2/d3d9/skind3d9plain.c#13 $";

/* The skin plugin's plain D3D9 pipeline (the SDK's
   plugin/skin2/d3d9/skind3d9plain.obj in rpskin.lib, which has the game's
   bytes). Android's skinmbrmatfx.cpp is its OpenGL driver's, so only the names
   and signatures come from it, and the bodies come from the asm. */

RwBool _rpSkinPipelinesCreate(RwUInt32 pipes) {
  RwBool result = TRUE;

  if (pipes & rpSKINPIPELINESKINGENERIC) {
    RxPipeline *pipe;

    pipe = _rpSkinD3D9CreatePlainPipe();

    if (!pipe)
      result = FALSE;

    _rpSkinGlobals.platform.pipelines[rpSKIND3D9PIPELINEGENERIC - 1] = pipe;
  }

  return result;
}

RpAtomic *_rpSkinPipelinesAttach(RpAtomic *atomic, RpSkinType type) {
  RpAtomicSetPipeline(
      atomic, _rpSkinGlobals.platform.pipelines[rpSKIND3D9PIPELINEGENERIC - 1]);

  return atomic;
}

RwBool _rwD3D9SkinNeedsAManagedVertexBuffer(
    const RpAtomic *atomic, const RxD3D9ResEntryHeader *resEntryHeader) {
  if (_rpSkinGlobals.platform.hardwareTL) {
    if (_rpSkinGlobals.platform.hardwareVS) {
      const RpSkin *skin = *RPSKINGEOMETRYGETCONSTDATA(atomic->geometry);

      if (skin && skin->platformData.numShaderBones <=
                      _rpSkinGlobals.platform.maxNumBones)
        return TRUE;
    }

    return FALSE;
  }

  return TRUE;
}

RwBool _rwD3D9SkinUseVertexShader(const RpAtomic *atomic) {
  if (_rpSkinGlobals.platform.hardwareTL &&
      _rpSkinGlobals.platform.hardwareVS) {
    const RpSkin *skin = *RPSKINGEOMETRYGETCONSTDATA(atomic->geometry);

    if (skin && skin->platformData.numShaderBones <=
                    _rpSkinGlobals.platform.maxNumBones)
      return TRUE;
  }

  return FALSE;
}
