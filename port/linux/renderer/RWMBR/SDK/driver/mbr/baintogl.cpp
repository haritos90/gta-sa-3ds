#include <stdlib.h>
#include <string.h>

#include "../../../../glue/renderer_glue.h"
#include "../../gl2toes2/emuinternal.h"
#include "../../os/mbr/ostypes.h"
#include "../../rq/RQRenderTarget.h"
#include "../../rq/RQTexture.h"
#include "../../rq/RenderQueue.h"
#include "../../src/bacamera.h"
#include "../../src/baframe.h"
#include "../../src/baraster.h"
#include "../../src/batextur.h"
#include "../../src/plcore/badevice.h"
#include "../../src/plcore/baerr.h"
#include "../../src/plcore/bamatrix.h"
#include "../common/barwtyp.h"
#include "baintogl.h"
#include "barstate.h"

// OpenGL constants the emulation takes (not in stubbedgl.h yet)
#define GL_UNSIGNED_BYTE 0x1401
#define GL_RGBA 0x1908
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_STENCIL_BUFFER_BIT 0x00000400
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_STENCIL_TEST 0x0B90
#define GL_SCISSOR_TEST 0x0C11

// defined in gl2toes2 (EmuMatrices.cpp, EmuRenderTarget.cpp,
// EmuBufferReading.cpp)
void emu_glFrustum(GLdouble dleft, GLdouble dright, GLdouble dbottom,
                   GLdouble dtop, GLdouble dzNear, GLdouble dzFar);
void emu_glOrtho(GLdouble dleft, GLdouble dright, GLdouble dbottom,
                 GLdouble dtop, GLdouble dzNear, GLdouble dzFar);
void emu_glViewport(GLint x, GLint y, GLint width, GLint height);
void emu_glClear(GLuint mask);
void emu_glClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void emu_glScissor(GLint x, GLint y, GLint width, GLint height);
void emu_glReadPixels(GLint x, GLint y, GLint width, GLint height,
                      GLenum format, GLenum type, GLvoid *pixels);
// defined in bawines2.cpp
RwBool _rwOpenGLSystem(RwInt32 request, void *pOut, void *pInOut, RwInt32 nIn);
RwInt32 _rwOpenGLGetEngineWindowHeight();
RwInt32 _rwOpenGLGetEngineZBufferDepth();
// defined in bautilgl.cpp (and _rwOpenGLNextPowerOf2 further down)
RwBool _rwOpenGLDescribeMipLevel(RwInt32 mipLevel, RwInt32 width,
                                 RwInt32 height, RwInt32 bytesPerPixel,
                                 RwInt32 *mipWidth, RwInt32 *mipHeight,
                                 RwInt32 *stride);
RwInt32 _rwOpenGLDetermineMaxMipLevel(RwInt32 width, RwInt32 height);
RwUInt32 _rwOpenGLNextPowerOf2(RwUInt32 in);
// defined in baconvgl.cpp
RwBool _rwOpenGLPixelToRGB(void *pRGB, void *pPixel, RwInt32 nFormat);

extern "C" {
RwRwDeviceGlobals dgGGlobals;
RwInt32 RasterExtOffset;
RQRenderTarget *oldTarget;
bool keepingCPU;
}

// PC: a raster's pixels are uploaded as RGBA 8888 whatever their format: the
// unlock converts D3D9's locked layout (OpenGLRasterPixelsToRGBA) and makes the
// mips from that. Android's uploaded each format as it was, which D3D9's
// layouts aren't (1555 and 4444 have alpha in the top bits, GL's in the bottom;
// 8888 is B, G, R, A in memory)
RQTextureFormat GetRQFormatForRaster(RwRaster *raster) {
  (void)raster;
  return TF_RGBA_8888;
}

// PC: a level's pixels in D3D9's layout, as _rwD3D9RasterLock gives them (and
// d3d9convrt.c reads them), to R, G, B, A bytes: 8888 is D3DFMT_A8R8G8B8 and
// 888 D3DFMT_X8R8G8B8 (a 32-bit word, B, G, R, A/X in memory), 565, 555, 1555
// and 4444 D3D9's 16-bit words (R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4:
// _rwD3D9PixelToRGB's conversions), LUM8 D3DFMT_L8, and a palettised raster's
// indices into its palette of RwRGBA (D3D9's PALETTEENTRY, red first), whose
// alpha is 0xff for an 888 palette. Returns malloc's buffer, width * height * 4
// bytes, or NULL
RwUInt8 *OpenGLRasterPixelsToRGBA(RwRaster *raster, const RwUInt8 *pixels,
                                  RwInt32 width, RwInt32 height,
                                  RwInt32 stride) {
  const RwInt32 format = RwRasterGetFormat(raster);
  RwUInt8 *rgba = (RwUInt8 *)malloc((size_t)width * height * 4);
  RwRGBA *out = (RwRGBA *)rgba;
  RwInt32 x, y;

  if (rgba == NULL) {
    return NULL;
  }

  for (y = 0; y < height; y++) {
    const RwUInt8 *row = pixels + (size_t)y * stride;

    for (x = 0; x < width; x++, out++) {
      if (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) {
        const RwRGBA *palette = (const RwRGBA *)raster->palette;

        if (palette != NULL) {
          *out = palette[row[x]];
        } else {
          out->red = out->green = out->blue = row[x];
        }
        if (palette == NULL ||
            (format & rwRASTERFORMATPIXELFORMATMASK) == rwRASTERFORMAT888) {
          out->alpha = 0xff;
        }
        continue;
      }

      switch (format & rwRASTERFORMATPIXELFORMATMASK) {
      case rwRASTERFORMAT1555:
      case rwRASTERFORMAT565:
      case rwRASTERFORMAT555:
      case rwRASTERFORMAT4444: {
        const RwUInt32 pixel = ((const RwUInt16 *)row)[x];

        // _rwD3D9PixelToRGB reads a 32-bit word; the conversions look at its
        // low 16 bits
        _rwOpenGLPixelToRGB(out, (void *)&pixel,
                            format & rwRASTERFORMATPIXELFORMATMASK);
        break;
      }
      case rwRASTERFORMATLUM8:
        out->red = out->green = out->blue = row[x];
        out->alpha = 0xff;
        break;
      case rwRASTERFORMAT888:
        out->red = row[x * 4 + 2];
        out->green = row[x * 4 + 1];
        out->blue = row[x * 4 + 0];
        out->alpha = 0xff;
        break;
      default: // 8888
        out->red = row[x * 4 + 2];
        out->green = row[x * 4 + 1];
        out->blue = row[x * 4 + 0];
        out->alpha = row[x * 4 + 3];
        break;
      }
    }
  }

  return rgba;
}

