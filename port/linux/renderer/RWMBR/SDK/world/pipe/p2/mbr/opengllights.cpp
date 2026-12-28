#include "opengllights.h"
#include "../../../../gl2toes2/emuinternal.h"
#include "../../../../src/baframe.h"
#include "../../../../src/pipe/p2/p2stdcls.h"
#include "../../../../src/plcore/balibtyp.h"
#include "../../../../src/plcore/bamatrix.h"
#include "../../../baworld.h"
#include <string.h>

typedef struct _rpOpenGLLightData _rpOpenGLLightData;

struct _rpOpenGLLightData {
  RwReal softSpotExponent;
  RpOpenGLLightAttentuation attenuationParams;
  RwInt32 index; // PC: D3D9's light index (D3D9lights.c's
                 // _rpD3D9LightData::index), -1 until first lit
};

#define RPOPENGLLIGHTDATA(_light)                                              \
  ((_rpOpenGLLightData *)(((RwUInt8 *)(_light)) + rpOpenGLLightOffset))
#define RPOPENGLLIGHTDATACONST(_light)                                         \
  ((const _rpOpenGLLightData *)(((const RwUInt8 *)(_light)) +                  \
                                rpOpenGLLightOffset))

static RwInt32 rpOpenGLLightOffset;

static RwUInt32 openglLightsMaxLights;

static RwBool openglUseAmbientLight;

RwUInt32 openglLightApplied[rpOPENGLMAXLIGHTS];

RwRGBAReal openglAmbientLight;

static RwBool *openglLightStatus;

static RwReal openglOpaqueWhite[4];

RwReal _rwOpenGLOpaqueBlack[4];

RwBool _rwOpenGLLightingEnabled;

RwBool _rwOpenGLColorMaterialEnabled;

RwBool _rwOpenGLNormalizeEnabled;

static void *openglLightConstructor(void *object, RwInt32 offsetInObject,
                                    RwInt32 sizeInObject);
static void *openglLightCopy(void *dstObject, const void *srcObject,
                             RwInt32 offsetInObject, RwInt32 sizeInObject);
static void *openglLightDestructor(void *object, RwInt32 offsetInObject,
                                   RwInt32 sizeInObject);
static void openglApplyDirectionalLight(const RpLight *light,
                                        const RwUInt32 lightIdx);

// The first free light after the main light's, or -1 if all are in use
int GetNextLightApplied() {
  for (int i = 1; i < rpOPENGLMAXLIGHTS; i++) {
    if (!openglLightApplied[i]) {
      return i;
    }
  }

  return -1;
}

// PC: a light keeps the index D3D9's driver gives it the first time it lights
// anything, as its device light (D3D9lights.c's D3D9LIGHTGETINDEX: the last one
// freed, else the next new one), and a light's index goes back when it's
// destroyed. PC's car pipeline replaces device light 1 with its specular light
// (#4625), whichever RenderWare light that is (Android's game marks its sun as
// light 0, RpLight::isMainLight, and the rest took the next free one). The
// emulator has the D3D9 device's 8 lights; PC's game makes 8 directionals
// (pDirect, the six pExtraDirectionals and CRealTimeShadow's)
static RwInt32 openglLightIndexFree[rpOPENGLMAXLIGHTS * 4];
static RwInt32 openglNumLightIndexFree;
static RwInt32 openglMaxLightIndex;

static int openglLightGetIndex(const RpLight *light) {
  _rpOpenGLLightData *lightData = RPOPENGLLIGHTDATA((void *)light);

  if (lightData->index < 0) {
    if (openglNumLightIndexFree > 0) {
      lightData->index = openglLightIndexFree[--openglNumLightIndexFree];
    } else {
      lightData->index = openglMaxLightIndex++;
    }
  }

  return lightData->index < rpOPENGLMAXLIGHTS ? lightData->index : -1;
}

