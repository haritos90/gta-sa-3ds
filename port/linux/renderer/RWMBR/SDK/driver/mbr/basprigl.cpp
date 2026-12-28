#include <stdlib.h>
#include <string.h>

#include "../../gl2toes2/emuinternal.h"
#include "../../os/mbr/ostypes.h"
#include "../../rq/RQRenderTarget.h" // PC: the camera texture's render target (OpenGLCopyCameraToTexture)
#include "../../rq/RQTexture.h"
#include "../../rq/RenderQueue.h"
#include "../../src/baraster.h"
#include "../../src/plcore/batypes.h"
#include "baintogl.h"

// OpenGL constants the emulation takes (not in stubbedgl.h yet)
#define GL_QUADS 0x0007
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_DEPTH_TEST 0x0B71
#define GL_SCISSOR_TEST 0x0C11
#define GL_COLOR_CLEAR_VALUE 0x0C22
#define GL_TEXTURE_2D 0x0DE1

// defined in gl2toes2 (EmuImmRendering.cpp, EmuRenderState.cpp,
// EmuRenderTarget.cpp)
void emu_glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void emu_glTexCoord2f(GLfloat s, GLfloat t);
void emu_glVertex2f(GLfloat x, GLfloat y);
void emu_glGetFloatv(GLenum pname, GLfloat *params);
void emu_glViewport(GLint x, GLint y, GLint width, GLint height);
void emu_glClear(GLuint mask);
void emu_glClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void emu_glScissor(GLint x, GLint y, GLint width, GLint height);
// defined in baintogl.cpp
RwUInt32 _rwOpenGLNextPowerOf2(RwUInt32 value);
// defined in bawines2.cpp
RwInt32 _rwOpenGLGetEngineWindowHeight();
// defined in baintogl.cpp
RQTextureFormat GetRQFormatForRaster(RwRaster *raster);
// PC: defined in renderer/glue/rwmbr_os.cpp
bool PortRendererCanBlit();

static RwRaster *CurrRasterTarget;

