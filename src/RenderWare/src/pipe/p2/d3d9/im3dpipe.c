#include "im3dpipe.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@@@(#)$Id: //RenderWare/dev/rwsdk/src/pipe/p2/d3d9/im3dpipe.c#13 $";

/* D3D9's counterparts of Android's OpenGL nodes and Im3D render setup. The
 * names are the ones the SDK's own im3dpipe.obj (rwcore.lib) calls at these
 * places: they're still placeholders in asm (sub_80e990, sub_80e9a0,
 * sub_80dfb0) */
#include "../../../../driver/d3d9/nodeD3D9SubmitNoLight.h"

RwBool _rwIm3DCreatePlatformTransformPipeline(RxPipeline **globalPipe) {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();
  if (pipe != NULL) {
    RxLockedPipe *lockedPipe;

    pipe->pluginId = rwID_COREPLUGIN;

    lockedPipe = RxPipelineLock(pipe);

    if (lockedPipe != NULL) {
      pipe = RxLockedPipeUnlock(RxLockedPipeAddFragment(
          lockedPipe, NULL, RxNodeDefinitionGetD3D9ImmInstance(), NULL));
      if (pipe != NULL) {
        *globalPipe = pipe;
        RwIm3DSetTransformPipeline(pipe);

        return TRUE;
      }
    }

    _rxPipelineDestroy(pipe);
  }

  return FALSE;
}

void _rwIm3DDestroyPlatformTransformPipeline(RxPipeline **globalPipe) {
  RwIm3DSetTransformPipeline(NULL);

  if (*globalPipe != NULL) {
    _rxPipelineDestroy(*globalPipe);
    *globalPipe = NULL;
  }
}

void _rwIm3DDestroyPlatformRenderPipelines(rwIm3DRenderPipelines *globalPipes) {
  _rwD3D9Im3DRenderClose();

  RwIm3DSetRenderPipeline(NULL, rwPRIMTYPETRILIST);
  RwIm3DSetRenderPipeline(NULL, rwPRIMTYPETRIFAN);
  RwIm3DSetRenderPipeline(NULL, rwPRIMTYPETRISTRIP);
  RwIm3DSetRenderPipeline(NULL, rwPRIMTYPELINELIST);
  RwIm3DSetRenderPipeline(NULL, rwPRIMTYPEPOLYLINE);

  if (globalPipes->triList != NULL) {
    _rxPipelineDestroy(globalPipes->triList);
  }

  globalPipes->triList = NULL;
  globalPipes->triFan = NULL;
  globalPipes->triStrip = NULL;
  globalPipes->lineList = NULL;
  globalPipes->polyLine = NULL;
}

RwBool
_rwIm3DCreatePlatformRenderPipelines(rwIm3DRenderPipelines *globalPipes) {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();
  if (pipe != NULL) {
    RxLockedPipe *lockedPipe;

    pipe->pluginId = rwID_COREPLUGIN;

    lockedPipe = RxPipelineLock(pipe);

    if (lockedPipe != NULL) {
      pipe = RxLockedPipeUnlock(RxLockedPipeAddFragment(
          lockedPipe, NULL, RxNodeDefinitionGetD3D9SubmitNoLight(), NULL));
      if (pipe != NULL) {
        globalPipes->triList = pipe;
        globalPipes->triFan = pipe;
        globalPipes->triStrip = pipe;
        globalPipes->lineList = pipe;
        globalPipes->polyLine = pipe;

        RwIm3DSetRenderPipeline(pipe, rwPRIMTYPETRILIST);
        RwIm3DSetRenderPipeline(pipe, rwPRIMTYPETRIFAN);
        RwIm3DSetRenderPipeline(pipe, rwPRIMTYPETRISTRIP);
        RwIm3DSetRenderPipeline(pipe, rwPRIMTYPELINELIST);
        RwIm3DSetRenderPipeline(pipe, rwPRIMTYPEPOLYLINE);

        return _rwD3D9Im3DRenderOpen();
      }
    }

    _rxPipelineDestroy(pipe);
  }

  return FALSE;
}