void _rwOpenGLLightEnableIndex(RwUInt32 index, RwBool enable) {
  if (index >= openglLightsMaxLights || openglLightStatus == NULL)
    return;

  if (enable && !openglLightStatus[index]) {
    emu_glEnable(GL_LIGHT0 + index);
    openglLightStatus[index] = TRUE;
  } else if (!enable && openglLightStatus[index]) {
    emu_glDisable(GL_LIGHT0 + index);
    openglLightStatus[index] = FALSE;
  }
}

void ClearLightApplied() {
  memset(openglLightApplied, 0, sizeof(openglLightApplied));
}

RwBool _rpOpenGLLightPluginAttach() {
  rpOpenGLLightOffset = RpLightRegisterPlugin(
      sizeof(_rpOpenGLLightData), rwID_OPENGLLIGHTPLUGIN,
      openglLightConstructor, openglLightDestructor, openglLightCopy);

  if (rpOpenGLLightOffset < 0) {
    return FALSE;
  }

  return TRUE;
}

RwBool _rwOpenGLLightsOpen() {
  openglLightsMaxLights = rpOPENGLMAXLIGHTS;
  _rwOpenGLOpaqueBlack[0] = 0.0f;
  _rwOpenGLOpaqueBlack[1] = 0.0f;
  _rwOpenGLOpaqueBlack[2] = 0.0f;
  _rwOpenGLOpaqueBlack[3] = 1.0f;

  openglOpaqueWhite[0] = 1.0f;
  openglOpaqueWhite[1] = 1.0f;
  openglOpaqueWhite[2] = 1.0f;
  openglOpaqueWhite[3] = 1.0f;

  if (emu_glIsEnabled(GL_LIGHTING)) {
    _rwOpenGLLightingEnabled = TRUE;
  } else {
    _rwOpenGLLightingEnabled = FALSE;
  }

  if (emu_glIsEnabled(GL_COLOR_MATERIAL)) {
    _rwOpenGLColorMaterialEnabled = TRUE;
  } else {
    _rwOpenGLColorMaterialEnabled = FALSE;
  }

  if (emu_glIsEnabled(GL_NORMALIZE)) {
    _rwOpenGLNormalizeEnabled = TRUE;
  } else {
    _rwOpenGLNormalizeEnabled = FALSE;
  }

  openglLightStatus =
      (RwBool *)RwMalloc(sizeof(RwBool) * openglLightsMaxLights,
                         rwID_WORLDPIPEMODULE | rwMEMHINTDUR_GLOBAL);
  if (NULL == openglLightStatus) {
    return FALSE;
  }

  {
    RwUInt32 idx;

    for (idx = 0; idx < openglLightsMaxLights; idx++) {
      if (emu_glIsEnabled(GL_LIGHT0 + idx)) {
        openglLightStatus[idx] = TRUE;
      } else {
        openglLightStatus[idx] = FALSE;
      }
    }
  }

  return TRUE;
}

RwBool _rwOpenGLLightsClose() {
  if (NULL != openglLightStatus) {
    RwUInt32 idx;

    for (idx = 0; idx < openglLightsMaxLights; idx++) {
      if (openglLightStatus[idx]) {
        emu_glDisable(GL_LIGHT0 + idx);
        openglLightStatus[idx] = FALSE;
      }
    }

    RwFree(openglLightStatus);
    openglLightStatus = NULL;
  }

  return TRUE;
}

void _rwOpenGLLightsEnable(const RwBool enableLighting) {
  RwUInt32 idx;

  if (enableLighting) {
    if (openglUseAmbientLight) {
      emu_glLightModelfv(GL_LIGHT_MODEL_AMBIENT, openglOpaqueWhite);
    } else {
      emu_glLightModelfv(GL_LIGHT_MODEL_AMBIENT, _rwOpenGLOpaqueBlack);
    }

    if (!_rwOpenGLLightingEnabled) {
      emu_glEnable(GL_LIGHTING);
      _rwOpenGLLightingEnabled = TRUE;
    }
  } else {
    if (_rwOpenGLLightingEnabled) {
      emu_glDisable(GL_LIGHTING);
      _rwOpenGLLightingEnabled = FALSE;
    }
  }
}

