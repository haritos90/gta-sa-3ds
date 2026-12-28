#include "../rq/RQTexture.h"
#include "emuinternal.h"
#include "stubbedgl.h"
#include <string.h>

float envMapCoefficient = 1.0f;

GLfloat emu_GetEnvMapCoefficient() { return envMapCoefficient; }

void emu_SetEnvMap(void *texture, float coefficient, int mode) {
  if (mode == 0)
    curShaderStateFlags |= SHADERFLAG_ENVMAP;
  else if (mode == 1) {
    if (coefficient != 0.0f) {
      coefficient = RQMax(RQMin(coefficient, 0.32f), 0.01f) * 1.4f;
    }
    curShaderStateFlags |= SHADERFLAG_REFLECTION;
  }
  RQTexture *tex = (RQTexture *)texture;
  tex->Select(1);
  tex->SetWrap(WM_Repeat, WM_Repeat);
  envMapCoefficient = coefficient;
}

void emu_ResetEnvMap() {
  curShaderStateFlags &= ~(SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION);
}

void emu_SetRenderingSphere(float *direction, GLboolean with) {
  if (with)
    curShaderStateFlags |= SHADERFLAG_RENDERSPHERE;
  else
    curShaderStateFlags &= ~SHADERFLAG_RENDERSPHERE;
}

float emu_cameraPosition[3];
GLboolean emu_cameraPositionDirty = GL_TRUE;

void emu_SetCameraBasedNormals(GLboolean enabled) {
  if (enabled)
    curShaderStateFlags |= SHADERFLAG_CAMERANORMALS;
  else
    curShaderStateFlags &= ~SHADERFLAG_CAMERANORMALS;
}

void emu_SetCameraPosition(GLfloat *cameraPosition) {
  if (cameraPosition[0] != emu_cameraPosition[0] ||
      cameraPosition[1] != emu_cameraPosition[1] ||
      cameraPosition[2] != emu_cameraPosition[2]) {
    memcpy(emu_cameraPosition, cameraPosition, sizeof(emu_cameraPosition));
    emu_cameraPositionDirty = GL_TRUE;
  }
}

GLfloat *emu_GetCameraPosition() { return emu_cameraPosition; }

GLboolean emu_CameraPositionIsDirty() { return emu_cameraPositionDirty; }

void emu_CameraPositionSetDirty(GLboolean dirty) {
  emu_cameraPositionDirty = dirty;
}

GLfloat emu_fogdistances[3] = {50.0f, 200.0f, 1.0f / 150.0f};
GLfloat emu_fogcolor[3] = {1.0f, 1.0f, 1.0f};
GLboolean emu_fogdirty = GL_TRUE;

void emu_DistanceFogSetup(GLfloat minDistance, GLfloat maxDistance, GLfloat red,
                          GLfloat green, GLfloat blue) {
  if (emu_fogdistances[0] != minDistance ||
      emu_fogdistances[1] != maxDistance) {
    emu_fogdistances[0] = minDistance;
    emu_fogdistances[1] = maxDistance;
    emu_fogdistances[2] = 1.0f / (maxDistance - minDistance);
    emu_fogdirty = GL_TRUE;
  }
  if (emu_fogcolor[0] != red || emu_fogcolor[1] != green ||
      emu_fogcolor[2] != blue) {
    emu_fogcolor[0] = red;
    emu_fogcolor[1] = green;
    emu_fogcolor[2] = blue;
    emu_fogdirty = GL_TRUE;
  }
}

void emu_DistanceFogSetEnabled(GLboolean enabled) {
  if (enabled)
    curShaderStateFlags |= SHADERFLAG_FOG;
  else
    curShaderStateFlags &= ~SHADERFLAG_FOG;
}

GLfloat *emu_DistanceFogGetColor() { return emu_fogcolor; }

GLfloat *emu_DistanceFogGetParameters() { return emu_fogdistances; }

GLboolean emu_DistanceFogIsDirty() { return emu_fogdirty; }

void emu_DistanceFogSetDirty(GLboolean dirty) { emu_fogdirty = dirty; }

// PC: Android's 2D "gamma" boost isn't PC's (docs/linux-port.md's Android
// differences, item 1): nothing to set. PC's game never calls this; it's kept
// for the emulator's interface
void emu_GammaSet(GLboolean enabled) {}