// PC: the next mip of an RGBA 8888 level, each pixel the mean of the 2x2 above
// it (a side of 1 takes its one row or column twice), into a buffer of its own:
// Android's loop made each level over the pixels it had just uploaded, which
// are the raster's kept level 0 (rwRASTERMAINTAINCPU) here, and the next lock
// read the smallest mip as the texture
// (#4579). D3D9 makes an automatic mipmap's levels from level 0
// (RwTextureRasterGenerateMipmaps) and leaves level 0
static void OpenGLMakeMipRGBA(RwUInt8 *dst, const RwUInt8 *src,
                              RwInt32 srcWidth, RwInt32 srcHeight,
                              RwInt32 dstWidth, RwInt32 dstHeight) {
  RwInt32 x, y, c;

  for (y = 0; y < dstHeight; y++) {
    const RwInt32 y0 = (y * 2 < srcHeight) ? y * 2 : srcHeight - 1;
    const RwInt32 y1 = (y0 + 1 < srcHeight) ? y0 + 1 : y0;

    for (x = 0; x < dstWidth; x++) {
      const RwInt32 x0 = (x * 2 < srcWidth) ? x * 2 : srcWidth - 1;
      const RwInt32 x1 = (x0 + 1 < srcWidth) ? x0 + 1 : x0;

      for (c = 0; c < 4; c++) {
        dst[(y * dstWidth + x) * 4 + c] =
            (RwUInt8)((src[(y0 * srcWidth + x0) * 4 + c] +
                       src[(y0 * srcWidth + x1) * 4 + c] +
                       src[(y1 * srcWidth + x0) * 4 + c] +
                       src[(y1 * srcWidth + x1) * 4 + c] + 2) >>
                      2);
      }
    }
  }
}

// Its only call (in _rwOpenGLRasterLock, inlined) passes allocatePixels TRUE
// and allocatePalette FALSE, so the palette half (format and requiredPalSize,
// lines the original has before the pixels) left no code and isn't known
static RwBool OpenGLRasterAllocatePixelsAndPalette(RwRaster *raster,
                                                   RwBool allocatePixels,
                                                   RwBool allocatePalette) {
  RwRasterFormat format = (RwRasterFormat)RwRasterGetFormat(raster);
  RwInt32 requiredPalSize = 0;

  if (allocatePixels) {
    if (raster->cpPixels == NULL) {
      if ((raster->cType & rwRASTERTYPEMASK) == rwRASTERTYPENORMAL) {
        raster->cpPixels =
            (RwUInt8 *)RwDriverMalloc(_rwOpenGLNextPowerOf2(raster->width) * 4 *
                                      _rwOpenGLNextPowerOf2(raster->height));
      } else {
        raster->cpPixels =
            (RwUInt8 *)RwDriverMalloc(raster->stride * raster->height);
      }

      if (raster->cpPixels == NULL) {
        RWERROR((E_RW_NOMEM, raster->stride * raster->height));
        return FALSE;
      }
    }
  }

  return TRUE;
}

RwDevice *_rwDeviceGetHandle() {
  static RwDevice OpenGLDevice = {1.0f,
                                  _rwOpenGLSystem,
                                  0.0f,
                                  1.0f,
                                  _rwOpenGLSetRenderState,
                                  _rwOpenGLGetRenderState,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL,
                                  NULL};

  return &OpenGLDevice;
}

void emu_SetCameraPosition(
    GLfloat *cameraPosition); // PC: gl2toes2/ImplEnvMap.cpp

