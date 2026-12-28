// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Renderer/color.h"

// Android's enum less HUD_COLOUR_NEWBLUE: this build's constructor sets 15
// colours, with no 100, 156, 204 among them.
enum {
  HUD_COLOUR_RED,
  HUD_COLOUR_GREEN,
  HUD_COLOUR_DARKBLUE,
  HUD_COLOUR_LIGHTBLUE,
  HUD_COLOUR_WHITE,
  HUD_COLOUR_BLACK,
  HUD_COLOUR_YELLOW,
  HUD_COLOUR_PURPLE,
  HUD_COLOUR_GREY,
  HUD_COLOUR_DARKRED,
  HUD_COLOUR_DARKGREEN,
  HUD_COLOUR_LIGHTYELLOW,
  HUD_COLOUR_DARKBLUE_FRONTEND,
  HUD_COLOUR_DARKBLUE_RADAR,
  HUD_COLOUR_ENTRYEXIT_YELLOW,
  HUD_COLOUR_MAX_COLOURS,
};

class CHudColours {
public:
  CRGBA value[HUD_COLOUR_MAX_COLOURS];
  CHudColours();
  ~CHudColours() {}
  CRGBA GetRGBA(uint8 colour_id);
  CRGBA GetRGB(uint8 colour_id, uint8 alpha);
  UInt32 GetIntColour(uint8 colour_id);

private:
  void SetRGBAValue(uint8 colour_id, uint8 r, uint8 g, uint8 b, uint8 a);
};

// defined in hud_colour.cpp, by its C name
extern "C" CHudColours HudColour;
