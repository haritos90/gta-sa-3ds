#pragma once

#include "../Core/dma.h"
#include "../FrontEnd/Frontend.h"

// RenderCredits: the scroll's speed (a pixel every this many ms), the text's
// centring width (of the screen's width), and the end, once the last line is
// this far above the top. Real names unknown: Android has the literals
#define CREDIT_MS_PER_PIXEL 23.0f // real name unknown
#define CREDIT_CENTRE_SIZE 0.92f  // real name unknown
#define CREDIT_DONE_MARGIN 10.0f  // real name unknown
// PrintCreditText's and PrintCreditSpace's scales as RenderCredits passes them:
// the headings' and most names', the small names', and the usual gap between
// sections. Real names unknown
#define CREDIT_TEXT_SCALE 1.1f    // real name unknown
#define CREDIT_SMALL_SCALE 0.78f  // real name unknown
#define CREDIT_SECTION_SPACE 1.5f // real name unknown
// A line's and a space's height at scale 1, how far below the screen's bottom
// the first line starts, and how far inside the screen's top and bottom a line
// is drawn. Real names unknown
#define CREDIT_START_BELOW_SCREEN 20.0f // real name unknown
#define CREDIT_LINE_HEIGHT 20.0f        // real name unknown
#define CREDIT_SPACE_HEIGHT 25.0f       // real name unknown
#define CREDIT_SCREEN_MARGIN 20.0f      // real name unknown

class CCredits {
public:
  static bool bCreditsGoing;
  static UInt32 CreditsStartTime;
  static void Render();
  static void Start();
  static void Stop();
  static bool AreCreditsDone() { return !bCreditsGoing; }
  static void Init() { bCreditsGoing = false; }
  static void Update();

private:
  static void RenderCredits();
  // PC's text is 8-bit: pString is a char pointer, where Android's is a GxtChar
  // one
  static void PrintCreditText(float ScaleX, float ScaleY, char *pString,
                              UInt32 &PixelsDown, float PixelsScrolled,
                              bool bHeader);
  static void PrintCreditSpace(float ScaleY, UInt32 &PixelsDown);
};

// Android defines it in credits_overlay.cpp; PC's one copy is an inline's,
// among Main.cpp's functions (53d5b0)
inline void CCredits::Render() {
  if (bCreditsGoing && !FrontEndMenuManager.m_bMenuActive)
    RenderCredits();
}