RwBool _rwOpenGLCameraBeginUpdate(void *out, void *cam, RwInt32 in) {
  RwCamera *camera = (RwCamera *)cam;
  RwRaster *frameBuffer = camera->frameBuffer;
  RwRaster *rasterParent;
  const RwV2d *vw;
  const RwV2d *voffset;
  RwFrame *frame = RwCameraGetFrame(camera);
  RwMatrix *matrix = RwFrameGetLTM(frame);
  RwV3d *right;
  RwV3d *pos;
  RwV3d *up;
  RwReal nearClip = camera->nearPlane;
  RwReal farClip = camera->farPlane;
  // fogDistance, invMat, cop and the cached fog range are unused: the DWARF
  // lists them with no location (the fog setup was compiled out)
  RwReal fogDistance;
  GLfloat m[4][4] = {{1.0f, 0.0f, 0.0f, 0.0f},
                     {0.0f, 1.0f, 0.0f, 0.0f},
                     {0.0f, 0.0f, 1.0f, 0.0f},
                     {0.0f, 0.0f, 0.0f, 1.0f}};
  RwMatrix invMat;
  RwV3d cop;
  static RwReal cachedFogStart;
  static RwReal cachedFogEnd;

  oldTarget = RQRenderTarget::GetSelectedTarget();

  if (dgGGlobals.curCamera != camera) {
    _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(frameBuffer);

    if (rasExt->rt) {
      RQRenderTarget::Select(rasExt->rt, false);

      RQRenderTarget::Viewport(0, 0, frameBuffer->width, frameBuffer->height);
    }

    dgGGlobals.curCamera = camera;
  }

  rasterParent = frameBuffer;
  while (rasterParent != rasterParent->parent) {
    rasterParent = rasterParent->parent;
  }

  emu_glMatrixMode(GL_PROJECTION);
  emu_glLoadIdentity();

  // PC: a camera texture holds its image as D3D9's render targets do, its first
  // row at the top (GL's framebuffers start at the bottom). Im2D already draws
  // into one upside down (baim2dgl.cpp), and PC's game reads them with D3D9's
  // texture coordinates (the real-time shadows: CShadowCamera renders the ped
  // in 3D, then blurs, fades and projects it in 2D), so the 3D view is turned
  // the same way, and the front faces' winding with it
  if (frameBuffer->cType == rwRASTERTYPECAMERATEXTURE) {
    emu_glScalef(1.0f, -1.0f, 1.0f);
    EMU_QUEUE1(rqSetWindingOrder, unsigned int, WO_CW);
  }

  // PC: D3D9's pixel centres, at whole coordinates where GL's are half way: the
  // view half a pixel right and down (in clip space, ahead of the camera
  // texture's turn), as Im2D's (baim2dgl.cpp), so what a camera texture holds
  // is where PC's had it for the 2D passes over it (CShadowCamera's) and the
  // texture coordinates that project it (#4744)
  emu_glTranslatef(1.0f / frameBuffer->width, -1.0f / frameBuffer->height,
                   0.0f);

  vw = &camera->viewWindow;
  voffset = &camera->viewOffset;

  if (camera->projectionType == rwPARALLEL) {
    GLfloat A = 1.0f / vw->x;
    GLfloat B = 1.0f / vw->y;
    GLfloat C = -2.0f / (farClip - nearClip);
    GLfloat tc = -(farClip + nearClip) / (farClip - nearClip);
    GLfloat alpha = voffset->x;
    GLfloat beta = voffset->y;
    static GLfloat projMat[16] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  0.0f, 0.0f, 0.0f, 1.0f};

    projMat[0] = A;
    projMat[8] = -(A * alpha);
    projMat[5] = B;
    projMat[9] = -(B * beta);
    projMat[10] = C;
    projMat[14] = tc;

    emu_glMultMatrixf(projMat);
  } else {
    RwReal x, y;
    RwReal xoffset, yoffset;

    xoffset = -voffset->x * nearClip;
    yoffset = -voffset->y * nearClip;
    x = vw->x * nearClip;
    y = vw->y * nearClip;

    emu_glFrustum(-x + xoffset, x + xoffset, -y + yoffset, y + yoffset,
                  nearClip, farClip);
  }

  emu_glMatrixMode(EMU_MATRIXMODE_VIEW);
  emu_glLoadIdentity();

  right = &matrix->right;
  up = &matrix->up;
  pos = &matrix->pos;

  m[0][0] = -right->x;
  m[1][0] = -right->y;
  m[2][0] = -right->z;

  m[0][1] = up->x;
  m[1][1] = up->y;
  m[2][1] = up->z;

  m[0][2] = -matrix->at.x;
  m[1][2] = -matrix->at.y;
  m[2][2] = -matrix->at.z;

  m[3][0] = right->x * pos->x + right->y * pos->y + right->z * pos->z;
  m[3][1] = -(up->x * pos->x + up->y * pos->y + up->z * pos->z);
  m[3][2] =
      matrix->at.x * pos->x + matrix->at.y * pos->y + matrix->at.z * pos->z;

  emu_glMultMatrixf(&m[0][0]);

  emu_glMatrixMode(GL_MODELVIEW);
  emu_glLoadIdentity();

  // PC: the shaders' camera position (distance fog, env maps) is the camera's:
  // Android's game sets it itself in RenderScene (Main.cpp,
  // emu_SetCameraPosition(TheCamera.GetPosition())), which PC's doesn't, so the
  // fog was measured from the world's origin
  emu_SetCameraPosition((GLfloat *)pos);

  return TRUE;
}

RwBool _rwOpenGLCameraEndUpdate(void *out, void *cameraIn, RwInt32 in) {
  RwCamera *camera = (RwCamera *)cameraIn;
  RwRaster *camRaster; // unused (no location in the DWARF)

  dgGGlobals.curCamera = NULL;

  RQRenderTarget::Select(oldTarget, false);

  // PC: the winding back as GL's, after a camera texture's update (see
  // _rwOpenGLCameraBeginUpdate)
  if (camera->frameBuffer->cType == rwRASTERTYPECAMERATEXTURE) {
    EMU_QUEUE1(rqSetWindingOrder, unsigned int, WO_CCW);
  }

  return TRUE;
}

