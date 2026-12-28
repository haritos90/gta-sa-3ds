#include "../../gl2toes2/emuinternal.h"
#include "../../os/mbr/ostypes.h"
#include "../../src/plcore/bamatrix.h"

// These two keep the shape of a query cached on the first call, but return
// fixed values: 2048 texels, and the emulator's eight lights (GL_LIGHT0 to
// GL_LIGHT7)
RwInt32 _rwOpenGLGetMaxSupportedTextureSize() {
  static GLint maxTextureSize = 0;

  if (maxTextureSize == 0) {
    maxTextureSize = 2048;
  }

  return maxTextureSize;
}

RwInt32 _rwOpenGLGetMaxSupportedHardwareLights() {
  static GLint maxLights = 0;

  if (maxLights == 0) {
    maxLights = 8;
  }

  return maxLights;
}

void _rwOpenGLApplyRwMatrix(RwMatrix *matrix) {
  GLfloat m[16];
  RwV3d *pos = &matrix->pos;
  RwV3d *at = &matrix->at;
  RwV3d *right = &matrix->right;
  RwV3d *up = &matrix->up;

  m[0] = right->x;
  m[1] = right->y;
  m[2] = right->z;
  m[3] = 0.0f;
  m[4] = up->x;
  m[5] = up->y;
  m[6] = up->z;
  m[7] = 0.0f;
  m[8] = at->x;
  m[9] = at->y;
  m[10] = at->z;
  m[11] = 0.0f;
  m[12] = pos->x;
  m[13] = pos->y;
  m[14] = pos->z;
  m[15] = 1.0f;

  emu_glMultMatrixf(m);
}

RwMatrix *_rwOpenGLMatrixToRwMatrix(void *matrix) {
  GLfloat *glMatrix = (GLfloat *)matrix;

  RwMatrix *rwMatrix = RwMatrixCreate();

  rwMatrix->right.x = glMatrix[0];
  rwMatrix->right.y = glMatrix[1];
  rwMatrix->right.z = glMatrix[2];
  rwMatrix->flags = 0;
  rwMatrix->up.x = glMatrix[4];
  rwMatrix->up.y = glMatrix[5];
  rwMatrix->up.z = glMatrix[6];
  rwMatrix->pad1 = 0;
  rwMatrix->at.x = glMatrix[8];
  rwMatrix->at.y = glMatrix[9];
  rwMatrix->at.z = glMatrix[10];
  rwMatrix->pad2 = 0;
  rwMatrix->pos.x = glMatrix[12];
  rwMatrix->pos.y = glMatrix[13];
  rwMatrix->pos.z = glMatrix[14];
  rwMatrix->pad3 = 0;

  return rwMatrix;
}

RwBool _rwOpenGLDescribeMipLevel(RwInt32 mipLevel, RwInt32 width,
                                 RwInt32 height, RwInt32 bytesPerPixel,
                                 RwInt32 *mipWidth, RwInt32 *mipHeight,
                                 RwInt32 *stride) {
  RwInt32 tempWidth;
  RwInt32 tempHeight;

  tempWidth = width >> mipLevel;
  tempHeight = height >> mipLevel;

  if ((tempWidth == 0) && (tempHeight == 0)) {
    return FALSE;
  }

  if ((mipWidth != nullptr) && (mipHeight != nullptr) && (stride != nullptr)) {
    *mipWidth = (tempWidth != 0) ? tempWidth : 1;
    *mipHeight = (tempHeight != 0) ? tempHeight : 1;
    *stride = *mipWidth * bytesPerPixel;
  }

  return TRUE;
}

RwInt32 _rwOpenGLDetermineMaxMipLevel(RwInt32 width, RwInt32 height) {
  RwInt32 mipWidth;
  RwInt32 mipHeight;
  RwInt32 mipStride;
  RwInt32 currentMipLevel;

  currentMipLevel = 0;
  while (_rwOpenGLDescribeMipLevel(currentMipLevel, width, height, 1, &mipWidth,
                                   &mipHeight, &mipStride)) {
    currentMipLevel++;
  }

  return currentMipLevel;
}
