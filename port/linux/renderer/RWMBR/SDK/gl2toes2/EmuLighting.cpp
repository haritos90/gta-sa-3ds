#include "../rq/RQMatrix.h"
#include "../rq/RQVector.h"
#include "emuinternal.h"
#include "emulight.h"
#include "stubbedgl.h"

#define GL_BACK 0x0405
#define GL_SPECULAR 0x1202
#define GL_SHININESS 0x1601
#define GL_AMBIENT_AND_DIFFUSE 0x1602

// defined in the game (Code/), no header of it is known
int GetMobileEffectSetting();

EmuLight EmulatorLights[8];
EmuLight *AssignedLights[3][8];
RQVector AmbientLightColor(0.2f, 0.2f, 0.2f, 1.0f);
bool AmbientLightDirty = true;
RQVector MaterialAmbient(0.2f, 0.2f, 0.2f, 1.0f);
RQVector MaterialDiffuse(0.8f, 0.8f, 0.8f, 1.0f);
RQVector MaterialSpecular(0.0f, 0.0f, 0.0f, 1.0f);
RQVector MaterialEmissive(0.0f, 0.0f, 0.0f, 1.0f);
float MaterialShininess = 0.0f;
bool MaterialDirty = false;

RQVector &GetMaterialParameter(GLenum value) {
  switch (value) {
  case GL_EMISSION:
    return MaterialEmissive;
  case GL_AMBIENT:
    return MaterialAmbient;
  case GL_SPECULAR:
    return MaterialSpecular;
  case GL_DIFFUSE:
    return MaterialDiffuse;
  }
  return MaterialDiffuse;
}

float GetMaterialShininess() { return MaterialShininess; }

bool GetMaterialDirty() { return MaterialDirty; }

void SetMaterialDirty(bool withValue) { MaterialDirty = withValue; }

EmuLight *GetLight(unsigned int index) { return &EmulatorLights[index]; }

EmuLight *GetLightByType(EmuLightType type, unsigned int index) {
  return AssignedLights[type][index];
}

void SetLightToTypeIndex(EmuLight *light, unsigned int toTypeIndex) {
  AssignedLights[light->GetType()][toTypeIndex] = light;
}

const RQVector &GetAmbientLightColor() { return AmbientLightColor; }

bool &GetAmbientLightDirty() { return AmbientLightDirty; }

// the f forms pass their one value as a vector's first, the rest 0: the fv
// forms read four for a colour, which here were past the one float
void emu_glLightModelf(GLenum pname, GLfloat param) {
  const GLfloat params[4] = {param, 0.0f, 0.0f, 0.0f};
  emu_glLightModelfv(pname, params);
}

void emu_glLightModelfv(GLenum pname, const GLfloat *params) {
  if (pname == GL_LIGHT_MODEL_AMBIENT) {
    // PC: D3DRS_AMBIENT as it is (Android brightened it ×1.5:
    // docs/linux-port.md's Android differences, item 2)
    if (AmbientLightColor.Set(params[0], params[1], params[2], params[3]))
      AmbientLightDirty = true;
  }
}

void emu_glLightModeli(GLenum pname, GLint param) {}

void emu_glLightModeliv(GLenum pname, const GLint *params) {
  if (pname == GL_LIGHT_MODEL_AMBIENT) {
    GLfloat floatParams[4];
    // One line, as the line table has it (no loop counter in the DWARF)
    // clang-format off
        floatParams[0] = params[0] / 2147483648.0f; floatParams[1] = params[1] / 2147483648.0f; floatParams[2] = params[2] / 2147483648.0f; floatParams[3] = params[3] / 2147483648.0f;
    // clang-format on
    emu_glLightModelfv(pname, floatParams);
  }
}

void emu_glLightf(GLenum light, GLenum pname, GLfloat param) {
  switch (pname) {
  case GL_SPOT_EXPONENT:
  case GL_SPOT_CUTOFF:
  case GL_CONSTANT_ATTENUATION:
  case GL_LINEAR_ATTENUATION:
  case GL_QUADRATIC_ATTENUATION:
    emu_glLightfv(light, pname, &param);
    break;
  }
}

void emu_glLighti(GLenum light, GLenum pname, GLint param) {
  emu_glLightf(light, pname, (GLfloat)param);
}