RwBool _rwOpenGLCameraClear(void *inOut, void *in, RwInt32 nIn) {
  RwCamera *camera = (RwCamera *)inOut;
  RwRaster *camRaster = camera->frameBuffer;
  RwRaster *rasParent;
  RwBool clearSubRect;
  GLbitfield clearType;
  RwBool stencilOn, depthWriteOn;
  RwCamera *oldCamera = dgGGlobals.curCamera;
  RQRenderTarget *prevTarget = RQRenderTarget::GetSelectedTarget();

  if (oldCamera != camera) {
    _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(camRaster);

    if (rasExt->rt) {
      RQRenderTarget::Select(rasExt->rt, false);
    }

    dgGGlobals.curCamera = camera;
  }

  if (nIn & rwCAMERACLEARIMAGE) {
    RwRGBA *col = (RwRGBA *)in;

    emu_glClearColor((RwReal)col->red * (1.0f / 255.0f),
                     (RwReal)col->green * (1.0f / 255.0f),
                     (RwReal)col->blue * (1.0f / 255.0f),
                     (RwReal)col->alpha * (1.0f / 255.0f));
  }

  clearType = ((nIn & rwCAMERACLEARIMAGE) ? GL_COLOR_BUFFER_BIT : 0) |
              ((nIn & rwCAMERACLEARZ) ? GL_DEPTH_BUFFER_BIT : 0);

  // PC: D3D9's camera clear clears the stencil with the depth
  // (_rwD3D9CameraClear's back buffer path, where there's a stencil buffer)
  if (nIn & (rwCAMERACLEARSTENCIL | rwCAMERACLEARZ)) {
    clearType |= GL_STENCIL_BUFFER_BIT;
  }

  rasParent = camRaster;
  while (rasParent != rasParent->parent) {
    rasParent = rasParent->parent;
  }

  if ((rasParent->width == camRaster->width) &&
      (rasParent->height == camRaster->height) &&
      (rasParent->nOffsetX == camRaster->nOffsetX) &&
      (rasParent->nOffsetY == camRaster->nOffsetY)) {
    clearSubRect = FALSE;
  } else {
    emu_glEnable(GL_SCISSOR_TEST);
    emu_glScissor(camRaster->nOffsetX,
                  _rwOpenGLGetEngineWindowHeight() - camRaster->nOffsetY -
                      camRaster->height,
                  camRaster->width, camRaster->height);
    clearSubRect = TRUE;
  }

  _rwOpenGLGetRenderState(rwRENDERSTATESTENCILENABLE, &stencilOn);
  _rwOpenGLGetRenderState(rwRENDERSTATEZWRITEENABLE, &depthWriteOn);

  if (nIn & rwCAMERACLEARSTENCIL) {
    if (stencilOn) {
      emu_glDisable(GL_STENCIL_TEST);
    }
  }

  if ((nIn & rwCAMERACLEARZ) && !depthWriteOn) {
    renderQueue->QueueCommand(rqEnableDepthWrite);
    {
      const unsigned int send = 1;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();

    emu_glClear(clearType);

    renderQueue->QueueCommand(rqEnableDepthWrite);
    {
      const unsigned int send = 0;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  } else {
    emu_glClear(clearType);
  }

  if (nIn & rwCAMERACLEARSTENCIL) {
    if (stencilOn) {
      emu_glEnable(GL_STENCIL_TEST);
    }
  }

  if (clearSubRect == TRUE) {
    emu_glDisable(GL_SCISSOR_TEST);
  }

  dgGGlobals.curCamera = oldCamera;
  RQRenderTarget::Select(prevTarget, false);

  return TRUE;
}

RwBool _rwOpenGLRasterLock(void *pPixels, void *rasterIn, RwInt32 accessMode) {
  RwUInt8 **cppPixels = (RwUInt8 **)pPixels;
  RwRaster *raster = (RwRaster *)rasterIn;
  RwRaster *rasterParent;
  RwUInt8 mipLevel;

  rasterParent = raster;
  while (rasterParent != rasterParent->parent) {
    rasterParent = rasterParent->parent;
  }

  // RwRasterLock passes the mip level in the lock mode's second byte
  mipLevel = (RwUInt8)((accessMode & 0xFF00) >> 8);

  switch (raster->cType & rwRASTERTYPEMASK) {
  case rwRASTERTYPECAMERA:
    if ((!raster->cpPixels) && (mipLevel == 0)) {
      _rwGlRasterExt *rasParentExt = RASTEREXTFROMRASTER(rasterParent);

      if (rasterParent->cpPixels == NULL) {
        RwInt32 y;
        RwUInt8 *dstPixels;

        // PC: the game's CameraSize (RwCam.cpp) resizes a camera raster by
        // writing its width and height alone, on a mode change or a window's
        // resize, which Android's never does. The stride set at the raster's
        // creation was the old width's: the rows read below at the new width
        // overran this buffer
        // (#4637). D3D9's lock gives the surface's pitch at its current size;
        // this takes the width's
        rasterParent->stride = rasterParent->width * 4;

        // size_t: the sign extensions come before the multiply, and arm64 loads
        // stride first
        rasterParent->cpPixels = (RwUInt8 *)RwDriverMalloc(
            (size_t)rasterParent->stride * rasterParent->height);

        dstPixels = rasterParent->cpPixels;
        for (y = rasterParent->height - 1; y >= 0; y--) {
          emu_glReadPixels(0, y, rasterParent->width, 1, GL_RGBA,
                           GL_UNSIGNED_BYTE, dstPixels);

          // PC: D3D9's back buffer is X8R8G8B8, B, G, R, X in memory (osw.cpp's
          // psGrabScreen reads it so)
          for (RwInt32 x = 0; x < rasterParent->width; x++) {
            RwUInt8 red = dstPixels[x * 4];

            dstPixels[x * 4] = dstPixels[x * 4 + 2];
            dstPixels[x * 4 + 2] = red;
          }

          dstPixels += rasterParent->stride;
        }
      }

      rasParentExt->lockRefCount++;

      if (accessMode & rwRASTERLOCKREAD) {
        raster->privateFlags |= rwRASTERPIXELLOCKEDREAD;
      }

      if (accessMode & rwRASTERLOCKWRITE) {
        raster->privateFlags |= rwRASTERPIXELLOCKEDWRITE;
      }

      raster->cpPixels = rasterParent->cpPixels +
                         (raster->nOffsetY * raster->stride) +
                         (raster->nOffsetX * (raster->depth / 8));

      *cppPixels = raster->cpPixels;

      return TRUE;
    }
    break;

  case rwRASTERTYPENORMAL:
  case rwRASTERTYPETEXTURE:
  case rwRASTERTYPECAMERATEXTURE:
    // PC: as _rwD3D9RasterLock, a lock is of one mip level, at that level's
    // size. A texture keeps its level 0 (rwRASTERMAINTAINCPU), which is what a
    // lock of level 0 returns; for another level it's set aside until the
    // unlock (Android's lock returned level 0's pixels at level 0's size for
    // any level)
    if ((raster->parent == raster) && (raster->cpPixels != NULL) &&
        (mipLevel != 0) &&
        !(raster->privateFlags &
          (rwRASTERPIXELLOCKEDREAD | rwRASTERPIXELLOCKEDWRITE)) &&
        (RASTEREXTFROMRASTER(raster)->keptPixels == NULL)) {
      RASTEREXTFROMRASTER(raster)->keptPixels = raster->cpPixels;
      raster->cpPixels = NULL;
    }

    if (raster->parent == raster) {
      RASTEREXTFROMRASTER(raster)->lockedMipLevel = mipLevel;
    }

    if ((raster->parent == raster) && (raster->cpPixels == NULL)) {
      _rwGlRasterExt *rasExt;
      RwRasterFormat format;
      RwInt32 bytesPerPixel;

      format = (RwRasterFormat)RwRasterGetFormat(raster);

      // PC: D3D9's sizes (_rwD3D9PixelFormatInfo): every 888 is X8R8G8B8, 4
      // bytes, and LUM8 is L8, 1
      if (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) {
        bytesPerPixel = 1;
      } else {
        switch (format & rwRASTERFORMATPIXELFORMATMASK) {
        case rwRASTERFORMAT8888:
        case rwRASTERFORMAT888:
          bytesPerPixel = 4;
          break;
        case rwRASTERFORMAT1555:
        case rwRASTERFORMAT565:
        case rwRASTERFORMAT555:
        case rwRASTERFORMAT4444:
          bytesPerPixel = 2;
          break;
        case rwRASTERFORMATLUM8:
          bytesPerPixel = 1;
          break;
        default:
          RWERROR((E_RW_INVRASTERFORMAT));
          return FALSE;
        }
      }

      raster->originalWidth = raster->width;
      raster->originalHeight = raster->height;
      RwUInt32 originalStride = raster->stride;

      if (!_rwOpenGLDescribeMipLevel(mipLevel, raster->width, raster->height,
                                     bytesPerPixel, &raster->width,
                                     &raster->height, &raster->stride)) {
        RWERROR((E_RW_INVRASTERMIPLEVEL));
        return FALSE;
      }

      if (!OpenGLRasterAllocatePixelsAndPalette(raster, TRUE, FALSE)) {
        raster->width = raster->originalWidth;
        raster->height = raster->originalHeight;
        return FALSE;
      }
    }

    if (raster->cpPixels == NULL) {
      return TRUE;
    }

    raster->originalWidth = raster->width;
    raster->originalHeight = raster->height;

    if (accessMode & rwRASTERLOCKREAD) {
      raster->privateFlags |= rwRASTERPIXELLOCKEDREAD;
    }

    if (accessMode & rwRASTERLOCKWRITE) {
      raster->privateFlags |= rwRASTERPIXELLOCKEDWRITE;
    }

    *cppPixels = raster->cpPixels;

    return TRUE;

  default:
    break;
  }

  return FALSE;
}

RwBool _rwOpenGLRasterUnlock(void *inOut, void *ras, RwInt32 flags) {
  RwRaster *raster = (RwRaster *)ras;
  RwRaster *rasterParent;

  rasterParent = raster;
  while (rasterParent != rasterParent->parent) {
    rasterParent = rasterParent->parent;
  }

  switch (raster->cType & rwRASTERTYPEMASK) {
  case rwRASTERTYPECAMERA:
    if ((rasterParent->cpPixels != NULL) && (raster->cpPixels != NULL)) {
      RwInt32 winHeight = _rwOpenGLGetEngineWindowHeight();
      // unused, as is winHeight's value: the DWARF lists them with no location
      // (the write-back of the pixels to the frame buffer was compiled out)
      RwInt32 starty;
      RwInt32 endy;
      RwUInt8 *srcPixels;
      _rwGlRasterExt *rasParentExt = RASTEREXTFROMRASTER(rasterParent);

      emu_glViewport(0, 0, rasterParent->width, rasterParent->height);

      emu_glMatrixMode(GL_PROJECTION);
      emu_glLoadIdentity();
      emu_glOrtho(0.0, (GLdouble)rasterParent->width, 0.0,
                  (GLdouble)rasterParent->height, -1.0, 1.0);

      emu_glMatrixMode(EMU_MATRIXMODE_VIEW);
      emu_glLoadIdentity();

      emu_glMatrixMode(GL_MODELVIEW);
      emu_glLoadIdentity();

      if (raster != rasterParent) {
        raster->cpPixels = NULL;
      }

      if (--rasParentExt->lockRefCount == 0) {
        RwDriverFree(rasterParent->cpPixels);
        rasterParent->cpPixels = NULL;
      }

      raster->privateFlags &=
          ~(rwRASTERPIXELLOCKEDREAD | rwRASTERPIXELLOCKEDWRITE);
    }
    return TRUE;

  case rwRASTERTYPENORMAL:
  case rwRASTERTYPETEXTURE:
  case rwRASTERTYPECAMERATEXTURE:
    if ((raster->parent == raster) && (raster->cpPixels != NULL)) {
      _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);

      // PC: D3D9's unlock (_rwD3D9RasterUnlock): the locked level's pixels, in
      // D3D9's layout, go to that level of the texture, and after a write of
      // level 0 an automatic mipmap's other levels are made from it
      // (RwTextureRasterGenerateMipmaps). The upload is RGBA 8888
      // (GetRQFormatForRaster), converted into a buffer of its own, and the
      // mips are made from that, so the raster's own pixels, which a texture
      // keeps (rwRASTERMAINTAINCPU), stay as they were written (#4579:
      // Android's mip loop made each level over them, and the clothes builder
      // then read the smallest mip as CJ's skin)
      if (raster->privateFlags & rwRASTERPIXELLOCKEDWRITE) {
        const RwInt32 format = RwRasterGetFormat(raster);
        const RwUInt8 level = rasExt->lockedMipLevel;
        RQTextureFormat f = GetRQFormatForRaster(raster);
        bool makeMips = (format & rwRASTERFORMATAUTOMIPMAP) != 0;
        bool hasMips =
            (format & (rwRASTERFORMATMIPMAP | rwRASTERFORMATAUTOMIPMAP)) != 0;
        RwUInt8 *rgba =
            OpenGLRasterPixelsToRGBA(raster, raster->cpPixels, raster->width,
                                     raster->height, raster->stride);

        if ((rasExt->tex == NULL) || (rasExt->tex->GetFormat() != f) ||
            (rasExt->tex->GetWidth() != (unsigned int)raster->originalWidth) ||
            (rasExt->tex->GetHeight() !=
             (unsigned int)raster->originalHeight)) {
          if ((rasExt->tex != NULL) && (rasExt->rt == NULL)) {
            RQTexture::Delete(rasExt->tex);
          }
          rasExt->tex = RQTexture::Create(f, raster->originalWidth,
                                          raster->originalHeight, hasMips);
          rasExt->tex->SetWrap(WM_Repeat, WM_Repeat);
        }

        if (rgba != NULL) {
          rasExt->tex->UploadMip(level, rgba);

          if (makeMips && level == 0) {
            RwInt32 curWidth = raster->width;
            RwInt32 curHeight = raster->height;
            unsigned int curLevel = 0;
            RwUInt8 *cur = rgba;

            while (curWidth > 1 || curHeight > 1) {
              const RwInt32 nextWidth = (curWidth > 1) ? curWidth >> 1 : 1;
              const RwInt32 nextHeight = (curHeight > 1) ? curHeight >> 1 : 1;
              RwUInt8 *next =
                  (RwUInt8 *)malloc((size_t)nextWidth * nextHeight * 4);

              if (next == NULL) {
                break;
              }
              OpenGLMakeMipRGBA(next, cur, curWidth, curHeight, nextWidth,
                                nextHeight);
              if (cur != rgba) {
                free(cur);
              }
              cur = next;
              curWidth = nextWidth;
              curHeight = nextHeight;
              rasExt->tex->UploadMip(++curLevel, cur);
            }
            if (cur != rgba) {
              free(cur);
            }
          }

          free(rgba);
        }
      }

      // a level other than level 0, or a raster that doesn't keep its pixels:
      // freed, and a texture's kept level 0 back (D3D9's lock is of the surface
      // itself, which the unlock lets go)
      if ((rasExt->lockedMipLevel != 0) ||
          !(raster->privateFlags & rwRASTERMAINTAINCPU)) {
        RwDriverFree(raster->cpPixels);
        raster->cpPixels = rasExt->keptPixels;
        rasExt->keptPixels = NULL;
      }
      rasExt->lockedMipLevel = 0;

      raster->privateFlags &=
          ~(rwRASTERPIXELLOCKEDREAD | rwRASTERPIXELLOCKEDWRITE);
      raster->width = raster->originalWidth;
      raster->height = raster->originalHeight;
      // PC: level 0's stride again (a lock of another level made it that
      // level's)
      if (raster->height != 0) {
        RwInt32 depth = raster->depth;

        raster->stride = (RwRasterGetFormat(raster) &
                          (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8))
                             ? raster->width
                             : raster->width * (depth / 8);
      }
    }
    return TRUE;

  default:
    break;
  }

  return FALSE;
}

// PC: D3D9's palette lock (_rwD3D9RasterLockPalette): a palettised raster's 256
// entries of RwRGBA (D3D9's PALETTEENTRY, red first), which
// _rwOpenGLRasterCreate allocates. The pixels' next unlock uploads them through
// it (D3D9's palettes are the device's, set at the palette's unlock; here the
// texture is RGBA, so a palette written after the pixels takes the pixels' next
// write lock to show). Android's had no palettes
RwBool _rwOpenGLRasterLockPalette(void *pPalette, void *rasterIn,
                                  RwInt32 accessMode) {
  RwRaster *raster = (RwRaster *)rasterIn;

  while (raster != raster->parent) {
    raster = raster->parent;
  }

  if (!(RwRasterGetFormat(raster) &
        (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) ||
      raster->palette == NULL) {
    return FALSE;
  }

  if (accessMode & rwRASTERLOCKWRITE) {
    ((RwRaster *)rasterIn)->privateFlags |=
        rwRASTERPALETTELOCKEDREAD | rwRASTERPALETTELOCKEDWRITE;
  } else {
    ((RwRaster *)rasterIn)->privateFlags |= rwRASTERPALETTELOCKEDREAD;
  }

  *(RwUInt8 **)pPalette = raster->palette;

  return TRUE;
}

RwBool _rwOpenGLRasterUnlockPalette(void *inOut, void *ras, RwInt32 flags) {
  RwRaster *raster = (RwRaster *)ras;

  raster->privateFlags &=
      ~(rwRASTERPALETTELOCKEDREAD | rwRASTERPALETTELOCKEDWRITE);

  return TRUE;
}

RwBool _rwOpenGLRasterGetMipLevels(void *pOut, void *pInOut, RwInt32 nI) {
  RwRaster *raster = (RwRaster *)pInOut;
  RwInt32 *numMipLevels = (RwInt32 *)pOut;

  *numMipLevels = _rwOpenGLDetermineMaxMipLevel(raster->width, raster->height);

  return TRUE;
}

RwBool _rwOpenGLGetRasterFormat(void *inOut, void *ras, RwInt32 flags) {
  RwRaster *raster = (RwRaster *)ras;

  RwInt32 format = flags & rwRASTERFORMATMASK;

  raster->cType = (RwUInt8)(flags & rwRASTERTYPEMASK);
  raster->cFlags = (RwUInt8)(flags & ~rwRASTERTYPEMASK);

  switch (raster->cType) {
  case rwRASTERTYPETEXTURE:
    // PC: D3D9's texture formats and depths (rwD3D9SetRasterFormat,
    // _rwD3D9PixelFormatInfo): 8888 is A8R8G8B8 and 888 X8R8G8B8, both 32 bits
    // (PC's game writes 888 rasters at 4 bytes a pixel: CCustomCarPlateMgr's
    // plates, #4449/#4450), 565, 555, 1555 and 4444 16, LUM8 8, and a palette's
    // indices 8 (PAL4 is made PAL8, as D3D9's _rwD3D9FindCorrectRasterFormat
    // does). Android's took 8888 and 888 only, and tested 888 as a bit mask,
    // which 8888, 565, 4444 and LUM8 also pass (#4579)
    if (!(flags & rwRASTERFORMATPIXELFORMATMASK)) {
      format |= rwRASTERFORMAT8888;
      raster->depth = 32;
    } else if (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) {
      if ((format & rwRASTERFORMATPIXELFORMATMASK) != rwRASTERFORMAT8888 &&
          (format & rwRASTERFORMATPIXELFORMATMASK) != rwRASTERFORMAT888) {
        RWERROR((E_RW_INVRASTERFORMAT));
        return FALSE;
      }
      format = (format & ~rwRASTERFORMATPAL4) | rwRASTERFORMATPAL8;
      raster->depth = 8;
    } else {
      switch (format & rwRASTERFORMATPIXELFORMATMASK) {
      case rwRASTERFORMAT8888:
      case rwRASTERFORMAT888:
        raster->depth = 32;
        break;
      case rwRASTERFORMAT1555:
      case rwRASTERFORMAT565:
      case rwRASTERFORMAT555:
      case rwRASTERFORMAT4444:
        raster->depth = 16;
        break;
      case rwRASTERFORMATLUM8:
        raster->depth = 8;
        break;
      default:
        RWERROR((E_RW_INVRASTERFORMAT));
        return FALSE;
      }
    }
    break;

  // Two identical cases, not one with three labels (the original's lines leave
  // about 50 for them between the texture case's 1052 and the z-buffer case's
  // 1106). Their copies of the format = 8888 block are only tail-merged inside
  // block placement, which then redoes the layout and leaves the z-buffer
  // test's branch as bne to the error (one case gives beq to the 16 block).
  // Which labels go in which copy is unconfirmed: every split matches
  case rwRASTERTYPECAMERATEXTURE:
    // PC D3D9: a camera texture's default format is X8R8G8B8 (d3d9raster.c's
    // rwD3D9GetRasterFormat: 888 at 32 bits, no alpha, where Android's was
    // 8888), so it doesn't turn on blending as a texture (rasExt->alpha 0) and
    // its texture is the render target's, with no alpha (RQES2Texture.cpp's
    // GL_RGB): what's copied into it from the back buffer (CPostEffects' front
    // buffer, basprigl.cpp) samples with an alpha of 1, as D3D9's StretchRect
    // into an X8R8G8B8 surface leaves it. 8888 asked for is still taken
    if (format == rwRASTERFORMATDEFAULT) {
      format = rwRASTERFORMAT888;
    } else if (format != rwRASTERFORMAT8888 && format != rwRASTERFORMAT888) {
      RWERROR((E_RW_INVRASTERFORMAT));
      return FALSE;
    }
    raster->depth = 32;
    break;

  case rwRASTERTYPENORMAL:
  case rwRASTERTYPECAMERA:
    if (format == rwRASTERFORMATDEFAULT) {
      format = rwRASTERFORMAT8888;
    } else if (format != rwRASTERFORMAT8888) {
      RWERROR((E_RW_INVRASTERFORMAT));
      return FALSE;
    }
    raster->depth = 32;
    break;

  case rwRASTERTYPEZBUFFER: {
    RwInt32 zdepth = _rwOpenGLGetEngineZBufferDepth();

    if (format == rwRASTERFORMATDEFAULT) {
      switch (zdepth) {
      case 16:
        format = rwRASTERFORMAT16;
        break;
      case 24:
        format = rwRASTERFORMAT24;
        break;
      case 32:
        format = rwRASTERFORMAT32;
        break;
      default:
        RWERROR((E_RW_INVRASTERFORMAT));
        return FALSE;
      }
    } else {
      // 1123's && at column 52 fits this spelling here (the original's case
      // bodies sit 4 columns further right)
      if (!((format == rwRASTERFORMAT16) && (zdepth == 16))) {
        RWERROR((E_RW_INVRASTERFORMAT));
        return FALSE;
      }
    }

    raster->depth = zdepth;
    break;
  }

  default:
    break;
  }

  raster->cFormat = (RwUInt8)(format >> 8);

  return TRUE;
}

RwUInt32 _rwOpenGLNextPowerOf2(RwUInt32 in) {
  in--;
  in |= in >> 16;
  in |= in >> 8;
  in |= in >> 4;
  in |= in >> 2;
  in |= in >> 1;
  in++;

  return in;
}

void RwRasterSetKeepCPU(bool keep) { keepingCPU = keep; }

RwBool _rwOpenGLRasterCreate(void *inOut, void *ras, RwInt32 flags) {
  RwRaster *raster = (RwRaster *)ras;
  _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);
  RwRasterFormat format;

  if (!_rwOpenGLGetRasterFormat(inOut, ras, flags)) {
    return FALSE;
  }

  format = (RwRasterFormat)RwRasterGetFormat(raster);

  rasExt->rt = NULL;
  raster->cpPixels = NULL;
  rasExt->tex = NULL;
  rasExt->dxtFormat = 0;
  rasExt->cube = 0;
  // PC: D3D9's raster alpha (_rwD3D9PixelFormatInfo's, from the format a raster
  // is created with: 8888, 1555 and 4444 have alpha), which turns on blending
  // when the raster is the texture (barstate.cpp's _rwGLHandleBlend); a TXD's
  // texture takes the TXD's (texcreate.cpp). Android's never set it
  switch (format & rwRASTERFORMATPIXELFORMATMASK) {
  case rwRASTERFORMAT8888:
  case rwRASTERFORMAT1555:
  case rwRASTERFORMAT4444:
    rasExt->alpha = 1;
    break;
  default:
    rasExt->alpha = 0;
    break;
  }
  rasExt->addressModeU = rwTEXTUREADDRESSNATEXTUREADDRESS;
  rasExt->addressModeV = rwTEXTUREADDRESSNATEXTUREADDRESS;
  rasExt->filterMode = rwFILTERNAFILTERMODE;
  rasExt->lockRefCount = 0;
  rasExt->lockedMipLevel = 0;
  rasExt->keptPixels = NULL;

  if ((raster->width != 0) && (raster->height != 0)) {
    switch (raster->cType) {
    case rwRASTERTYPECAMERA:
      raster->depth = 32;
      raster->stride = raster->width * 4;
      break;

    case rwRASTERTYPECAMERATEXTURE:
      rasExt->rt = RQRenderTarget::Create(raster->width, raster->height,
                                          TCT_RGB_565, TDT_LowAcc);
      rasExt->tex = rasExt->rt->GetTexture();
      // fall through
    case rwRASTERTYPENORMAL:
    case rwRASTERTYPETEXTURE:
      // PC: D3D9's (_rwOpenGLGetRasterFormat set the depth): 8888 and 888 4
      // bytes a pixel, 565, 555, 1555 and 4444 2, LUM8 1, and a palette's
      // indices 1 with its 256 RwRGBA entries (D3D9's PALETTEENTRY, red first)
      switch (format & rwRASTERFORMATPIXELFORMATMASK) {
      case rwRASTERFORMAT1555:
      case rwRASTERFORMAT565:
      case rwRASTERFORMAT555:
      case rwRASTERFORMAT4444:
      case rwRASTERFORMATLUM8:
      case rwRASTERFORMAT8888:
      case rwRASTERFORMAT888:
        break;

      default:
        RWERROR((E_RW_INVRASTERFORMAT));
        return FALSE;
      }

      if (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) {
        raster->stride = raster->width;
        if (raster->palette == NULL) {
          raster->palette = (RwUInt8 *)RwDriverMalloc(256 * sizeof(RwRGBA));
          if (raster->palette == NULL) {
            RWERROR((E_RW_NOMEM, 256 * sizeof(RwRGBA)));
            return FALSE;
          }
          memset(raster->palette, 0, 256 * sizeof(RwRGBA));
        }
      } else {
        raster->stride = raster->width * (raster->depth / 8);
      }
      break;

    default:
      break;
    }
  } else {
    raster->cFlags = rwRASTERDONTALLOCATE;
    raster->stride = raster->width * 4;
    if (raster->depth == 0) {
      raster->depth = 32;
    }
  }

  // PC: a texture keeps its pixels, as D3D9's managed ones (rwmbr_pc.h);
  // Android's game asks for it around the clothes builder (RwRasterSetKeepCPU),
  // PC's never does
  if (keepingCPU || raster->cType == rwRASTERTYPETEXTURE) {
    raster->privateFlags |= rwRASTERMAINTAINCPU;
  }

  return TRUE;
}

RwBool _rwOpenGLRasterDestroy(void *inOut, void *ras, RwInt32 flags) {
  _rwGlRasterExt *rasExt;
  RwRaster *raster = (RwRaster *)ras;
  RwRaster *boundRaster;

  rasExt = RASTEREXTFROMRASTER(raster);

  _rwOpenGLGetRenderState(rwRENDERSTATETEXTURERASTER, &boundRaster);
  if (boundRaster == raster) {
    _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, NULL);
  }

  if ((raster->cType == rwRASTERTYPECAMERATEXTURE) && (rasExt->rt != NULL)) {
    RQRenderTarget::Delete(rasExt->rt);
  } else if (rasExt->tex != NULL) {
    RQTexture::Delete(rasExt->tex);
    rasExt->tex = NULL;
  }

  if (raster->parent == raster) {
    if (raster->cpPixels) {
      RwDriverFree(raster->cpPixels);
    }

    // PC: a texture's kept level 0, set aside while another level is locked
    if (rasExt->keptPixels) {
      RwDriverFree(rasExt->keptPixels);
    }

    if (raster->palette) {
      RwDriverFree(raster->palette);
    }
  }

  return TRUE;
}

