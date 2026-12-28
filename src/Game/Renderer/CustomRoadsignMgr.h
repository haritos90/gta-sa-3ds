#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"

class CVector;

// CreateRoadsignAtomic's nPalID: the text's colour (anything else is white).
// Real names unknown: Android has the literals
#define ROADSIGN_PAL_BLACK 1 // real name unknown
#define ROADSIGN_PAL_GREY 2  // real name unknown
#define ROADSIGN_PAL_RED 3   // real name unknown
// a sign's lines of text (CreateRoadsignAtomicA's four texts, one material
// each), each line a quad of two triangles. Real names unknown: Android has the
// literals
#define ROADSIGN_MAX_LINES 4      // real name unknown
#define ROADSIGN_LINE_TRIANGLES 2 // real name unknown
// RenderRoadsignAtomic: a sign isn't drawn beyond the first distance (500,
// squared), is opaque within the second (40, squared), and fades over their
// difference, up to the alpha below; the opaque one is drawn with this alpha
// test reference. Real names unknown
#define ROADSIGN_DRAW_DIST_SQR 250000.0f // real name unknown
#define ROADSIGN_OPAQUE_DIST_SQR 1600.0f // real name unknown
#define ROADSIGN_FADE_DIST_SQR                                                 \
  248400.0f // real name unknown: ROADSIGN_DRAW_DIST_SQR -
            // ROADSIGN_OPAQUE_DIST_SQR
#define ROADSIGN_FADE_MAX_ALPHA 254.0f // real name unknown
#define ROADSIGN_ALPHA_REF 100         // real name unknown
// roadsignfont's characters: 8 x 16 pixels of 32 bits (32 bytes a row), four to
// the charset's row of 128 bytes, and a sign line's texture is a row of them.
// Real names unknown
#define ROADSIGN_CHAR_WIDTH 8       // real name unknown
#define ROADSIGN_CHAR_HEIGHT 16     // real name unknown
#define ROADSIGN_CHAR_BYTES 32      // real name unknown
#define ROADSIGN_CHARSET_STRIDE 128 // real name unknown

class CCustomRoadsignMgr {
  static RwTexture *pCharsetTex;

public:
  CCustomRoadsignMgr();
  ~CCustomRoadsignMgr();
  static bool8 Initialise();
  static void Shutdown();
  static RpAtomic *CreateRoadsignAtomic(float rsWidth, float rsHeight,
                                        int32 nNumLines, char *text1,
                                        char *text2, char *text3, char *text4,
                                        int32 nNumLettersInLine, uint8 nPalID);
  static RpAtomic *RenderRoadsignAtomic(RpAtomic *pAtomic,
                                        const CVector &camPos);

private:
  static RwTexture *CreateRoadsignTexture(char *PlateText,
                                          int32 numLettersInLine);
  static RpAtomic *CreateRoadsignAtomicA(float fRsWidth, float fRsHeight,
                                         int32 nNumLines, char *RoadsignText1,
                                         char *RoadsignText2,
                                         char *RoadsignText3,
                                         char *RoadsignText4,
                                         int32 nNumLettersInLine, uint8 nPalID);
  static RpAtomic *SetupRoadsignAtomic(RpAtomic *pAtomic, char *RoadsignText,
                                       int32 nNumLetters);
  static RpAtomic *SetAtomicAlpha(RpAtomic *pAtomic, uint8 alpha);

public:
  static bool8 RenderTest(const CVector &campos);
};
