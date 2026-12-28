#include "../Core/Directory.h"
#include "../Core/FileMgr.h"
#include "../Core/Pad.h"
#include "../Core/Timer.h"
#include "../Core/dma.h"
#include "../Effects/fx.h"
#include "../FrontEnd/loadingscreen.h"
#include "../Maths/Rect.h"
#include "../Renderer/color.h"
#include "../Renderer/font.h"
#include "../Renderer/sprite2d.h"
#include "../Text/text.h"
#include "../skeleton/skeleton.h"
#include <rpanisot.h>
#include <rwcore.h>
#ifndef PLATFORM_3DS
// #5949: the PS2's native textures
#include "../../RenderWare/driver/sky2/skytexread.h"
#endif
// the original's file works out Camera.h's constants at startup (8556a0, #383)
#include "../Core/Camera.h"

// gGameState and MessageLoop
#include "../win/osw.h"
// DoRWStuffStartOfFrame, DoRWStuffEndOfFrame (PC's takes nothing, where
// Android's takes a bool) and LoadingScreen
#include "../Core/Main.h"
#include "handy.h"
#ifdef PLATFORM_3DS
#include "repeatable_3ds.h"
#include "stream_counters_3ds.h"
#endif

// The numbers left bare in this file (#4452): ConvertingTexturesScreen's layout
// on the 640 x 448 screen (the bar, the box and the text, scaled by
// HUD_STRETCH_X/Y), its CRGBA colours and font scale, and
// DoRWStuffStartOfFrame's full alpha, written as literals by Android's
// TxdLoad.cpp too; CreateTxdImageForVideoCard's sizes are explained there

using rwStreamTexDictionary = struct _rwStreamTexDictionary;

struct _rwStreamTexDictionary {
  RwUInt16 numTextures; // 0x0
  RwUInt16 deviceId;    // 0x2
};

// Android's, defined the other way round: the original's .bss (c87fe8-c88000)
// has them in Android's order, and the precompiled header lays out the last
// defined first labelled anisotropySupported: PC's counterpart of Android's
// CheckAniso (isAnisotropySupported, 0x746940) sets it from the D3D9 caps
bool AnisoAvailable;
int32 rasNumLoaded;
float rasLoadTime;
int32 texNumLoaded;
float texLoadTime;

static int32 numberTextures = -1;
static int32 streamPosition;

RwTexture *destroyTexture(RwTexture *pTexture, void *data) {
  RwTextureDestroy(pTexture);

  return nullptr;
}

RwTexture *RwTextureGtaStreamRead(RwStream *stream) {
  RwUInt32 size, version;
  RwTexture *pTexture;

  if (!RwStreamFindChunk(stream, rwID_TEXTURENATIVE, &size, &version)) {
    return nullptr;
  }

  float t = CTimer::GetCurrentTimeInCycles() /
            (float)CTimer::GetCyclesPerMillisecond();

#ifdef PLATFORM_3DS
  if (!RWSRCGLOBAL(stdFunc[rwSTANDARDNATIVETEXTUREREAD])(stream, &pTexture,
                                                         size)) {
    return nullptr;
  }
#else
  // #5949: a PS2 texture (the player's own PS2 gta3.img) is read here for
  // every renderer; the others are the renderer's own
  if (_rwSkyNativeTextureIsNext(stream)
          ? !_rwSkyNativeTextureRead(stream, &pTexture)
          : !RWSRCGLOBAL(stdFunc[rwSTANDARDNATIVETEXTUREREAD])(
                stream, &pTexture, size)) {
    return nullptr;
  }
#endif

  if (gGameState == 8) // GameState.h's GS_INIT_PLAYING_GAME (a header this unit
                       // doesn't include)
  {
    t = CTimer::GetCurrentTimeInCycles() /
            (float)CTimer::GetCyclesPerMillisecond() -
        t;
    texLoadTime = (texLoadTime * texNumLoaded + t) / (texNumLoaded + 1);
    texNumLoaded++;
  }

  // PC's returns early here, where Android's wraps the filter mode in if
  // (pTexture), and sets the anisotropy too
  if (!pTexture) {
    return nullptr;
  }

  uint32 texFilterMode = RwTextureGetFilterMode(pTexture);

  if (texFilterMode == rwFILTERNEAREST) {
    RwTextureSetFilterMode(pTexture, rwFILTERLINEAR);
  } else if (texFilterMode == rwFILTERMIPNEAREST) {
    RwTextureSetFilterMode(pTexture, rwFILTERMIPLINEAR);
  }

  if (AnisoAvailable) {
    if (RpAnisotTextureGetMaxAnisotropy(pTexture) >= 1 &&
        g_fx.GetFxQuality() >= FX_QUALITY_HIGH) {
      RpAnisotTextureSetMaxAnisotropy(pTexture,
                                      RpAnisotGetMaxSupportedMaxAnisotropy());
    }
  }

  return pTexture;
}

RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *pStream) {
  RwUInt32 size, version;
  rwStreamTexDictionary binTexDict;
  RwTexDictionary *texDict;

  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return nullptr;
  }

  if (RwStreamRead(pStream, &binTexDict, size) != size) {
    return nullptr;
  }

  texDict = RwTexDictionaryCreate();
  if (!texDict) {
    return nullptr;
  }

  while (binTexDict.numTextures--) {
    RwTexture *pTexture = RwTextureGtaStreamRead(pStream);

    if (!pTexture) {
      RwTexDictionaryForAllTextures(texDict, destroyTexture, nullptr);
      RwTexDictionaryDestroy(texDict);
      return nullptr;
    }

    RwTexDictionaryAddTexture(texDict, pTexture);
  }

  return texDict;
}

RwTexDictionary *RwTexDictionaryGtaStreamRead1(RwStream *pStream) {
  RwUInt32 size, version;
  rwStreamTexDictionary binTexDict;
  RwTexDictionary *texDict;

  numberTextures = 0;

  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return nullptr;
  }

  if (RwStreamRead(pStream, &binTexDict, size) != size) {
    return nullptr;
  }

  texDict = RwTexDictionaryCreate();
  if (!texDict) {
    return nullptr;
  }

  numberTextures = binTexDict.numTextures / 2;

  while (binTexDict.numTextures > numberTextures) {
    RwTexture *pTexture = RwTextureGtaStreamRead(pStream);

    if (!pTexture) {
      RwTexDictionaryForAllTextures(texDict, destroyTexture, nullptr);
      RwTexDictionaryDestroy(texDict);
      return nullptr;
    }

    RwTexDictionaryAddTexture(texDict, pTexture);
    binTexDict.numTextures--;
  }

  numberTextures = binTexDict.numTextures;
  streamPosition = pStream->Type.memory.position;

  return texDict;
}

RwTexDictionary *RwTexDictionaryGtaStreamRead2(RwStream *pStream,
                                               RwTexDictionary *texDict) {
  RwStreamSkip(pStream, streamPosition - pStream->Type.memory.position);

  while (numberTextures--) {
    RwTexture *pTexture = RwTextureGtaStreamRead(pStream);

    if (!pTexture) {
      RwTexDictionaryForAllTextures(texDict, destroyTexture, nullptr);
      RwTexDictionaryDestroy(texDict);
      return nullptr;
    }

    RwTexDictionaryAddTexture(texDict, pTexture);
  }

  return texDict;
}

#ifdef PLATFORM_3DS
RwTexDictionary *RwTexDictionaryGtaStreamReadBegin(RwStream *pStream) {
  RwUInt32 size, version;
  rwStreamTexDictionary binTexDict;

  numberTextures = 0;
  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version))
    return NULL;
  if (RwStreamRead(pStream, &binTexDict, size) != size)
    return NULL;
  RwTexDictionary *texDict = RwTexDictionaryCreate();
  if (!texDict)
    return NULL;
  numberTextures = binTexDict.numTextures;
  streamPosition = pStream->Type.memory.position;
  return texDict;
}

// Decode textures until the deadline expires; destroy the dictionary on read
// failure.
RwTexDictionary *RwTexDictionaryGtaStreamReadSome(RwStream *pStream,
                                                  RwTexDictionary *texDict,
                                                  RwUInt32 deadlineUs,
                                                  RwInt32 *remaining) {
  RwStreamSkip(pStream, streamPosition - pStream->Type.memory.position);
  bool first = true;
  // Read only one texture per call during repeatable runs instead of checking
  // the deadline.
  while (numberTextures > 0 &&
         (first || !deadlineUs ||
          (!PortRepeatable() && (RwInt32)(deadlineUs - PortStreamUs()) > 0))) {
    RwTexture *pTexture = RwTextureGtaStreamRead(pStream);
    if (!pTexture) {
      RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
      RwTexDictionaryDestroy(texDict);
      numberTextures = 0;
      *remaining = 0;
      return NULL;
    }
    RwTexDictionaryAddTexture(texDict, pTexture);
    numberTextures--;
    first = false;
  }
  streamPosition = pStream->Type.memory.position;
  *remaining = numberTextures;
  return texDict;
}
#endif

// PC's reads with CFileMgr::Read, where Android's uses ReadEndian
void ReadVideoCardCapsFile(uint32 &regRasterType32, uint32 &regRasterType24,
                           uint32 &regRasterType16, uint32 &regRasterType8) {
  regRasterType32 = -1;
  regRasterType24 = -1;
  regRasterType16 = -1;
  regRasterType8 = -1;

  s_native fid = CFileMgr::OpenFile("DATA\\CAPS.DAT", "rb");
  if (fid) {
    CFileMgr::Read(fid, (char *)&regRasterType32, sizeof(regRasterType32));
    CFileMgr::Read(fid, (char *)&regRasterType24, sizeof(regRasterType24));
    CFileMgr::Read(fid, (char *)&regRasterType16, sizeof(regRasterType16));
    CFileMgr::Read(fid, (char *)&regRasterType8, sizeof(regRasterType8));
    CFileMgr::CloseFile(fid);
  }
}

