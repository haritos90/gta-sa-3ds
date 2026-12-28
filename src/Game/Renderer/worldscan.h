// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rwplcore.h>

#include "../Core/dma.h"

// ScanWorld's points: at most the frustum's five (the camera and its far
// plane's corners). Real name unknown: Android has the literal
#define MAX_WORLDSCAN_POINTS 5 // real name unknown
// ScanWorld's starts: the smallest angle difference so far, and the leftmost
// (from it) and rightmost (from minus it) sector scanned. Real names unknown
#define WORLDSCAN_ANGLE_DIFF_INIT 99999.9f // real name unknown
#define WORLDSCAN_EXTENT_INIT 9999         // real name unknown

class CWorldScan {
public:
  static void ScanWorld(RwV2d *Points, Int32 NumPoints,
                        void (*HitFunc)(Int32, Int32));
  static void SetExtraRectangleToScan(float MinX, float MaxX, float MinY,
                                      float MaxY);
};