static RwBool OpenGLLockAndCopyRasters(RwRaster *srcRaster, RwRect *dstRect,
                                       RwBool scaled, RwBool ignoreAlpha) {
  RwRaster *dstRaster;
  RwRaster *parentSrcRaster;
  RwRaster *parentDstRaster;
  RwUInt8 *srcPixelData;
  RwUInt8 *dstPixelData;
  RwRasterFormat srcRasterFormat;
  RwRasterFormat dstRasterFormat;
  RwBool success;
  RwBool rasterPaletted;
  RwUInt8 *dstPaletteData;
  RwUInt8 *srcPaletteData;
  RwUInt32 copyRows; // PC: the copy's clip, below
  size_t copyBytes;

  dstRaster = CurrRasterTarget;

  parentDstRaster = dstRaster;
  while (parentDstRaster != parentDstRaster->parent) {
    parentDstRaster = parentDstRaster->parent;
  }

  parentSrcRaster = srcRaster;
  while (parentSrcRaster != parentSrcRaster->parent) {
    parentSrcRaster = parentSrcRaster->parent;
  }

  srcRasterFormat = (RwRasterFormat)(RwRasterGetFormat(srcRaster) &
                                     (rwRASTERFORMATPIXELFORMATMASK |
                                      rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8));
  dstRasterFormat = (RwRasterFormat)(RwRasterGetFormat(dstRaster) &
                                     (rwRASTERFORMATPIXELFORMATMASK |
                                      rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8));

  // PC D3D9: the 8888 camera into an X8R8G8B8 camera texture (PC's default for
  // one, baintogl.cpp) is taken too, as D3D9's StretchRect converts; both are 4
  // bytes a pixel, and the X byte is set to 255 below
  if (srcRasterFormat != dstRasterFormat &&
      !(srcRasterFormat == rwRASTERFORMAT8888 &&
        dstRasterFormat == rwRASTERFORMAT888 && dstRaster->depth == 32)) {
    return FALSE;
  }

  // a raster already locked is read or written where its lock put it (the
  // pointers were left NULL, and copied through)
  dstPixelData = parentDstRaster->cpPixels;
  if (!(parentDstRaster->privateFlags & rwRASTERPIXELLOCKEDWRITE)) {
    dstPixelData = RwRasterLock(parentDstRaster, 0, rwRASTERLOCKWRITE);
    if (dstPixelData == nullptr) {
      return FALSE;
    }
  }

  srcPixelData = parentSrcRaster->cpPixels;
  if (!(parentSrcRaster->privateFlags & rwRASTERPIXELLOCKEDREAD)) {
    srcPixelData = RwRasterLock(parentSrcRaster, 0, rwRASTERLOCKREAD);
    if (srcPixelData == nullptr) {
      RwRasterUnlock(parentDstRaster);
      return FALSE;
    }
  }

  rasterPaletted = dstRasterFormat & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8);

  if (rasterPaletted) {
    dstPaletteData = RwRasterLockPalette(parentDstRaster, rwRASTERLOCKWRITE);
    if (dstPaletteData == nullptr) {
      RwRasterUnlock(parentDstRaster);
      RwRasterUnlock(parentSrcRaster);
      return FALSE;
    }

    srcPaletteData = RwRasterLockPalette(parentSrcRaster, rwRASTERLOCKREAD);
    if (srcPaletteData == nullptr) {
      RwRasterUnlockPalette(parentDstRaster);
      RwRasterUnlock(parentDstRaster);
      RwRasterUnlock(parentSrcRaster);
      return FALSE;
    }
  }

  // PC: the copy is clipped to the destination's parent. The game's
  // CPostEffects::Render copies the camera raster into its front buffer, a
  // camera texture sized to the screen when SetupBackBufferVertex last ran; the
  // game's CameraSize grows the camera on a mode change or a window's resize,
  // and the rows past the front buffer overran it
  // (#4637). D3D9's copy is the device's, which clips; Android's camera never
  // changes size
  {
    RwInt32 bytesPerPixel = parentDstRaster->stride / parentDstRaster->width;
    RwInt32 rows = parentDstRaster->height - srcRaster->nOffsetY;
    RwInt32 bytes =
        (parentDstRaster->width - srcRaster->nOffsetX) * bytesPerPixel;

    if (rows > srcRaster->height)
      rows = srcRaster->height;
    if (bytes > srcRaster->stride)
      bytes = srcRaster->stride;
    copyRows = rows > 0 ? (RwUInt32)rows : 0;
    copyBytes = bytes > 0 ? (size_t)bytes : 0;
  }

  // Both copies place the source at its own raster's offset in the
  // destination's parent: dstRect isn't used
  switch (srcRasterFormat) {
  case rwRASTERFORMAT888: {
    RwUInt8 *srcPixels;
    RwUInt8 *dstPixels;
    RwUInt32 y;

    srcPixels = srcPixelData;
    dstPixels = dstPixelData + parentDstRaster->stride * srcRaster->nOffsetY +
                (parentDstRaster->stride / parentDstRaster->width) *
                    srcRaster->nOffsetX;

    for (y = 0; y < copyRows; y++) {
      memcpy(dstPixels, srcPixels, copyBytes);

      srcPixels += parentSrcRaster->stride;
      dstPixels += parentDstRaster->stride;
    }

    success = TRUE;
    break;
  }

  case rwRASTERFORMAT8888: {
    RwUInt8 *srcPixels;
    RwUInt8 *dstPixels;
    RwUInt32 y;

    srcPixels = srcPixelData;
    dstPixels = dstPixelData + parentDstRaster->stride * srcRaster->nOffsetY +
                (parentDstRaster->stride / parentDstRaster->width) *
                    srcRaster->nOffsetX;

    for (y = 0; y < copyRows; y++) {
      memcpy(dstPixels, srcPixels, copyBytes);
      // PC D3D9: X8R8G8B8 has no alpha: its X byte reads as 1 (the texture is
      // stored as 8888)
      if (dstRasterFormat == rwRASTERFORMAT888) {
        for (size_t x = 3; x < copyBytes; x += 4) {
          dstPixels[x] = 255;
        }
      }

      srcPixels += parentSrcRaster->stride;
      dstPixels += parentDstRaster->stride;
    }

    success = TRUE;
    break;
  }

  default:
    success = FALSE;
    break;
  }

  if (rasterPaletted) {
    RwRasterUnlockPalette(parentSrcRaster);
    RwRasterUnlockPalette(parentDstRaster);
  }

  RwRasterUnlock(parentSrcRaster);
  RwRasterUnlock(parentDstRaster);

  return success;
}

