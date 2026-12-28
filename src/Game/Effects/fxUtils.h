// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

// Android's ids are u_native; here they're s_native, as CFileMgr's are
s_native OpenFile(const char *pFilename, const char *pReadString);
// the effects' loaders' line buffer, ReadLine's maxLen. Real name unknown:
// Android has the literal
#define FX_LINE_LENGTH 256 // real name unknown

bool8 ReadLine(s_native id, char *pLine, int32 maxLen);
int32 CloseFile(s_native id);

class FxPrtMult_c {
public:
  float m_red;
  float m_green;
  float m_blue;
  float m_alpha;
  float m_size;
  float m_rot;
  float m_life;
  FxPrtMult_c();
  FxPrtMult_c(float red, float green, float blue, float alpha, float size,
              float rot, float life);
  void SetUp(float red, float green, float blue, float alpha, float size,
             float rot, float life);
};