bool CanVideoCardDoDXT() { return true; }

bool CheckVideoCardCaps() { return true; }

// PC's calls MessageLoop first, and its scales multiply by the screen size over
// 640 or 448 (Android's divide first and multiply after, which cl folds into
// one constant)
void ConvertingTexturesScreen(uint32 num, uint32 total, const char *pMsg) {

  MessageLoop();
  if (RsGlobal.quit)
    return;

  if (DoRWStuffStartOfFrame(0, 0, 0, 0, 0, 0, 255)) {
    CFont::InitPerFrame();
    DefinedState2d();

    CLoadingScreen::RenderSplash();

    // Widescreen (#5554): the progress box is drawn on the splash, as a 4:3
    // screen in the middle
    CSprite2d::BeginCentred43();
#ifdef PLATFORM_3DS
    CSprite2d::DrawRect(CRect(HUD_CANVAS_X(200.0f), 240.0f * HUD_MULT_Y,
                              HUD_CANVAS_X(440.0f), 248.0f * HUD_MULT_Y),
                        CRGBA(64, 64, 64, 255));
#else
    CSprite2d::DrawRect(CRect(200.0f * HUD_STRETCH_X, 240.0f * HUD_MULT_Y,
                              440.0f * HUD_STRETCH_X, 248.0f * HUD_MULT_Y),
                        CRGBA(64, 64, 64, 255));
#endif

    float barSize = (float)num / (float)total;

#ifdef PLATFORM_3DS
    CSprite2d::DrawRect(CRect(HUD_CANVAS_X(200.0f), 240.0f * HUD_MULT_Y,
                              HUD_CANVAS_X(200.0f + barSize * 240.0f),
                              248.0f * HUD_MULT_Y),
                        CRGBA(255, 217, 106, 255));
    CSprite2d::DrawRect(CRect(120.0f * HUD_MULT_X, 150.0f * HUD_MULT_Y,
                              RsGlobal.screenWidth - 120.0f * HUD_MULT_X,
                              RsGlobal.screenHeight - 220.0f * HUD_MULT_Y),
                        CRGBA(50, 50, 50, 210));
#else
    CSprite2d::DrawRect(CRect(200.0f * HUD_STRETCH_X, 240.0f * HUD_MULT_Y,
                              (200.0f + barSize * 240.0f) * HUD_STRETCH_X,
                              248.0f * HUD_MULT_Y),
                        CRGBA(255, 217, 106, 255));
    CSprite2d::DrawRect(CRect(120.0f * HUD_STRETCH_X, 150.0f * HUD_MULT_Y,
                              RsGlobal.screenWidth - 120.0f * HUD_STRETCH_X,
                              RsGlobal.screenHeight - 220.0f * HUD_MULT_Y),
                        CRGBA(50, 50, 50, 210));
#endif

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetScale(0.45 * HUD_STRETCH_X, 0.7 * HUD_MULT_Y);
    CFont::SetWrapx(RsGlobal.screenWidth - 170.0f * HUD_STRETCH_X);
    CFont::SetOrientation(FO_LEFT);
    CFont::SetColor(CRGBA(255, 217, 106, 255));
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);

    CFont::PrintString(170.0f * HUD_STRETCH_X, 160.0f * HUD_MULT_Y,
                       TheText.Get(pMsg));

    RenderFontBuffer();
    CSprite2d::EndCentred43();
    DoRWStuffEndOfFrame();
  }
}

void DealWithTxdWriteError(uint32 num, uint32 total, const char *pError) {
  while (!RsGlobal.quit) {
    ConvertingTexturesScreen(num, total, pError);
    CPad::UpdatePads();

    if (CPad::GetPad(0)->GetEscapeJustDown())
      break;
  }

#ifdef PLATFORM_3DS
  if (!RsGlobal.quit) {
    LoadingScreen(nullptr, nullptr, nullptr);
    RsGlobal.quit = TRUE;
  }
#else
  RsGlobal.quit = FALSE;
  LoadingScreen(nullptr, nullptr, nullptr);
  RsGlobal.quit = TRUE;
#endif
}

// What's left of a builder of the texture dictionaries' image, which PC (and
// libGTASA) compiled out. PC still made its two allocations (a sector-sized
// buffer of zeroes and a 5000-entry directory), which nothing used or freed:
// they leaked
bool CreateTxdImageForVideoCard() { return true; }
