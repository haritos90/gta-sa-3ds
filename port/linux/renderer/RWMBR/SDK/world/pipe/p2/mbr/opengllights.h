// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../../../../os/mbr/ostypes.h"
#include "../../../../src/plcore/bacolor.h"
#include "../../../balight.h"
#include "../../../bamateri.h"

typedef struct RpOpenGLLightAttentuation RpOpenGLLightAttentuation;

struct RpOpenGLLightAttentuation {
  RwReal constant;
  RwReal linear;
  RwReal quadratic;
};

// RenderWare's (macros, not in the DWARF)
// The plugin ID RpLightRegisterPlugin gets (name ours, value from the call)
#define rwID_OPENGLLIGHTPLUGIN 0x505

// The emulator's lights, GL_LIGHT0 to GL_LIGHT7; light 0 is kept for the main
// light (RpLight::isMainLight) (name ours, not the original's (unconfirmed)).
// PC: each RenderWare light keeps D3D9's index instead (opengllights.cpp)
#define rpOPENGLMAXLIGHTS 8

// functions (defined in opengllights.cpp)
extern "C" RwUInt32 openglLightApplied[rpOPENGLMAXLIGHTS];
extern "C" RwRGBAReal openglAmbientLight;
int GetNextLightApplied();
void ClearLightApplied();
extern "C" RwReal _rwOpenGLOpaqueBlack[4];
extern "C" RwBool _rwOpenGLLightingEnabled;
extern "C" RwBool _rwOpenGLColorMaterialEnabled;
extern "C" RwBool _rwOpenGLNormalizeEnabled;
RwBool _rpOpenGLLightPluginAttach();
RwBool _rwOpenGLLightsOpen();
RwBool _rwOpenGLLightsClose();
void _rwOpenGLLightsEnable(const RwBool enableLighting);
RwBool _rwOpenGLLightsGlobalLightsEnable(const RpLightFlag lightFlags);
RwBool _rwOpenGLLightsLocalLightEnable(const RpLight *const localLight);
void _rwOpenGLLightsSetMaterialProperties(const RpMaterial *material,
                                          const RwUInt32 flags);
// PC: D3D9's RwD3D9EnableLight for the emulator's light index (PC's car
// pipeline turns light 1 off after a specular mesh)
void _rwOpenGLLightEnableIndex(RwUInt32 index, RwBool enable);
void RpOpenGLLightSetAttenuationParams(void *const voidLight,
                                       const RpOpenGLLightAttentuation *params);
RpOpenGLLightAttentuation
RpOpenGLLightGetAttenuationParams(const void *const voidLight);
void RpOpenGLLightSetSoftSpotExponent(void *const voidLight,
                                      const RwReal exponent);
RwReal RpOpenGLLightGetSoftSpotExponent(const void *const voidLight);
