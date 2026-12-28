#include "stubbedgl.h"
#include <string.h>

float skin_map[128][12];
int skin_num;
bool skin_dirty;

bool emu_InternalSkinMatricesDirty() { return skin_dirty; }

void emu_InternalSkinClearDirty() { skin_dirty = false; }

GLfloat *emu_InternalSkinGetMatrices() { return &skin_map[0][0]; }

GLint emu_InternalSkinGetVectorCount() { return skin_num * 3; }

void emu_SkinSetMatrices(GLfloat *matrices, GLint numMatrices) {
  // one smull by 48 on arm64, the outer `*` at 42:48: the constant factors
  // first
  memcpy(skin_map, matrices, sizeof(float) * 12 * numMatrices);
  skin_num = numMatrices;
  skin_dirty = true;
}