RwBool _rwOpenGLLightsGlobalLightsEnable(const RpLightFlag lightFlags) {
  RpWorld *world;

  RwLLLink *curDirLight;

  RwLLLink *endDirLight;

  RwBool lightingEnabled = FALSE;

  world = (RpWorld *)RWSRCGLOBAL(curWorld);

  curDirLight = rwLinkListGetFirstLLLink(&world->directionalLightList);
  endDirLight = rwLinkListGetTerminator(&world->directionalLightList);

  openglUseAmbientLight = FALSE;

  openglAmbientLight.red = 0.0f;
  openglAmbientLight.green = 0.0f;
  openglAmbientLight.blue = 0.0f;
  openglAmbientLight.alpha = 1.0f;

  ClearLightApplied();

  while (curDirLight != endDirLight) {
    RpLight *light;

    light = rwLLLinkGetData(curDirLight, RpLight, inWorld);

    if (rwObjectTestFlags(light, lightFlags)) {
      if (rpLIGHTDIRECTIONAL == RpLightGetType(light)) {
        int lightNum = openglLightGetIndex(
            light); // PC: was light->isMainLight ? 0 : GetNextLightApplied()

        if (lightNum != -1) {
          openglApplyDirectionalLight(light, lightNum);

          openglLightApplied[lightNum] = TRUE;
        }

        lightingEnabled = TRUE;
      } else {
        const RwRGBAReal *ambLightColor;

        ambLightColor = &light->color;

        openglAmbientLight.red += ambLightColor->red;
        openglAmbientLight.green += ambLightColor->green;
        openglAmbientLight.blue += ambLightColor->blue;

        openglUseAmbientLight = TRUE;

        lightingEnabled = TRUE;
      }
    }

    curDirLight = rwLLLinkGetNext(curDirLight);
  }

  for (int i = 0; i < rpOPENGLMAXLIGHTS; i++) {
    if (!openglLightApplied[i] && openglLightStatus[i]) {
      emu_glDisable(GL_LIGHT0 + i);
      openglLightStatus[i] = FALSE;
    }
  }

  return lightingEnabled;
}

