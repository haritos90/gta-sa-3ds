// Partial: from the DWARF; declarations are added as decompiled units need
// them.
#pragma once

#include "../../os/mbr/ostypes.h"

typedef struct {
  RwUInt8 numLevels;
  RwUInt8 cube;
  RwUInt8 alpha;
  RwUInt16 width;
  RwUInt16 height;
  RwUInt32 format;
  RwUInt32 allPixelSize;
  RwUInt8 *allPixelData;
} NativeTextureInfo;