// PC: the camera (the back buffer) into a texture on the GPU, where
// OpenGLLockAndCopyRasters reads it back a row at a time (each row a flush of
// the render queue) and uploads the texture again: CPostEffects::Render does it
// every frame, and on the CPU it held the game to a few frames a second
// (#4645). D3D9's copy is the device's. The same pixels as
// OpenGLLockAndCopyRasters: the formats must match, the rows and columns
// clipped to the destination's parent, the source's parent from its top row
// placed at the source's offset, and the texture's first row the top one (the
// camera's rows were read bottom up). FALSE where it can't (no
// glBlitFramebuffer, the destination locked), for the copy on the CPU
static RwBool OpenGLCopyCameraToTexture(RwRaster *srcRaster) {
  RwRaster *dstRaster = CurrRasterTarget;
  RwRaster *parentDstRaster = dstRaster;
  RwRaster *parentSrcRaster = srcRaster;
  _rwGlRasterExt *dstExt;
  RQTextureFormat format;
  RwInt32 rows, columns;
  int rect[8];

  if (!PortRendererCanBlit()) {
    return FALSE;
  }
  while (parentDstRaster != parentDstRaster->parent) {
    parentDstRaster = parentDstRaster->parent;
  }
  while (parentSrcRaster != parentSrcRaster->parent) {
    parentSrcRaster = parentSrcRaster->parent;
  }
  // PC D3D9: a camera texture takes the copy into its render target's texture
  // whatever their formats (the camera is 8888, the camera texture X8R8G8B8
  // since it's PC's default, baintogl.cpp), as D3D9's StretchRect converts; any
  // other destination's format must match, as the CPU copy needs
  const RwBool intoTarget =
      (parentDstRaster->cType == rwRASTERTYPECAMERATEXTURE) &&
      (RASTEREXTFROMRASTER(parentDstRaster)->rt != nullptr) &&
      (parentDstRaster->depth == 32) && (srcRaster->depth == 32);
  if ((!intoTarget &&
       (RwRasterGetFormat(srcRaster) &
        (rwRASTERFORMATPIXELFORMATMASK | rwRASTERFORMATPAL4 |
         rwRASTERFORMATPAL8)) != (RwRasterGetFormat(dstRaster) &
                                  (rwRASTERFORMATPIXELFORMATMASK |
                                   rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8))) ||
      (RwRasterGetFormat(dstRaster) &
       (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) ||
      (parentDstRaster->privateFlags &
       (rwRASTERPIXELLOCKEDREAD | rwRASTERPIXELLOCKEDWRITE)) ||
      parentDstRaster->cpPixels != nullptr) {
    return FALSE;
  }

  rows = parentDstRaster->height - srcRaster->nOffsetY;
  columns = parentDstRaster->width - srcRaster->nOffsetX;
  if (rows > srcRaster->height)
    rows = srcRaster->height;
  // the camera's width, not its stride: the game's CameraSize changes a
  // camera's width and height on a mode change and leaves the stride as it was
  // made (the lock sets it, baintogl.cpp), so a camera grown past its first
  // mode was copied only as wide as that (#4719)
  if (columns > srcRaster->width)
    columns = srcRaster->width;
  if (rows <= 0 || columns <= 0 || rows > parentSrcRaster->height) {
    return TRUE;
  }

  // the render target's texture (GL_RGB: its alpha samples as 1, D3D9's
  // X8R8G8B8), or the texture the unlock would make (_rwOpenGLRasterUnlock),
  // made once with no pixels
  dstExt = RASTEREXTFROMRASTER(parentDstRaster);
  format = GetRQFormatForRaster(parentDstRaster);
  if (intoTarget) {
    dstExt->tex = dstExt->rt->GetTexture();
  } else if ((dstExt->tex == nullptr) || (dstExt->tex->GetFormat() != format)) {
    void *pixels =
        calloc(1, RQTexture::GetTextureSize(parentDstRaster->width,
                                            parentDstRaster->height, format));

    if (pixels == nullptr) {
      return FALSE;
    }
    dstExt->tex = RQTexture::Create(format, parentDstRaster->width,
                                    parentDstRaster->height, false);
    dstExt->tex->SetWrap(WM_Repeat, WM_Repeat);
    dstExt->tex->UploadMip(0, pixels);
    free(pixels);
  }

  rect[0] = 0;
  rect[1] = parentSrcRaster->height - rows;
  rect[2] = columns;
  rect[3] = parentSrcRaster->height;
  rect[4] = srcRaster->nOffsetX;
  rect[5] = srcRaster->nOffsetY + rows;
  rect[6] = srcRaster->nOffsetX + columns;
  rect[7] = srcRaster->nOffsetY;
  RQTexture::CopyFromBackBuffer(dstExt->tex, rect);

  return TRUE;
}

static RwBool OpenGLRasterRenderAsTexturedQuad(RwRaster *srcRaster,
                                               RwRect *dstRect, RwBool scaled,
                                               RwBool ignoreAlpha) {
  GLfloat yorig, ydelta, xdelta, xorig, blity, blitx, blitw, blith;

  GLfloat parActualHeight, parActualWidth;

  _rwGlRasterExt *rasExt;

  RwUInt32 twoN;

  RwRaster *dstRaster;

  RwRaster *srcRasParent;

  srcRasParent = srcRaster;
  while (srcRasParent != srcRasParent->parent) {
    srcRasParent = srcRasParent->parent;
  }

  twoN = _rwOpenGLNextPowerOf2(srcRasParent->width);
  parActualWidth = (GLfloat)twoN;
  twoN = _rwOpenGLNextPowerOf2(srcRasParent->height);
  parActualHeight = (GLfloat)twoN;
  xorig = (GLfloat)srcRaster->nOffsetX / parActualWidth;
  yorig = (GLfloat)srcRaster->nOffsetY / parActualHeight;
  xdelta = (GLfloat)srcRaster->width / parActualWidth;
  ydelta = (GLfloat)srcRaster->height / parActualHeight;

  dstRaster = CurrRasterTarget;

  blitx = (GLfloat)dstRect->x / (GLfloat)dstRaster->width * 2.0f - 1.0f;
  blity = -((GLfloat)dstRect->y / (GLfloat)dstRaster->height * 2.0f - 1.0f);

  if (scaled) {
    blitw = (GLfloat)(dstRect->w * 2) / (GLfloat)dstRaster->width;
    blith = -(GLfloat)(dstRect->h * 2) / (GLfloat)dstRaster->height;
  } else {
    blitw = (GLfloat)(srcRaster->width * 2) / (GLfloat)dstRaster->width;
    blith = -(GLfloat)(srcRaster->height * 2) / (GLfloat)dstRaster->height;
  }

  emu_glMatrixMode(GL_PROJECTION);
  emu_glLoadIdentity();
  emu_glMatrixMode(EMU_MATRIXMODE_VIEW);
  emu_glLoadIdentity();
  emu_glMatrixMode(GL_MODELVIEW);
  emu_glLoadIdentity();

  rasExt = RASTEREXTFROMRASTER(srcRasParent);
  emu_glEnable(GL_TEXTURE_2D);

  rasExt->tex->Select(0);

  renderQueue->QueueCommand(rqEnableDepthWrite);
  {
    const unsigned int send = 0;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();

  emu_glDisable(GL_DEPTH_TEST);

  renderQueue->QueueCommand(rqEnableBlend);
  if (ignoreAlpha) {
    {
      const unsigned int send = 0;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  } else {
    {
      const unsigned int send = 1;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();

    renderQueue->QueueCommand(rqBlendFunc);
    {
      const unsigned int send = RBF_SrcAlpha;
      renderQueue->QueueData(&send, sizeof(send));
    }
    {
      const unsigned int send = RBF_InvSrcAlpha;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }

  emu_glBegin(GL_QUADS);
  emu_glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

  emu_glTexCoord2f(xorig, yorig);
  emu_glVertex2f(blitx, blity);

  emu_glTexCoord2f(xorig, yorig + ydelta);
  emu_glVertex2f(blitx, blity + blith);

  emu_glTexCoord2f(xorig + xdelta, yorig + ydelta);
  emu_glVertex2f(blitx + blitw, blity + blith);

  emu_glTexCoord2f(xorig + xdelta, yorig);
  emu_glVertex2f(blitx + blitw, blity);

  emu_glEnd();

  return TRUE;
}

static RwBool OpenGLRasterRenderFunc(RwRaster *srcRaster, RwRect *dstRect,
                                     RwBool scaled, RwBool ignoreAlpha) {
  RwRaster *dstRaster = CurrRasterTarget;
  RwRaster *dstParentRaster;
  RwBool renderToSubRaster = FALSE;
  RwBool success = FALSE;
  GLint savedViewport[4] = {0, 0, 0, 0};

  dstParentRaster = dstRaster;
  while (dstParentRaster != dstParentRaster->parent) {
    dstParentRaster = dstParentRaster->parent;
  }

  if ((dstParentRaster->width == dstRaster->width) &&
      (dstParentRaster->height == dstRaster->height) &&
      (dstParentRaster->nOffsetX == dstRaster->nOffsetX) &&
      (dstParentRaster->nOffsetY == dstRaster->nOffsetY)) {
    renderToSubRaster = FALSE;
  } else {
    renderToSubRaster = TRUE;
  }

  switch (dstRaster->cType) {
  case rwRASTERTYPECAMERA:
    switch (srcRaster->cType) {
    case rwRASTERTYPECAMERA:
      success =
          OpenGLLockAndCopyRasters(srcRaster, dstRect, scaled, ignoreAlpha);
      break;

    case rwRASTERTYPENORMAL:
    case rwRASTERTYPETEXTURE:
    case rwRASTERTYPECAMERATEXTURE:
      success = OpenGLRasterRenderAsTexturedQuad(srcRaster, dstRect, scaled,
                                                 ignoreAlpha);
      break;

    default:
      success = FALSE;
      break;
    }
    break;

  case rwRASTERTYPENORMAL:
  case rwRASTERTYPETEXTURE:
  case rwRASTERTYPECAMERATEXTURE:
    // PC: from the camera on the GPU where it can (OpenGLCopyCameraToTexture)
    if (srcRaster->cType == rwRASTERTYPECAMERA &&
        OpenGLCopyCameraToTexture(srcRaster)) {
      success = TRUE;
      break;
    }
    success = OpenGLLockAndCopyRasters(srcRaster, dstRect, scaled, ignoreAlpha);
    break;

  default:
    success = FALSE;
    break;
  }

  if (renderToSubRaster) {
    // original bug: savedViewport is never filled in (nothing here reads the
    // viewport), so this restores an empty one
    emu_glViewport(savedViewport[0], savedViewport[1], savedViewport[2],
                   savedViewport[3]);
    emu_glDisable(GL_SCISSOR_TEST);
  }

  return success;
}

RwBool _rwOpenGLRasterRenderScaled(void *raster, void *rect, RwInt32 flags) {
  RwRasterFormat format;
  RwBool ignoreAlpha;

  format = (RwRasterFormat)(RwRasterGetFormat((RwRaster *)raster) &
                            rwRASTERFORMATPIXELFORMATMASK);
  ignoreAlpha = (format == rwRASTERFORMAT888);

  return OpenGLRasterRenderFunc((RwRaster *)raster, (RwRect *)rect, TRUE,
                                ignoreAlpha);
}

RwBool _rwOpenGLRasterRender(void *raster, void *rect, RwInt32 flags) {
  RwRasterFormat format;
  RwBool ignoreAlpha;

  format = (RwRasterFormat)(RwRasterGetFormat((RwRaster *)raster) &
                            rwRASTERFORMATPIXELFORMATMASK);
  ignoreAlpha = (format == rwRASTERFORMAT888);

  return OpenGLRasterRenderFunc((RwRaster *)raster, (RwRect *)rect, FALSE,
                                ignoreAlpha);
}

RwBool _rwOpenGLRasterRenderFast(void *raster, void *rect, RwInt32 flags) {
  return OpenGLRasterRenderFunc((RwRaster *)raster, (RwRect *)rect, FALSE,
                                TRUE);
}

RwBool _rwOpenGLRasterClearRect(void *inOut, void *rectangle, RwInt32 value) {
  RwRaster *raster = CurrRasterTarget;
  RwRect rect = *(RwRect *)rectangle;

  switch (raster->cType) {
  case rwRASTERTYPEZBUFFER:
  case rwRASTERTYPECAMERA:
    if (raster->cpPixels != nullptr) {
      return FALSE;
    }

    emu_glEnable(GL_SCISSOR_TEST);
    emu_glScissor(rect.x, _rwOpenGLGetEngineWindowHeight() - (rect.y + rect.h),
                  rect.w, rect.h);

    if (raster->cType == rwRASTERTYPECAMERA) {
      GLfloat savedCol[4];

      emu_glGetFloatv(GL_COLOR_CLEAR_VALUE, savedCol);
      // PC: the value is RwRGBAToPixel's for the camera's format, D3D9's
      // A8R8G8B8 word (_rwD3D9RGBToPixel)
      emu_glClearColor((RwReal)((value >> 16) & 0xFF) * (1.0f / 255.0f),
                       (RwReal)((value >> 8) & 0xFF) * (1.0f / 255.0f),
                       (RwReal)((value) & 0xFF) * (1.0f / 255.0f),
                       (RwReal)((value >> 24) & 0xFF) * (1.0f / 255.0f));

      emu_glClear(GL_COLOR_BUFFER_BIT);

      emu_glClearColor(savedCol[0], savedCol[1], savedCol[2], savedCol[3]);
    } else {
      renderQueue->QueueCommand(rqEnableDepthWrite);
      {
        const unsigned int send = 1;
        renderQueue->QueueData(&send, sizeof(send));
      }
      renderQueue->ApplyQueued();

      emu_glClear(GL_DEPTH_BUFFER_BIT);
    }

    emu_glDisable(GL_SCISSOR_TEST);
    break;

  case rwRASTERTYPENORMAL:
  case rwRASTERTYPETEXTURE:
  case rwRASTERTYPECAMERATEXTURE: {
    RwUInt8 *rasterData;
    RwInt32 format;

    format = RwRasterGetFormat(raster);

    if (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) {
      return FALSE;
    }

    rasterData = RwRasterLock(raster, 0, rwRASTERLOCKWRITE);
    if (rasterData == nullptr) {
      return FALSE;
    }

    {
      RwInt32 x;
      RwInt32 y;
      RwUInt32 stride = raster->stride;

      rasterData += rect.y * stride;

      // PC: the value is RwRGBAToPixel's for the raster's format, a pixel in
      // D3D9's layout
      // (_rwD3D9RGBToPixel), stored at the raster's depth as D3D9's clear of a
      // locked surface would
      for (y = 0; y < rect.h; y++) {
        for (x = rect.x; x < rect.x + rect.w; x++) {
          switch (raster->depth) {
          case 8:
            rasterData[x] = (RwUInt8)value;
            break;
          case 16:
            ((RwUInt16 *)rasterData)[x] = (RwUInt16)value;
            break;
          default:
            ((RwUInt32 *)rasterData)[x] = (RwUInt32)value;
            break;
          }
        }

        rasterData += stride;
      }
    }

    RwRasterUnlock(raster);
    break;
  }

  default:
    return FALSE;
  }

  return TRUE;
}

RwBool _rwOpenGLRasterClear(void *inOut, void *in, RwInt32 value) {
  RwRaster *raster = CurrRasterTarget;
  RwRect area;

  area.x = 0;
  area.y = 0;
  area.w = raster->width;
  area.h = raster->height;

  return _rwOpenGLRasterClearRect(inOut, &area, value);
}

RwBool _rwOpenGLSetRasterContext(void *inOut, void *ras, RwInt32 flags) {
  RwRaster *raster = (RwRaster *)ras;

  CurrRasterTarget = raster;

  return TRUE;
}