RwBool _rwOpenGLLightsLocalLightEnable(const RpLight *const localLight) {
  RwReal lightRadius;

  int lightNum =
      openglLightGetIndex(localLight); // PC: was localLight->isMainLight ? 0 :
                                       // GetNextLightApplied()

  if (-1 == lightNum) {
    return TRUE;
  }

  lightRadius = localLight->radius;

  if (0.0f != lightRadius) {
    const GLenum glLightIdx = GL_LIGHT0 + lightNum;

    const RwReal invLightRadius = 1.0f / lightRadius;

    const RwRGBAReal *lightColor;

    const RwFrame *lightFrame;

    const RwMatrix *lightLTM;

    const RwV3d *lightLTMPos;

    GLfloat lightPos[4];

    const _rpOpenGLLightData *lightData;

    RpOpenGLLightAttentuation attenuationParams;

    lightColor = &localLight->color;

    emu_glLightfv(glLightIdx, GL_DIFFUSE, (const GLfloat *)lightColor);

    lightFrame = RpLightGetFrame(localLight);

    lightLTM = RwFrameGetLTM((RwFrame *)lightFrame);

    lightLTMPos = RwMatrixGetPos(lightLTM);

    lightPos[0] = lightLTMPos->x;
    lightPos[1] = lightLTMPos->y;
    lightPos[2] = lightLTMPos->z;

    lightPos[3] = 1.0f;

    emu_glLightfv(glLightIdx, GL_POSITION, lightPos);

    lightData = RPOPENGLLIGHTDATACONST(localLight);

    attenuationParams = lightData->attenuationParams;

    attenuationParams.linear *= invLightRadius;
    attenuationParams.quadratic =
        attenuationParams.quadratic * invLightRadius * invLightRadius;

    emu_glLightf(glLightIdx, GL_CONSTANT_ATTENUATION,
                 attenuationParams.constant);
    emu_glLightf(glLightIdx, GL_LINEAR_ATTENUATION, attenuationParams.linear);
    emu_glLightf(glLightIdx, GL_QUADRATIC_ATTENUATION,
                 attenuationParams.quadratic);

    switch (RpLightGetType(localLight)) {
    case rpLIGHTPOINT: {
      emu_glLightf(glLightIdx, GL_SPOT_CUTOFF, 180.0f);

      break;
    }

    case rpLIGHTSPOT: {
      const RwV3d *lightLTMAt;

      GLfloat lightSpotDir[3];

      lightLTMAt = RwMatrixGetAt(lightLTM);

      lightSpotDir[0] = lightLTMAt->x;
      lightSpotDir[1] = lightLTMAt->y;
      lightSpotDir[2] = lightLTMAt->z;

      emu_glLightfv(glLightIdx, GL_SPOT_DIRECTION, lightSpotDir);

      emu_glLightf(glLightIdx, GL_SPOT_CUTOFF,
                   RpLightGetConeAngle(localLight) * 57.29578f);

      emu_glLightf(glLightIdx, GL_SPOT_EXPONENT, 0.0f);

      break;
    }

    case rpLIGHTSPOTSOFT: {
      const RwV3d *lightLTMAt;

      GLfloat lightSpotDir[3];

      lightLTMAt = RwMatrixGetAt(lightLTM);

      lightSpotDir[0] = lightLTMAt->x;
      lightSpotDir[1] = lightLTMAt->y;
      lightSpotDir[2] = lightLTMAt->z;

      emu_glLightfv(glLightIdx, GL_SPOT_DIRECTION, lightSpotDir);

      emu_glLightf(glLightIdx, GL_SPOT_CUTOFF,
                   RpLightGetConeAngle(localLight) * 57.29578f);

      emu_glLightf(glLightIdx, GL_SPOT_EXPONENT, lightData->softSpotExponent);

      break;
    }

    default: {
      return FALSE;
    }
    }

    if (!openglLightStatus[lightNum]) {
      emu_glEnable(glLightIdx);
      openglLightStatus[lightNum] = TRUE;
    }

    openglLightApplied[lightNum] = TRUE;
  }

  return TRUE;
}

