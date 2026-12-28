#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "PC_PlantsMgr.h"

#ifdef PLATFORM_3DS
struct PortGrassTriIn;
struct PortGrassTriOut;
struct PortGrassPlantOut;
#endif

class CGrassRenderer {
  static CVector m_vecCameraPos;
  static float m_closeDist;
  static float m_farDist;
  static float m_windBending;

public:
  CGrassRenderer();
  ~CGrassRenderer();
  static bool Initialise();
  static void Shutdown();
  static void AddTriPlant(PPTriPlant *pSrcPlant, uint32 ePlantModelSet);
  static void FlushTriPlantBuffer();
  static RwBool DrawTriPlants(PPTriPlant *triPlants, RwInt32 numTriPlants,
                              RpAtomic **plantModelsTab, RwMatrix *pLTM);

private:
  // DrawTriPlants calls its out-of-line copy (5dab00, labelled
  // calculatePlanLocation in the asm)
  static void GenPointInTriangle(CVector *pRes, const CVector *V1,
                                 const CVector *V2, const CVector *V3, float s,
                                 float t);

public:
  static bool8 SetPlantModelsTab(uint32 index, RpAtomic **plantModels);
  static RpAtomic **GetPlantModelsTab(uint32 index);
  static void SetGlobalCameraPos(const CVector &camPos);
  static void SetCloseFarAlphaDist(float closeDist, float farDist);
  static void
  SetFarFadeDist(float fadeDist); // new (#5777): CPlantMgr::GetRangeScale
  static void SetThinDist(float thinDist); // new (#5777): DrawTriPlants
  static void SetGlobalWindBending(float bending);
  static void SetCurrentScanCode(uint16 currScanCode);
#ifdef PLATFORM_3DS
  static const CVector &PortGetCameraPos() { return m_vecCameraPos; }
  static float PortGetCloseDist() { return m_closeDist; }
  static float PortGetFarDist() { return m_farDist; }
  static float PortGetWindBending() { return m_windBending; }
  static void PortRenderTriFromJob(const PortGrassTriIn &in,
                                   const PortGrassTriOut &out,
                                   const PortGrassPlantOut *plants);
#endif
};

// The plant model sets (CPPTriPlantBuffer's m_pPlantModelsTab), from the DWARF
// (an anonymous enum)
enum {
  PPPLANTBUF_MODEL_SET0,
  PPPLANTBUF_MODEL_SET1,
  PPPLANTBUF_MODEL_SET2,
  PPPLANTBUF_MODEL_SET3,
};

// the plants CPPTriPlantBuffer holds before it draws them (name ours, not the
// original's (unconfirmed))
#define PPTRIPLANT_BUFFER_SIZE 32
// CPPTriPlantBuffer's model sets, one per PPPLANTBUF_MODEL_SET. Real name
// unknown: Android has the literal
#define NUM_PPPLANTBUF_MODEL_SETS 4 // real name unknown
// CGrassRenderer's alpha distances: m_farDist's start value, the ones
// CPlantMgr::Initialise sets, and the distance past the far one over which the
// plants fade out. Real names unknown: Android has the literals
#define GRASS_DEFAULT_FAR_ALPHA_DIST 10.0f // real name unknown
#define GRASS_CLOSE_ALPHA_DIST 3.0f        // real name unknown
#define GRASS_FAR_ALPHA_DIST 60.0f         // real name unknown
#define GRASS_FAR_FADE_DIST 20.0f          // real name unknown
// PS2 Visuals (#5791): the PS2's alpha distances (its CPlantMgr::Initialise's
// SetPlantAlphaDistances(5, 78)). Its grass program fades each plant by
// (far^2 - d^2) / (far^2 - close^2), clamped to 0-1 (PC_PlantsMgr.dsm,
// GRASS_FADE): from 5 m out, gone at 78 m
#define GRASS_PS2_CLOSE_ALPHA_DIST 5.0f
#define GRASS_PS2_FAR_ALPHA_DIST 78.0f
// PS2 Visuals (#5791): the PS2's grass alpha test (GrassBridgeCallBack's
// TEST_1: ATST GEQUAL, AREF 0x3F, AFAIL RGB_ONLY). A texel whose alpha (the
// vertex's times the texture's, the GS's 0x80 being 1.0) is at least 0x3F
// writes its colour and its depth; the others still blend their colour, without
// the depth. PC's alpha is twice the PS2's byte (DrawTriPlants), so its
// reference is twice AREF
#define GRASS_PS2_ALPHA_TEST_REF 0x3F
// #5777: how fast the plants thin out past PC's far distance with the grass
// drawn further (DrawTriPlants): as the square, a plant's share of the screen,
// the number of plants a pixel shows stays about PC's at its far distance. A
// countryside drive at 4.0 (Vulkan, 2560x1440): main 159 fps; the full count
// out there 122; linear 130; squared 153
#define GRASS_THIN_POWER 2.0f

class CPPTriPlantBuffer {
  int32 m_currentIndex;
  PPTriPlant m_Buffer[PPTRIPLANT_BUFFER_SIZE];
  int32 m_plantModelsSet;
  RpAtomic **m_pPlantModelsTab[NUM_PPPLANTBUF_MODEL_SETS];

public:
  // defined in PC_GrassRenderer.cpp at libGTASA's places (:414/:429), not
  // inline (both are strong symbols in libGTASA), with copies at 5db090 and
  // 5dac70: the static initialiser (8508c0) inlines the constructor with only
  // the table's stores, as cl drops the two zero stores to the static there
  CPPTriPlantBuffer();
  ~CPPTriPlantBuffer();
  void Flush();
  PPTriPlant *GetPPTriPlantPtr(int32 amountToAdd);
  void ChangeCurrentPlantModelsSet(int32 newSet);
  void IncreaseBufferIndex(int32 pipeMode, int32 amount);
  void SetPlantModelsSet(int32 set) { m_plantModelsSet = set; }
  int32 GetPlantModelsSet() { return m_plantModelsSet; }
  bool8 SetPlantModelsTab(uint32 index, RpAtomic **pPlantModels);
  RpAtomic **GetPlantModelsTab(uint32 index);
};

// after CPPTriPlantBuffer, as Android's header has it: its copy (5dab00) then
// comes after SetPlantModelsSet and GetPlantModelsSet's (5daae0, 5daaf0), as
// the original's do; in the class it came ahead of them. libGTASA's DWARF
// defines it at PC_GrassRenderer.h:63 and them at :127/:128, so Android's place
// is the evidence, not the DWARF's
inline void CGrassRenderer::GenPointInTriangle(CVector *pRes, const CVector *V1,
                                               const CVector *V2,
                                               const CVector *V3, float s,
                                               float t) {
  if (s + t > 1.0f) {
    s = 1.0f - s;
    t = 1.0f - t;
  }

  const float a = 1.0f - s - t;
  const float b = s;
  const float c = t;

  pRes->x = a * V1->x + b * V2->x + c * V3->x;
  pRes->y = a * V1->y + b * V2->y + c * V3->y;
  pRes->z = a * V1->z + b * V2->z + c * V3->z;
}