void emu_glLightiv(GLenum light, GLenum pname, const GLint *params) {
  // the values a parameter doesn't have are 0 (GL_SPOT_DIRECTION's fourth was
  // left unset, and read)
  GLfloat floatParams[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  switch (pname) {
  case GL_AMBIENT:
  case GL_DIFFUSE:
  case GL_SPECULAR:
    floatParams[3] = params[3] / 2147483648.0f;
    floatParams[2] = params[2] / 2147483648.0f;
    floatParams[1] = params[1] / 2147483648.0f;
    floatParams[0] = params[0] / 2147483648.0f;
    break;
  case GL_POSITION:
    floatParams[3] = (GLfloat)params[3];
    [[fallthrough]];
  case GL_SPOT_DIRECTION:
    floatParams[2] = (GLfloat)params[2];
    floatParams[1] = (GLfloat)params[1];
    [[fallthrough]];
  case GL_SPOT_EXPONENT:
  case GL_SPOT_CUTOFF:
  case GL_CONSTANT_ATTENUATION:
  case GL_LINEAR_ATTENUATION:
  case GL_QUADRATIC_ATTENUATION:
    floatParams[0] = (GLfloat)params[0];
    break;
  }
  emu_glLightfv(light, pname, floatParams);
}

void emu_glLightfv(GLenum lightId, GLenum pname, const GLfloat *params) {
  int lightIndex = lightId - GL_LIGHT0;

  EmuLight &light = EmulatorLights[lightIndex];

  EmuLightType oldType = light.GetType();
  bool isDirty = false;
  switch (pname) {
  case GL_AMBIENT:
    isDirty =
        light.ambientIntensity.Set(params[0], params[1], params[2], params[3]);
    break;
  case GL_DIFFUSE:
    // PC: the light's own colour, as D3D9's fixed function takes it (Android
    // brightens every light ×1.5: docs/linux-port.md's Android differences,
    // item 2)
    isDirty =
        light.diffuseIntensity.Set(params[0], params[1], params[2], params[3]);
    break;
  case GL_SPECULAR:
    isDirty =
        light.specularIntensity.Set(params[0], params[1], params[2], params[3]);
    break;
  case GL_POSITION: {
    RQVector temp(params[0], params[1], params[2], params[3]);
    temp = GetCurrentObjectMatrix()->Apply(temp);
    isDirty = light.position.Set(temp.x, temp.y, temp.z, temp.w);
    break;
  }
  case GL_SPOT_DIRECTION:
    isDirty =
        light.spotDirection.Set(params[0], params[1], params[2], params[3]);
    break;
  case GL_SPOT_CUTOFF:
    if (light.spotCutoff != params[0]) {
      light.spotCutoff = params[0];
      isDirty = true;
    }
    break;
  case GL_SPOT_EXPONENT:
    if (light.spotExponent != params[0]) {
      light.spotExponent = params[0];
      isDirty = true;
    }
    break;
  case GL_CONSTANT_ATTENUATION:
    if (light.attenuation.x != params[0]) {
      light.attenuation.x = params[0];
      isDirty = true;
    }
    break;
  case GL_LINEAR_ATTENUATION:
    if (light.attenuation.y != params[0]) {
      light.attenuation.y = params[0];
      isDirty = true;
    }
    break;
  case GL_QUADRATIC_ATTENUATION:
    if (light.attenuation.z != params[0]) {
      light.attenuation.z = params[0];
      isDirty = true;
    }
    break;
  }

  if (isDirty && light.IsActive()) {
    light.SetDirty(true);
    if (light.GetType() != oldType)
      curEmulatorStateFlags |= EMUFLAG_LIGHTSCHANGED;
  }
}

void emu_glMaterialf(GLenum face, GLenum pname, GLfloat param) {
  const GLfloat params[4] = {param, 0.0f, 0.0f, 0.0f};
  emu_glMaterialfv(face, pname, params);
}

void emu_glMaterialfv(GLenum face, GLenum pname, const GLfloat *params) {
  if (face == GL_BACK)
    return;
  switch (pname) {
  case GL_AMBIENT:
    if (MaterialAmbient.Set(params[0], params[1], params[2], params[3]))
      MaterialDirty = true;
    break;
  case GL_DIFFUSE:
    if (MaterialDiffuse.Set(params[0], params[1], params[2], params[3]))
      MaterialDirty = true;
    break;
  case GL_SPECULAR:
    if (MaterialSpecular.Set(params[0], params[1], params[2], params[3]))
      MaterialDirty = true;
    break;
  case GL_EMISSION:
    if (MaterialEmissive.Set(params[0], params[1], params[2], params[3]))
      MaterialDirty = true;
    break;
  case GL_SHININESS:
    if (MaterialShininess != params[0]) {
      MaterialShininess = params[0];
      MaterialDirty = true;
    }
    break;
  case GL_AMBIENT_AND_DIFFUSE:
    emu_glMaterialfv(face, GL_AMBIENT, params);
    emu_glMaterialfv(face, GL_DIFFUSE, params);
    break;
  }
}

void emu_LightingSetBackLight(GLboolean with) {
  if (with && GetMobileEffectSetting() == 3)
    curShaderStateFlags |= SHADERFLAG_BACKLIGHT;
  else
    curShaderStateFlags &= ~SHADERFLAG_BACKLIGHT;
}

// PC: D3D9's alpha test (driver/mbr/barstate.cpp): a pixel passes when its
// alpha is at least this, the reference of rwRENDERSTATEALPHATESTFUNCTIONREF in
// 0-1, half a step above it for rwALPHATESTFUNCTIONGREATER (D3DCMP_GREATER) and
// half a step below for rwALPHATESTFUNCTIONGREATEREQUAL
float alphaTestRef = 0.5f / 255.0f;

void emu_SetAlphaTestRef(float ref) { alphaTestRef = ref; }

float emu_GetAlphaTestRef() { return alphaTestRef; }

// PC: D3D9pipe.c's D3DRS_TEXTUREFACTOR, the material's colour that modulates an
// unlit mesh (rxGEOMETRY_MODULATE with a colour that isn't white), as
// SHADERFLAG_PCMATERIALCOLOR
float pcMaterialColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};

void emu_PCSetMaterialColor(const float *color) {
  if (color) {
    for (int i = 0; i < 4; i++)
      pcMaterialColor[i] = color[i];
    curShaderStateFlags |= SHADERFLAG_PCMATERIALCOLOR;
  } else
    curShaderStateFlags &= ~SHADERFLAG_PCMATERIALCOLOR;
}

const float *emu_PCGetMaterialColor() { return pcMaterialColor; }

int alphaStack = 0;
float curAlphaModulate = 1.0f;

float GetAlphaModulate() { return curAlphaModulate; }

void emu_DisableAlphaModulate() {
  alphaStack--;
  if (alphaStack <= 0)
    curShaderStateFlags &= ~SHADERFLAG_ALPHAMODULATE;
}

void emu_EnableAlphaModulate(float modValue) {
  curAlphaModulate = modValue;
  curShaderStateFlags |= SHADERFLAG_ALPHAMODULATE;
  alphaStack++;
}
