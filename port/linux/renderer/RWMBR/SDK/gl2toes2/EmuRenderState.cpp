#include "../rq/RQMatrix.h"
#include "../rq/RenderQueue.h"
#include "emuinternal.h"
#include "emulight.h"
#include "stubbedgl.h"
#include <string.h>

#define GL_DEPTH_TEST 0x0B71
#define GL_BLEND 0x0BE2
#define GL_TEXTURE_2D 0x0DE1
#define GL_MODELVIEW_MATRIX 0x0BA6
#define GL_PROJECTION_MATRIX 0x0BA7
#define GL_TEXTURE_MATRIX 0x0BA8

void emu_glEnable(GLenum cap) {
  switch (cap) {
  case GL_DEPTH_TEST:
    EMU_QUEUE1(rqEnableDepthRead, unsigned int, 1)
    curEmulatorStateFlags |= EMUFLAG_DEPTHTEST;
    break;
  case GL_BLEND:
    emu_InternalEnableBlend();
    curEmulatorStateFlags |= EMUFLAG_BLEND;
    break;
  case GL_LIGHTING:
    curShaderStateFlags |= SHADERFLAG_LIGHTING;
    curEmulatorStateFlags |= EMUFLAG_LIGHTSCHANGED;
    break;
  case GL_COLOR_MATERIAL:
    curEmulatorStateFlags |= EMUFLAG_COLORMATERIAL;
    break;
  case GL_LIGHT0:
  case GL_LIGHT0 + 1:
  case GL_LIGHT0 + 2:
  case GL_LIGHT0 + 3:
  case GL_LIGHT0 + 4:
  case GL_LIGHT0 + 5:
  case GL_LIGHT0 + 6:
  case GL_LIGHT0 + 7:
    GetLight(cap - GL_LIGHT0)->SetActive(true);
    curEmulatorStateFlags |= EMUFLAG_LIGHTSCHANGED;
    break;
  case GL_ALPHA_TEST:
    curShaderStateFlags |= SHADERFLAG_ALPHATEST;
    break;
  case GL_TEXTURE_2D:
    curShaderStateFlags |= SHADERFLAG_TEXTURE;
    break;
  }
}

void emu_glDisable(GLenum cap) {
  switch (cap) {
  case GL_DEPTH_TEST:
    EMU_QUEUE1(rqEnableDepthRead, unsigned int, 0)
    curEmulatorStateFlags &= ~EMUFLAG_DEPTHTEST;
    break;
  case GL_BLEND:
    emu_InternalDisableBlend();
    curEmulatorStateFlags &= ~EMUFLAG_BLEND;
    break;
  case GL_LIGHTING:
    curShaderStateFlags &= ~SHADERFLAG_LIGHTING;
    curEmulatorStateFlags |= EMUFLAG_LIGHTSCHANGED;
    break;
  case GL_COLOR_MATERIAL:
    curEmulatorStateFlags &= ~EMUFLAG_COLORMATERIAL;
    break;
  case GL_LIGHT0:
  case GL_LIGHT0 + 1:
  case GL_LIGHT0 + 2:
  case GL_LIGHT0 + 3:
  case GL_LIGHT0 + 4:
  case GL_LIGHT0 + 5:
  case GL_LIGHT0 + 6:
  case GL_LIGHT0 + 7:
    GetLight(cap - GL_LIGHT0)->SetActive(false);
    curEmulatorStateFlags |= EMUFLAG_LIGHTSCHANGED;
    break;
  case GL_TEXTURE_2D:
    curShaderStateFlags &= ~SHADERFLAG_TEXTURE;
    break;
  case GL_ALPHA_TEST:
    curShaderStateFlags &= ~SHADERFLAG_ALPHATEST;
    break;
  }
}

GLboolean emu_glIsEnabled(GLenum cap) {
  switch (cap) {
  case GL_DEPTH_TEST:
    return (curEmulatorStateFlags & EMUFLAG_DEPTHTEST) != 0;
  case GL_BLEND:
    return emu_InternalGetBlend();
  case GL_LIGHTING:
    return (curShaderStateFlags & SHADERFLAG_LIGHTING) != 0;
  case GL_COLOR_MATERIAL:
    return (curEmulatorStateFlags & EMUFLAG_COLORMATERIAL) != 0;
  case GL_LIGHT0:
  case GL_LIGHT0 + 1:
  case GL_LIGHT0 + 2:
  case GL_LIGHT0 + 3:
  case GL_LIGHT0 + 4:
  case GL_LIGHT0 + 5:
  case GL_LIGHT0 + 6:
  case GL_LIGHT0 + 7:
    return GetLight(cap - GL_LIGHT0)->IsActive();
  case GL_ALPHA_TEST:
    return (curShaderStateFlags & SHADERFLAG_ALPHATEST) != 0;
  }
  return GL_FALSE;
}

void emu_glGetFloatv(GLenum pname, GLfloat *params) {
  switch (pname) {
  case GL_PROJECTION_MATRIX:
    memcpy(params, GetCurrentProjectionMatrix()->arr, sizeof(RQMatrix::arr));
    break;
  case GL_TEXTURE_MATRIX:
    memcpy(params, GetCurrentViewMatrix()->arr, sizeof(RQMatrix::arr));
    break;
  case GL_MODELVIEW_MATRIX:
    memcpy(params, GetCurrentObjectMatrix()->arr, sizeof(RQMatrix::arr));
    break;
  }
}
