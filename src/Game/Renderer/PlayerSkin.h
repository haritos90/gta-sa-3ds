#pragma once

#include <rwcore.h>

#include "../Core/dma.h"

// RenderFrontendSkinEdit: the player's model in front of the camera at this
// offset, turned this many degrees every this many ms (pause-mode time), and
// lit by this grey ambient light. Real names unknown: Android has the literals
#define PLAYERSKIN_OFFSET_X 1.35f    // real name unknown
#define PLAYERSKIN_OFFSET_Y 0.1f     // real name unknown
#define PLAYERSKIN_OFFSET_Z 7.725f   // real name unknown
#define PLAYERSKIN_ROTATE_STEP 2.0f  // real name unknown
#define PLAYERSKIN_ROTATE_INTERVAL 7 // real name unknown
#define PLAYERSKIN_AMBIENT 0.65f     // real name unknown

class CPlayerSkin {
  static uint32 m_txdSlot;

public:
  static void Initialise();
  static void Shutdown();
  static RwTexture *GetSkinTexture(const char *pName);
  static void RenderFrontendSkinEdit();
};
