#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../../Core/dma.h"

// the pipeline's ID (GetPipelineID) and its plugin's (names ours, not the
// original's (unconfirmed))
#define CUSTOM_BUILDING_DN_PIPE_ID 0x53F20098
#define rwID_EXTRAVERTCOLOURPLUGIN 0x253F2F9

struct CDNGeomExtension {
  RwRGBA *m_pNightColTable;
  RwRGBA *m_pDayColTable;
  float m_fCurrentDNValue;
  // not PC's: the alpha balance the prelit colours were made at (PS2 Visuals,
  // #5791: CBuildingLightingPS2::DNAlphaBalance)
  float m_fCurrentAlphaValue;
};

class CCustomBuildingDNPipeline {
  // the plants are lit by the same day and night balance
  friend class CPlantMgr;

  static RxPipeline *ObjPipeline;
  static float m_fDNBalanceParam;
  static uint32 m_AtmDNWorkingIndex;
  static RwBool m_bCameraChange;
  static RwBool m_bDeviceSupportsVS11;
  // real name unknown: named from what it does: steps m_bCameraChange and sets
  // m_AtmDNWorkingIndex (was sub_5d6830)
  friend void UpdateDNWorkingIndex(uint32 index);
  friend void nvc(RpAtomic *pAtomic, RwBool bForce);

public:
  static int32 ms_extraVertColourPluginOffset;

private:
  static RpMaterial *CustomPipeMaterialSetup(RpMaterial *pMaterial,
                                             void *__unused__);
  static void *pluginExtraVertColourConstructorCB(void *object, RwInt32 offset,
                                                  RwInt32 size);
  static void *pluginExtraVertColourDestructorCB(void *object, RwInt32 offset,
                                                 RwInt32 size);
  static RwStream *pluginExtraVertColourStreamReadCB(RwStream *pStream,
                                                     RwInt32 len, void *pData,
                                                     RwInt32 offset,
                                                     RwInt32 size);
  static RwStream *pluginExtraVertColourStreamWriteCB(RwStream *pStream,
                                                      RwInt32 len,
                                                      const void *pData,
                                                      RwInt32 offset,
                                                      RwInt32 size);
  static RwInt32 pluginExtraVertColourStreamGetSizeCB(const void *pData,
                                                      RwInt32 offset,
                                                      RwInt32 size);
  static void CustomPipeRenderCB(RwResEntry *repEntry, void *object,
                                 RwUInt8 type, RwUInt32 flags);
  static RxPipeline *CreateCustomObjPipe();

public:
  CCustomBuildingDNPipeline();
  ~CCustomBuildingDNPipeline();
  static RwBool CreatePipe();
  static void DestroyPipe();
  static RpAtomic *CustomPipeAtomicSetup(RpAtomic *pAtomic);
  static RwBool UsesThisPipeline(RpAtomic *pAtomic);
  static RwBool ExtraVertColourPluginAttach();
  static uint8 *GetExtraVertColourPtr(RpGeometry *pGeom);
  static void SetDNBalanceParam(float b) { m_fDNBalanceParam = b; }
  static float GetDNBalanceParam() { return m_fDNBalanceParam; }
  static void SetFxEnvTexture(RpMaterial *pMaterial, RwTexture *fxTexture);
  static RwTexture *GetFxEnvTexture(RpMaterial *pMaterial);
  static void SetFxEnvShininess(RpMaterial *pMaterial, float envShininess);
  static float GetFxEnvShininess(RpMaterial *pMaterial);
  static void SetFxEnvScale(RpMaterial *pMaterial, float envScaleX,
                            float envScaleY);
  static float GetFxEnvScaleX(RpMaterial *pMaterial);
  static float GetFxEnvScaleY(RpMaterial *pMaterial);
  static void SetFxEnvTransScl(RpMaterial *pMaterial, float envTransX,
                               float envTransY);
  static float GetFxEnvTransSclX(RpMaterial *pMaterial);
  static float GetFxEnvTransSclY(RpMaterial *pMaterial);
};

// 0x5D6830, in CustomBuildingDNPipeline.cpp's chunk: steps m_bCameraChange (&
// 0xF) and sets m_AtmDNWorkingIndex to its argument. Not in Android's source,
// so it keeps its placeholder; CCustomBuildingRenderer::Update calls it with 0.
void UpdateDNWorkingIndex(uint32 index);

// the night vertex colour switch for an atomic and for a clump's atomics
// (CustomBuildingDNPipeline.cpp)
void nvc(RpAtomic *pAtomic, RwBool bForce);
void nvcClump(RpClump *pClump, RwBool bForce);
