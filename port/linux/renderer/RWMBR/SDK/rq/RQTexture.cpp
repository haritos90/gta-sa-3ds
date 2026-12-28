#include "RQTexture.h"
#include "RQRenderTarget.h"
#include "RQVector.h"
#include "RenderQueue.h"
#include <stdlib.h>
#include <string.h>

// defined in DXTTextureSwizzler.cpp
void *ConvertDXTToRaw8888(const void *src, RQTextureFormat format,
                          unsigned int w, unsigned int h);
void *ConvertDXTToRaw16(const void *src, RQTextureFormat format, unsigned int w,
                        unsigned int h);

RQTexture *RQTexture::selected[4];
RQRenderTarget *RQRenderTarget::selected;

void RQTexture::SetAniso(RQAnisoMode withAniso) {
  if (anisoMode != withAniso) {
    anisoMode = withAniso;
    if (RQHasCap(RQC_Aniso)) {
      renderQueue->QueueCommand(rqTextureAniso);
      {
        const RQTexture *send = this;
        renderQueue->QueueData(&send, sizeof(send));
      }
      {
        const unsigned int send = withAniso;
        renderQueue->QueueData(&send, sizeof(send));
      }
      renderQueue->ApplyQueued();
    }
  }
}

void RQTexture::SetWrap(RQWrapMode x, RQWrapMode y) {
  if (xWrap != x || yWrap != y) {
    xWrap = x;
    yWrap = y;
    renderQueue->QueueCommand(rqTextureWrap);
    {
      const RQTexture *send = this;
      renderQueue->QueueData(&send, sizeof(send));
    }
    {
      const unsigned int send = xWrap;
      renderQueue->QueueData(&send, sizeof(send));
    }
    {
      const unsigned int send = yWrap;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
}

void RQTexture::SetMipMode(RQMipMode mode) {
  if (hasMips)
    mode = MM_LinearLinear;
  if (mode != mipMode) {
    mipMode = mode;
    renderQueue->QueueCommand(rqTextureMipMode);
    {
      const RQTexture *send = this;
      renderQueue->QueueData(&send, sizeof(send));
    }
    {
      const unsigned int send = mode;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
}

void RQTexture::GetMipDimensions(unsigned int mipLevel, int &x, int &y) const {
  int sizeX = RQMax((int)(width >> mipLevel), 1);
  int sizeY = RQMax((int)(height >> mipLevel), 1);

  switch (format) {
  case TF_DXT1:
  case TF_DXT1A:
  case TF_DXT3:
  case TF_DXT5:
  case TF_ATC_NoAlpha:
  case TF_ATC_InterpAlpha:
  case TF_ATC_ExplicitAlpha:
  case TF_ETC1:
    x = RQMax(sizeX, 4);
    y = RQMax(sizeY, 4);
    break;
  case TF_PVR_4BPP_RGB:
  case TF_PVR_4BPP_RGBA:
    x = RQMax(sizeX, 8);
    y = RQMax(sizeY, 8);
    break;
  case TF_PVR_2BPP_RGB:
  case TF_PVR_2BPP_RGBA:
    x = RQMax(sizeX, 16);
    y = RQMax(sizeY, 8);
    break;
  default:
    x = sizeX;
    y = sizeY;
    break;
  }
}

unsigned int RQTexture::GetTextureSize(unsigned int w, unsigned int h,
                                       RQTextureFormat format) {
  switch (format) {
  case TF_RGBA_8888:
    return w * h * 4;
  case TF_RGB_888:
    return w * h * 3;
  case TF_RGB_565:
  case TF_RGBA_5551:
  case TF_RGBA_4444:
  case TF_LA_88:
    return w * h * 2;
  case TF_L_8:
    return w * h;
  case TF_DXT1:
  case TF_DXT1A:
  case TF_ATC_NoAlpha:
  case TF_ETC1:
    return RQMax(w, 4u) * RQMax(h, 4u) / 2;
  case TF_DXT3:
  case TF_DXT5:
  case TF_ATC_InterpAlpha:
  case TF_ATC_ExplicitAlpha:
    return RQMax(w, 4u) * RQMax(h, 4u);
  case TF_PVR_2BPP_RGB:
  case TF_PVR_2BPP_RGBA:
    return (RQMax((int)w, 8) * RQMax((int)h, 8) * 2 + 7) / 8;
  case TF_PVR_4BPP_RGB:
  case TF_PVR_4BPP_RGBA:
    return (RQMax((int)w, 8) * RQMax((int)h, 8) * 4 + 7) / 8;
  }
  return 0;
}

unsigned int RQTexture::GetMipOffset(unsigned int w, unsigned int h,
                                     RQTextureFormat format,
                                     unsigned int forMip) {
  int curMip = 0;
  int curSize = 0;
  int curW = w;
  int curH = h;
  while ((unsigned int)curMip < forMip && curW * curH > 1) {
    curW = RQMax((int)(w >> curMip), 1);
    curH = RQMax((int)(h >> curMip), 1);
    curSize += GetTextureSize(curW, curH, format);
    curMip++;
  }
  return curSize;
}

unsigned int RQTexture::GetMipSize(unsigned int mipLevel) const {
  int x, y;
  GetMipDimensions(mipLevel, x, y);
  return GetTextureSize(x, y, format);
}

unsigned int RQTexture::GetNumComponents() const {
  switch (format) {
  case TF_RGBA_8888:
    return 4;
  case TF_RGB_888:
    return 3;
  case TF_RGB_565:
    return 3;
  case TF_RGBA_5551:
    return 4;
  case TF_RGBA_4444:
    return 4;
  case TF_L_8:
    return 1;
  case TF_LA_88:
    return 2;
  case TF_DXT1:
    return 3;
  case TF_DXT1A:
    return 4;
  case TF_DXT3:
    return 4;
  case TF_DXT5:
    return 4;
  case TF_ATC_NoAlpha:
    return 3;
  case TF_ATC_InterpAlpha:
    return 4;
  case TF_ATC_ExplicitAlpha:
    return 4;
  case TF_PVR_2BPP_RGB:
    return 3;
  case TF_PVR_2BPP_RGBA:
    return 4;
  case TF_PVR_4BPP_RGB:
    return 3;
  case TF_PVR_4BPP_RGBA:
    return 4;
  case TF_ETC1:
    return 3;
  }
  return 0;
}

void RQRenderTarget::Viewport(int x, int y, unsigned int width,
                              unsigned int height) {
  renderQueue->QueueCommand(rqTargetViewport);
  {
    const int send = x;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const int send = y;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = width;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = height;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQRenderTarget::Clear(unsigned int flags, float *color, float depth,
                           int stencil) {
  renderQueue->QueueCommand(rqTargetClear);
  {
    const unsigned int send = flags;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const RQVector send = *(RQVector *)color;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const float send = depth;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const int send = stencil;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQTexture::ConvertToRaw32(unsigned char *rawData, unsigned char *srcData,
                               unsigned int w, unsigned int h,
                               RQTextureFormat format) {
  const unsigned int numPixels = w * h;
  switch (format) {
  case TF_RGBA_8888:
    memcpy(rawData, srcData, numPixels * 4);
    break;
  case TF_RGBA_4444:
    for (unsigned int p = 0; p < numPixels; p++, rawData += 4, srcData += 2) {
      rawData[0] = (srcData[0] & 0xf0);
      rawData[1] = (srcData[0] & 0x0f) << 4;
      rawData[2] = (srcData[1] & 0xf0);
      // original bug: alpha comes from the next pixel's first byte (srcData[2];
      // 5551's alpha below too), and the last pixel reads past the source
      rawData[3] = (srcData[2] & 0x0f) << 4;
    }
    break;
  case TF_RGBA_5551:
    // The masks are what decides the vector widths of the vectorized loops (the
    // line table's columns fit these terms); masks that keep the same bits,
    // such as 0xe0 or 0xff before `>> 5`, give the same code.
    for (unsigned int p = 0; p < numPixels; p++, rawData += 4, srcData += 2) {
      rawData[0] = (srcData[0] & 0xf8) | ((srcData[0] & 0xe0) >> 5);
      rawData[1] = ((srcData[0] & 0x07) << 5) | ((srcData[1] & 0xc0) >> 3) |
                   (srcData[0] & 0x07);
      rawData[2] = ((srcData[1] & 0x3e) << 2) | ((srcData[1] & 0x38) >> 3);
      rawData[3] = (srcData[2] & 0x01) *
                   0xff; // original bug: the next pixel's byte, as for 4444
    }
    break;
  case TF_RGB_565:
    for (unsigned int p = 0; p < numPixels; p++, rawData += 4, srcData += 2) {
      rawData[0] = (srcData[0] & 0xf8) | ((srcData[0] & 0xe0) >> 5);
      rawData[1] = ((srcData[0] & 0x07) << 5) | ((srcData[1] & 0xe0) >> 3) |
                   ((srcData[0] & 0x07) >> 1);
      rawData[2] = ((srcData[1] & 0x1f) << 3) | ((srcData[1] & 0x1f) >> 2);
      rawData[3] = 0xff;
    }
    break;
  case TF_RGB_888:
    for (unsigned int p = 0; p < numPixels; p++, rawData += 4, srcData += 3) {
      rawData[0] = srcData[0];
      rawData[1] = srcData[1];
      rawData[2] = srcData[2];
      rawData[3] = 0xff;
    }
    break;
  case TF_DXT1:
  case TF_DXT1A:
  case TF_DXT3:
  case TF_DXT5: {
    void *toFree = ConvertDXTToRaw8888(srcData, format, w, h);
    memcpy(rawData, toFree, numPixels * 4);
    free(toFree);
    break;
  }
  default:
    break;
  }
}

void RQTexture::ConvertToRaw16(unsigned char *rawData, unsigned char *srcData,
                               unsigned int w, unsigned int h,
                               RQTextureFormat format) {
  const unsigned int numPixels = w * h;
  unsigned short *rawDest = (unsigned short *)rawData;
  switch (format) {
  case TF_RGBA_8888:
    for (unsigned int p = 0; p < numPixels; p++, srcData += 4) {
      *rawDest++ = ((srcData[0] & 0xf0) << 8) | ((srcData[1] & 0xf0) << 4) |
                   (srcData[2] & 0xf0) | (srcData[3] >> 4);
    }
    break;
  case TF_RGB_888:
    for (unsigned int p = 0; p < numPixels; p++, srcData += 3) {
      *rawDest++ = ((srcData[0] & 0xf8) << 8) | ((srcData[1] & 0xfc) << 3) |
                   (srcData[2] >> 3);
    }
    break;
  case TF_RGB_565:
  case TF_RGBA_5551:
  case TF_RGBA_4444:
    memcpy(rawData, srcData, numPixels * 2);
    break;
  case TF_DXT1:
  case TF_DXT1A:
  case TF_DXT3:
  case TF_DXT5: {
    void *toFree = ConvertDXTToRaw16(srcData, format, w, h);
    memcpy(rawData, toFree, numPixels * 2);
    free(toFree);
    break;
  }
  default:
    break;
  }
}