// PC: D3D9's material for the surface, as RwD3D9SetSurfaceProperties
// (d3d9rendst.c) sets it: the diffuse from the surface's diffuse (times the
// colour under rxGEOMETRY_MODULATE with a colour that isn't white, with its
// alpha); the ambient from the surface's ambient times the ambient lights' sum
// (AmbientSaturated, openglAmbientLight here) and the colour, against
// D3DRS_AMBIENT white; a prelit mesh's vertex colour as the emissive term, or
// with a material colour as the ambient one against D3DRS_AMBIENT of that
// colour, the emissive then the colour's ambient. Android's kept the vertex
// colour as the emissive term in both, without the colour
void _rwOpenGLLightsSetMaterialProperties(const RpMaterial *material,
                                          const RwUInt32 flags) {
  static const GLfloat opaqueWhite[4] = {1.0f, 1.0f, 1.0f, 1.0f};

  GLfloat diffuse[4];

  GLfloat ambient[4];

  GLfloat emissive[4];

  const RwSurfaceProperties *matSurfaceProps;

  const RwRGBA *matColor;

  bool colorAmbient = false;

  matSurfaceProps = &material->surfaceProps;

  matColor = RpMaterialGetColor(material);

  emissive[0] = emissive[1] = emissive[2] = 0.0f;
  emissive[3] = 1.0f;
  ambient[3] = 1.0f;

  if ((flags & rxGEOMETRY_MODULATE) &&
      (0xFFFFFFFF != *((const RwUInt32 *)matColor))) {
    RwReal diffuseScale;

    RwReal ambientScale;

    diffuseScale = matSurfaceProps->diffuse * (1.0f / 255.0f);

    diffuse[0] = diffuseScale * matColor->red;
    diffuse[1] = diffuseScale * matColor->green;
    diffuse[2] = diffuseScale * matColor->blue;
    diffuse[3] = matColor->alpha * (1.0f / 255.0f);

    ambientScale = matSurfaceProps->ambient * (1.0f / 255.0f);

    if (flags & rxGEOMETRY_PRELIT) {
      const GLfloat globalAmbient[4] = {
          matColor->red / 255.0f, matColor->green / 255.0f,
          matColor->blue / 255.0f, matColor->alpha / 255.0f};

      // D3DRS_AMBIENT is the colour, the ambient the vertex colour
      // (D3DMCS_COLOR1)
      emu_glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmbient);
      colorAmbient = true;

      ambient[0] = ambient[1] = ambient[2] = 0.0f;

      emissive[0] = ambientScale * matColor->red * openglAmbientLight.red;
      emissive[1] = ambientScale * matColor->green * openglAmbientLight.green;
      emissive[2] = ambientScale * matColor->blue * openglAmbientLight.blue;
    } else {
      emu_glLightModelfv(GL_LIGHT_MODEL_AMBIENT, opaqueWhite);

      ambient[0] = ambientScale * matColor->red * openglAmbientLight.red;
      ambient[1] = ambientScale * matColor->green * openglAmbientLight.green;
      ambient[2] = ambientScale * matColor->blue * openglAmbientLight.blue;
    }
  } else {
    diffuse[0] = diffuse[1] = diffuse[2] = matSurfaceProps->diffuse;
    diffuse[3] = 1.0f;

    emu_glLightModelfv(GL_LIGHT_MODEL_AMBIENT, opaqueWhite);

    if (1.0f != matSurfaceProps->ambient) {
      ambient[0] = matSurfaceProps->ambient * openglAmbientLight.red;
      ambient[1] = matSurfaceProps->ambient * openglAmbientLight.green;
      ambient[2] = matSurfaceProps->ambient * openglAmbientLight.blue;
    } else {
      ambient[0] = openglAmbientLight.red;
      ambient[1] = openglAmbientLight.green;
      ambient[2] = openglAmbientLight.blue;
    }
  }

  emu_glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, diffuse);
  emu_glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, ambient);
  emu_glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emissive);

  if (flags & rxGEOMETRY_PRELIT) {
    if (!_rwOpenGLColorMaterialEnabled) {
      emu_glEnable(GL_COLOR_MATERIAL);
      _rwOpenGLColorMaterialEnabled = TRUE;
    }
    emu_glColorMaterial(GL_FRONT_AND_BACK,
                        colorAmbient ? GL_AMBIENT : GL_EMISSION);
  } else {
    if (_rwOpenGLColorMaterialEnabled) {
      emu_glDisable(GL_COLOR_MATERIAL);
      _rwOpenGLColorMaterialEnabled = FALSE;
    }
  }
}

void RpOpenGLLightSetAttenuationParams(
    void *const voidLight, const RpOpenGLLightAttentuation *params) {
  RpLight *light;

  _rpOpenGLLightData *lightData;

  light = (RpLight *)voidLight;
  lightData = RPOPENGLLIGHTDATA(voidLight);

  lightData->attenuationParams = *params;
}

RpOpenGLLightAttentuation
RpOpenGLLightGetAttenuationParams(const void *const voidLight) {
  RpLight *light;

  const _rpOpenGLLightData *lightData;

  light = (RpLight *)voidLight;
  lightData = RPOPENGLLIGHTDATACONST(voidLight);

  return lightData->attenuationParams;
}

void RpOpenGLLightSetSoftSpotExponent(void *const voidLight,
                                      const RwReal exponent) {
  RpLight *light;

  _rpOpenGLLightData *lightData;

  light = (RpLight *)voidLight;
  if (rpLIGHTSPOTSOFT == RpLightGetType(light)) {
    lightData = RPOPENGLLIGHTDATA(voidLight);

    lightData->softSpotExponent = exponent;
  }
}

