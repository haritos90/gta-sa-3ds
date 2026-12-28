#pragma once

#include "../Core/dma.h"

class CVector;

// The map (-3000 to 3000 on both axes) as a grid of 10 by 10 squares of 600
// units, and GRIDREF.DAT's names for them. Real names unknown: Android has the
// literals
#define GRIDREF_MAP_HALF_WIDTH                                                 \
  3000.0f // real name unknown; same as WORLD_HALF_SIZE (World.h)
#define GRIDREF_SQUARE_SIZE 600.0f // real name unknown
#define GRIDREF_NUM_SQUARES 10     // real name unknown
#define GRIDREF_NAME_LENGTH 32     // real name unknown

struct sgrid {
  char Name[GRIDREF_NAME_LENGTH];
};

struct sGridRefList {
  sgrid grid[GRIDREF_NUM_SQUARES];
};

class CGridRef {
public:
  static bool8 displayWalls;
  static bool8 displayAllTheWalls;
  static bool8 displayCamCords;
  static bool8 displayGridRef;
  static void Init();
  static void GetGridRefPositions(CVector Coors, uint8 *pGridX, uint8 *pGridY);
  static void GetGridRefPositions(uint8 *pGridX, uint8 *pGridY);
  static const char *GetAreaName(uint8 grid_pos_x, uint8 grid_pos_y);
  static int GetArtistBugstarID(uint8 grid_pos_x, uint8 grid_pos_y);
};