RwBool _rwOpenGLTextureSetRaster(void *inOut, void *ras, RwInt32 flags) {
  RwTexture *tex = (RwTexture *)inOut;
  RwRaster *rpRas = (RwRaster *)ras;

  tex->raster = rpRas;

  return TRUE;
}

RwBool _rwOpenGLRasterSubRaster(void *subRas, void *rasIn, RwInt32 nIn) {
  RwRaster *subRaster = (RwRaster *)subRas;
  RwRaster *rasterIn = (RwRaster *)rasIn;

  subRaster->stride = rasterIn->stride;
  subRaster->depth = rasterIn->depth;
  subRaster->cType = rasterIn->cType;
  subRaster->cFormat = rasterIn->cFormat;

  if ((subRaster->cType == rwRASTERTYPENORMAL) ||
      (subRaster->cType == rwRASTERTYPETEXTURE)) {
    RwRasterLock(subRaster, 0, rwRASTERLOCKWRITE);
    RwRasterUnlock(subRaster);
  }

  return TRUE;
}

RwBool _rwOpenGLOpen() {
  // PC: the GL context and the render queue, which Android's OS layer starts
  // before RenderWare
  return PortRendererOpen();
}

void _rwOpenGLClose() {
  // PC: the render queue's thread stops before the window layer deletes the GL
  // context (Android's OS layer kills the queue after rsTERMINATE)
  PortRendererClose();
}