RwReal RpOpenGLLightGetSoftSpotExponent(const void *const voidLight) {
  RpLight *light;

  const _rpOpenGLLightData *lightData;

  light = (RpLight *)voidLight;
  if (rpLIGHTSPOTSOFT != RpLightGetType(light)) {
    return 0.0f;
  }

  lightData = RPOPENGLLIGHTDATACONST(voidLight);

  return lightData->softSpotExponent;
}

static void *openglLightConstructor(void *object, RwInt32 offsetInObject,
                                    RwInt32 sizeInObject) {
  if (NULL != object) {
    _rpOpenGLLightData *lightData;

    lightData = RPOPENGLLIGHTDATA(object);

    lightData->softSpotExponent = 5.0f;

    lightData->attenuationParams.constant = 1.0f;
    lightData->attenuationParams.linear = 0.0f;
    lightData->attenuationParams.quadratic = 5.0f;

    lightData->index = -1; // PC: D3D9's

    return object;
  }

  return NULL;
}

static void *openglLightCopy(void *dstObject, const void *srcObject,
                             RwInt32 offsetInObject, RwInt32 sizeInObject) {
  if ((NULL != dstObject) && (NULL != srcObject)) {
    const _rpOpenGLLightData *srcLightData;

    _rpOpenGLLightData *dstLightData;

    srcLightData = RPOPENGLLIGHTDATACONST(srcObject);

    dstLightData = RPOPENGLLIGHTDATA(dstObject);

    *dstLightData = *srcLightData;

    return dstObject;
  }

  return NULL;
}

static void *openglLightDestructor(void *object, RwInt32 offsetInObject,
                                   RwInt32 sizeInObject) {
  // PC: the light's index goes back (D3D9lights.c's _rpD3D9LightDestructor;
  // every one when the last goes)
  if (NULL != object) {
    _rpOpenGLLightData *lightData = RPOPENGLLIGHTDATA(object);

    if (lightData->index >= 0) {
      if (openglNumLightIndexFree >= openglMaxLightIndex - 1) {
        openglNumLightIndexFree = 0;
        openglMaxLightIndex = 0;
      } else if (openglNumLightIndexFree <
                 (RwInt32)(sizeof(openglLightIndexFree) /
                           sizeof(openglLightIndexFree[0]))) {
        openglLightIndexFree[openglNumLightIndexFree++] = lightData->index;
      }
      lightData->index = -1;
    }
  }

  return object;
}

static void openglApplyDirectionalLight(const RpLight *light,
                                        const RwUInt32 lightIdx) {
  GLfloat lightDirection[4];

  const RwFrame *lightFrame;

  const RwMatrix *lightLTM;

  const RwV3d *lightAt;

  lightFrame = RpLightGetFrame(light);

  lightLTM = RwFrameGetLTM((RwFrame *)lightFrame);

  lightAt = RwMatrixGetAt(lightLTM);

  lightDirection[0] = -lightAt->x;
  lightDirection[1] = -lightAt->y;
  lightDirection[2] = -lightAt->z;
  lightDirection[3] = 0.0f;

  emu_glLightfv(GL_LIGHT0 + lightIdx, GL_POSITION, lightDirection);

  emu_glLightfv(GL_LIGHT0 + lightIdx, GL_AMBIENT, _rwOpenGLOpaqueBlack);

  emu_glLightfv(GL_LIGHT0 + lightIdx, GL_DIFFUSE,
                (const GLfloat *)&light->color);

  emu_glLightf(GL_LIGHT0 + lightIdx, GL_SPOT_CUTOFF, 180.0f);

  if (!openglLightStatus[lightIdx]) {
    emu_glEnable(GL_LIGHT0 + lightIdx);
    openglLightStatus[lightIdx] = TRUE;
  }
}
