// PC's CCustomBuildingDNPipeline
// (src/Game/Pipes/MBR/CustomBuildingDNPipeline.cpp) on the GL ES 2 renderer
// (#4451): the same code (the night colour plugin, nvc's blend of the day and
// night colours into the prelit ones on the CPU, the env map's material data)
// but for what was D3D9's, which is RWMBR's through
// renderer/glue/custompipes.h. Each such place is marked `PC D3D9:` with what
// PC's did.
#include "Pipes/MBR/CustomBuildingDNPipeline.h"
#include "Pipes/BuildingLightingPS2.h"
#include "Pipes/MBR/CustomCarEnvMapPipeline.h"
#include "Pipes/MBR/CustomPipelinesCommon.h"
#include "RwStuff/MemoryMgr.h"
#include "RwStuff/PipelinePlugin.h"
#include "driver/sky2/skygeomread.h" // #5949
#include "plugin/matfx/effectPipes.h"
#include <math.h>
#include <string.h>

#include "../glue/custompipes.h"

// name ours, not the original's (unconfirmed): the geometry's day and night
// colour tables
#define DNGEOMEXTENSION(_geometry)                                             \
  ((CDNGeomExtension                                                           \
        *)((uint8 *)(_geometry) +                                              \
           CCustomBuildingDNPipeline::ms_extraVertColourPluginOffset))
// the geometry's night colour table. libGTASA's rows put all of
// GetExtraVertColourPtr's and pluginExtraVertColourStreamWriteCB's read of it
// (the slot's address and the load) at one column, after an 8-character cast: a
// macro (#2777), as are pluginExtraVertColourDestructorCB's load (its row's
// whole read at the macro's column) and its NULL store (the address at the
// lvalue's first column, the store at the `=`). real name unknown: named from
// what it reads
#define DNGEOMNIGHTCOLTABLE(_geometry)                                         \
  (DNGEOMEXTENSION(_geometry)->m_pNightColTable)
// the geometry's day colour table: pluginExtraVertColourDestructorCB's load and
// NULL store, as the night table's (#2777). real name unknown: named from what
// it reads (was DNGEOMEXTENSION(pGeom)->m_pDayColTable)
#define DNGEOMDAYCOLTABLE(_geometry)                                           \
  (DNGEOMEXTENSION(_geometry)->m_pDayColTable)

int32 CCustomBuildingDNPipeline::ms_extraVertColourPluginOffset = -1;
// GTASA_RENDER_SET: one renderer of several in one exe (the clang-built Windows
// one, tools/modernrender.py, #4688), where PC's D3D9 set defines it too and
// the game sets it: that one copy, the D3D9 set's, for both
#if !defined(GTASA_RENDER_SET)
float CCustomBuildingDNPipeline::m_fDNBalanceParam = 1.0f;
#endif
// defined last to first of the original's .bss (c02c14-c02c27), as the
// precompiled header lays out the last defined first
RwBool CCustomBuildingDNPipeline::m_bDeviceSupportsVS11;
RxPipeline *CCustomBuildingDNPipeline::ObjPipeline;
uint32 CCustomBuildingDNPipeline::m_AtmDNWorkingIndex;
RwBool CCustomBuildingDNPipeline::m_bCameraChange;

CCustomBuildingDNPipeline::CCustomBuildingDNPipeline() {}

CCustomBuildingDNPipeline::~CCustomBuildingDNPipeline() {}

void CCustomBuildingDNPipeline::DestroyPipe() {
  if (ObjPipeline) {
    RxPipelineDestroy(ObjPipeline);
    ObjPipeline = nullptr;
  }
}

RwBool CCustomBuildingDNPipeline::UsesThisPipeline(RpAtomic *pAtomic) {
  RxPipeline *pPipeline;

  pPipeline = pAtomic->pipeline;
  if (ObjPipeline == pPipeline)
    return TRUE;

  return FALSE;
}

// PC D3D9: DNInstance (PC's instancing, the prelit colours from the night
// table, which nothing refers to), the reinstance callback and
// SetupBuildingLighting (nothing refers to it either) have no use here: RWMBR's
// node instances the vertices itself, and reinstances the prelit colours
// UpdateAtomicPrelitColours locks

void CCustomBuildingDNPipeline::CustomPipeRenderCB(RwResEntry *repEntry,
                                                   void *object, RwUInt8 type,
                                                   RwUInt32 flags) {
  // PC D3D9: unlit and not prelit, the meshes drew black (TFACTOR 0xFF000000):
  // RWMBR's mesh draw does the same. The day and night colours are already in
  // the prelit ones (UpdateAtomicPrelitColours, from nvc), where Android's
  // shader mixes the two tables
  RwInt32 numMeshes = PortPipeGetNumMeshes(repEntry);

  for (RwInt32 mesh = 0; mesh < numMeshes; mesh++) {
    RpMaterial *material = PortPipeGetMeshMaterial(repEntry, mesh);
    CustomEnvMapPipeMaterialData *pEnvMatData = ENVMAPPIPEDATAPTR(material);
    const uint32 matPassMask = CBMATFX_GET_PASS_CFG(material);
    const bool envMap = matPassMask & CBMATFX_ENVMAP_PASS_BIT;

    // PS2 Visuals (#5791): the PS2's colour, UV transform and environment
    // map pass (src/Game/Pipes/BuildingLightingPS2.h), in place of PC's draw
    // and env map stage
    if (CBuildingLightingPS2::IsOn() && (flags & rxGEOMETRY_PRELIT)) {
      const RwBool textured =
          (flags & (rxGEOMETRY_TEXTURED | rxGEOMETRY_TEXTURED2)) &&
          material->texture;
      BuildingPS2Mesh ps2Mesh;
      CBuildingLightingPS2::GetMesh(material, textured, &ps2Mesh);
      PortPipeDrawMeshPS2Building(repEntry, mesh, flags, ps2Mesh.ambient,
                                  ps2Mesh.matColour, ps2Mesh.limit,
                                  ps2Mesh.vertexAlpha, ps2Mesh.uvTransform);
      RpAtomic *atomic = (RpAtomic *)object;
      VehicleShinePS2Pass pass;
      if (CBuildingLightingPS2::GetEnvPass(
              atomic, material,
              (RpGeometryGetFlags(RpAtomicGetGeometry(atomic)) &
               rpGEOMETRYNORMALS)
                  ? TRUE
                  : FALSE,
              &pass))
        PortPipeDrawMeshShinePS2(repEntry, mesh, pass.texture, FALSE, pass.u,
                                 pass.v, pass.w, pass.colour);
      continue;
    }

    if (envMap) {
      // PC D3D9: the env map on texture stage 1 at the camera-space normal,
      // untransformed (the texture matrix PC fills is never set:
      // D3DTTFF_DISABLE), added times the shininess (D3DTA_TFACTOR). Fixed
      // (#5791: a PC bug): PC's D3DTOP_MULTIPLYADD read D3DTA_DIFFUSE, so the
      // vertex colour scaled the map and the shininess was never read
      static const RwReal u[4] = {1.0f, 0.0f, 0.0f, 0.0f};
      static const RwReal v[4] = {0.0f, 1.0f, 0.0f, 0.0f};
      static const RwReal w[4] = {0.0f, 0.0f, 0.0f, 1.0f};

      int32 shininess = pEnvMatData->GetfShininess() * ENVMAP_SHININESS_SCALE;
      if (shininess > 255)
        shininess = 255;

      PortPipeSetEnvMap(pEnvMatData->pEnvTexture, FALSE, u, v, w,
                        (RwUInt8)shininess / 255.0f, 0.0f, 0.0f);
    }

    PortPipeDrawMesh(repEntry, mesh, flags);

    if (envMap)
      PortPipeResetEnvMap();
  }
}

RxPipeline *CCustomBuildingDNPipeline::CreateCustomObjPipe() {
  // PC D3D9: RxNodeDefinitionGetD3D9AtomicAllInOne's node with this render
  // callback (and, with vertex shader 1.1, a reinstance callback of its own;
  // RWMBR's node reinstances what's been locked itself)
  return PortPipeCreateAtomicPipe(CUSTOM_BUILDING_DN_PIPE_ID,
                                  CustomPipeRenderCB, FALSE);
}

// 0x5D6830: not in Android's source, so its name is invented
void UpdateDNWorkingIndex(uint32 index) {
  CCustomBuildingDNPipeline::m_bCameraChange =
      (CCustomBuildingDNPipeline::m_bCameraChange + 1) & 0xF;
  CCustomBuildingDNPipeline::m_AtmDNWorkingIndex = index;
}

// real name unknown: named from what it does: blends the day and night tables
// into the prelit colours (was sub_5d6850) 0x5D6850: blends the night and day
// tables into the geometry's prelit colours. Not in Android's source, where a
// shader does it, so its name is invented. Without the parentheses round the
// products, the fourth copy of the loop cl unrolls loads day[3].red after the
// first fild, and moves one store past one fmul
void UpdateAtomicPrelitColours(RpAtomic *pAtomic, float fBalance) {
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);
  DNGEOMEXTENSION(pGeom)->m_fCurrentDNValue = fBalance;

  RwRGBA *pPrelit = pGeom->preLitLum;
  RwRGBA *pNightTable = DNGEOMEXTENSION(pGeom)->m_pNightColTable;
  RwRGBA *pDayTable = DNGEOMEXTENSION(pGeom)->m_pDayColTable;
  int32 numVertices = pGeom->numVertices;
  RpGeometry *pLocked = RpGeometryLock(pGeom, rpGEOMETRYLOCKPRELIGHT);

  if (fBalance < 0.0f)
    fBalance = 0.0f;
  else if (fBalance > 1.0f)
    fBalance = 1.0f;

  float fInverse = 1.0f - fBalance;
  // PS2 Visuals (#5791): the alpha by the roads' dryness
  // (CBuildingLightingPS2::DNAlphaBalance; off, the balance as PC's)
  const float fAlpha = CBuildingLightingPS2::DNAlphaBalance(fBalance);
  const float fAlphaInverse = 1.0f - fAlpha;
  DNGEOMEXTENSION(pGeom)->m_fCurrentAlphaValue = fAlpha;

  for (int32 i = 0; i < numVertices; i++) {
    pPrelit[i].red =
        (pDayTable[i].red * fInverse) + (pNightTable[i].red * fBalance);
    pPrelit[i].blue =
        (pDayTable[i].blue * fInverse) + (pNightTable[i].blue * fBalance);
    pPrelit[i].green =
        (pDayTable[i].green * fInverse) + (pNightTable[i].green * fBalance);
    pPrelit[i].alpha =
        (pDayTable[i].alpha * fAlphaInverse) + (pNightTable[i].alpha * fAlpha);
  }

  RpGeometryUnlock(pLocked);
}

void *CCustomBuildingDNPipeline::pluginExtraVertColourConstructorCB(
    void *object, RwInt32 offset, RwInt32 size) {
  RpGeometry *pGeom = (RpGeometry *)object;

  if (ms_extraVertColourPluginOffset > 0) {
    // memset, where Android stores NULL three times (#800): its expansion makes
    // its own zero ahead of the address
    // (`xor edx, edx` before `add ecx, eax` in the scheduler's input), which
    // none of the store forms do. Android's three stores share the comparison's
    // zero (`cmp ecx, edx`), and a loop of three, unrolled, has a zero of its
    // own but makes the address first
    memset((uint8 *)pGeom + ms_extraVertColourPluginOffset, 0,
           sizeof(CDNGeomExtension));
  }

  return object;
}

void *CCustomBuildingDNPipeline::pluginExtraVertColourDestructorCB(
    void *object, RwInt32 offset, RwInt32 size) {
  RpGeometry *pGeom = (RpGeometry *)object;

  RwRGBA *pTable = DNGEOMNIGHTCOLTABLE(pGeom);
  if (pTable) {
    CMemoryMgr::Free(pTable);
    DNGEOMNIGHTCOLTABLE(pGeom) = nullptr;
  }

  pTable = DNGEOMDAYCOLTABLE(pGeom);
  if (pTable) {
    CMemoryMgr::Free(pTable);
    DNGEOMDAYCOLTABLE(pGeom) = nullptr;
  }

  return object;
}

// PC's writes the table's first four bytes and then treats them as the pointer
// to write from, where Android's writes from the table itself
RwStream *CCustomBuildingDNPipeline::pluginExtraVertColourStreamWriteCB(
    RwStream *pStream, RwInt32 len, const void *pData, RwInt32 offset,
    RwInt32 size) {
  RpGeometry *pGeom = (RpGeometry *)pData;
  uint8 **pInfo = (uint8 **)DNGEOMNIGHTCOLTABLE(pGeom);

  RwStreamWrite(pStream, pInfo, sizeof(uint32));

  if (!*pInfo)
    return pStream;

  RwStreamWrite(pStream, *pInfo, pGeom->numVertices * sizeof(RwRGBA));

  return pStream;
}

RwInt32 CCustomBuildingDNPipeline::pluginExtraVertColourStreamGetSizeCB(
    const void *pData, RwInt32 offset, RwInt32 size) {
  RpGeometry *pGeom = (RpGeometry *)pData;

  if (pGeom == nullptr)
    return 0;

  const uint32 uiSize =
      sizeof(uint32) + pGeom->numVertices * 2 * sizeof(RwRGBA);
  return uiSize;
}

RwStream *CCustomBuildingDNPipeline::pluginExtraVertColourStreamReadCB(
    RwStream *pStream, RwInt32 len, void *pData, RwInt32 offset, RwInt32 size) {
  RpGeometry *pGeom = (RpGeometry *)pData;
  CDNGeomExtension *pGeomExtension = DNGEOMEXTENSION(pGeom);

  // #5949: a PS2 geometry (the player's own PS2 gta3.img) got its night
  // colours with its native data; the PS2's chunk is skipped
  if (_rpSkyGeometryIsDecoded(pGeom)) {
    RwRGBA *pNight = _rpSkyGeometryTakeNightColours(pGeom);

    if (!RwStreamSkip(pStream, len))
      pStream = nullptr;
    if (pNight != nullptr) {
      const int32 count = pGeom->numVertices;

      pGeomExtension->m_pNightColTable =
          (RwRGBA *)CMemoryMgr::Malloc(count * sizeof(RwRGBA), 0);
      pGeomExtension->m_pDayColTable =
          (RwRGBA *)CMemoryMgr::Malloc(count * sizeof(RwRGBA), 0);
      pGeomExtension->m_fCurrentDNValue = 1.0f;
      memcpy(pGeomExtension->m_pNightColTable, pNight, count * sizeof(RwRGBA));
      if (pGeom->preLitLum != nullptr)
        memcpy(pGeomExtension->m_pDayColTable, pGeom->preLitLum,
               count * sizeof(RwRGBA));
      RwFree(pNight);
    }
    return pStream;
  }

  uint32 trash;
  RwStreamRead(pStream, &trash, sizeof(uint32));

  if (trash) {
    pGeomExtension->m_pNightColTable =
        (RwRGBA *)CMemoryMgr::Malloc(pGeom->numVertices * sizeof(RwRGBA), 0);
    pGeomExtension->m_pDayColTable =
        (RwRGBA *)CMemoryMgr::Malloc(pGeom->numVertices * sizeof(RwRGBA), 0);
    pGeomExtension->m_fCurrentDNValue = 1.0f;
    pGeomExtension->m_fCurrentAlphaValue = 1.0f;

    RwStreamRead(pStream, pGeomExtension->m_pNightColTable,
                 pGeom->numVertices * sizeof(RwRGBA));

    const int32 tableSize = pGeom->numVertices;
    RwRGBA *pColourTable = pGeom->preLitLum;

    if (pColourTable) {
      RwRGBA *pDayTable = DNGEOMEXTENSION(pGeom)->m_pDayColTable;
      RwRGBA *pNightTable = pColourTable;

      for (int32 i = 0; i < tableSize; i++) {
        pDayTable[i].red = pNightTable[i].red;
        pDayTable[i].blue = pNightTable[i].blue;
        pDayTable[i].green = pNightTable[i].green;
        pDayTable[i].alpha = pNightTable[i].alpha;
      }
    }
  }

  return pStream;
}

uint8 *CCustomBuildingDNPipeline::GetExtraVertColourPtr(RpGeometry *pGeom) {
  return (uint8 *)DNGEOMNIGHTCOLTABLE(pGeom);
}

// Android's returns the night table: PC's returns the address of what follows
// the tables. Nothing refers to it
RwRGBA *GetExtraColorPtr(RpGeometry *pGeom) {
  return (RwRGBA *)&DNGEOMEXTENSION(pGeom)->m_fCurrentDNValue;
}

// the material's MatFX environment map texture (its second pass's). cl gives
// the out-of-line copy (0x5D6EB0) its argument in eax
static RwTexture *GetFXMatEnvTexture(RpMaterial *pMaterial) {
  if (!pMaterial)
    return nullptr;

  rpMatFXMaterialData *pMaterialData = *MATFXMATERIALGETDATA(pMaterial);

  RwTexture *envTexture = pMaterialData->data[rpSECONDPASS].data.envMap.texture;
  return envTexture;
}

void CCustomBuildingDNPipeline::SetFxEnvTexture(RpMaterial *pMaterial,
                                                RwTexture *fxTexture) {
  CustomEnvMapPipeMaterialData *pData =
      CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
          ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  // PC's is shaped like Android's CCustomCarEnvMapPipeline::SetFxEnvTexture
  // (the texture read back from pData) and sets the addressing before the
  // filter mode
  if (fxTexture)
    pData->pEnvTexture = fxTexture;
  else
    pData->pEnvTexture = GetFXMatEnvTexture(pMaterial);

  RwTexture *pTexture = pData->pEnvTexture;
  if (pTexture) {
    RwTextureSetAddressing(pTexture, rwTEXTUREADDRESSWRAP);
    RwTextureSetFilterMode(pTexture, rwFILTERLINEAR);
  }
}

RwTexture *CCustomBuildingDNPipeline::GetFxEnvTexture(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return nullptr;

  return pData->pEnvTexture;
}

void CCustomBuildingDNPipeline::SetFxEnvScale(RpMaterial *pMaterial,
                                              float envScaleX,
                                              float envScaleY) {
  CustomEnvMapPipeMaterialData *pData =
      CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
          ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  pData->SetfEnvScaleX(envScaleX);
  pData->SetfEnvScaleY(envScaleY);
}

float CCustomBuildingDNPipeline::GetFxEnvScaleX(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvScaleX();
}

float CCustomBuildingDNPipeline::GetFxEnvScaleY(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvScaleY();
}

void CCustomBuildingDNPipeline::SetFxEnvTransScl(RpMaterial *pMaterial,
                                                 float envTransX,
                                                 float envTransY) {
  CustomEnvMapPipeMaterialData *pData =
      CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
          ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  pData->SetfEnvTransSclX(envTransX);
  pData->SetfEnvTransSclY(envTransY);
}

float CCustomBuildingDNPipeline::GetFxEnvTransSclX(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvTransSclX();
}

float CCustomBuildingDNPipeline::GetFxEnvTransSclY(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvTransSclY();
}

void CCustomBuildingDNPipeline::SetFxEnvShininess(RpMaterial *pMaterial,
                                                  float envShininess) {
  CustomEnvMapPipeMaterialData *pData =
      CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
          ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (pData)
    pData->SetfShininess(envShininess);
}

float CCustomBuildingDNPipeline::GetFxEnvShininess(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfShininess();
}

RwBool CCustomBuildingDNPipeline::CreatePipe() {
  ObjPipeline = CreateCustomObjPipe();
  if (!ObjPipeline)
    return FALSE;

  return TRUE;
}

RpMaterial *
CCustomBuildingDNPipeline::CustomPipeMaterialSetup(RpMaterial *pMaterial,
                                                   void *__unused__) {
  CBMATFX_SET_PASS_CFG(pMaterial, 0);

  const RpMatFXMaterialFlags effects = RpMatFXMaterialGetEffects(pMaterial);
  if (effects == rpMATFXEFFECTENVMAP)
    SetFxEnvTexture(pMaterial, nullptr);

  uint32 passMask = 0;

  if (GetFxEnvShininess(pMaterial) != 0.0f && GetFxEnvTexture(pMaterial))
    passMask |= CBMATFX_ENVMAP_PASS_BIT;

  uint32 matPassMask = CBMATFX_GET_PASS_CFG(pMaterial);
  matPassMask &= ~CBMATFX_PASS_BITS;
  matPassMask |= passMask;
  CBMATFX_SET_PASS_CFG(pMaterial, matPassMask);

  return pMaterial;
}

RpAtomic *CCustomBuildingDNPipeline::CustomPipeAtomicSetup(RpAtomic *pAtomic) {
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);

  RpGeometryForAllMaterials(pGeometry, CustomPipeMaterialSetup, nullptr);
  // PC D3D9: RpD3D9GeometrySetUsageFlags(pGeometry,
  // rpD3D9GEOMETRYUSAGE_DYNAMICPRELIT), a dynamic vertex buffer for the prelit
  // colours nvc changes; RWMBR's arrays have no such hint
  pAtomic->pipeline = ObjPipeline;
  SetPipelineID(pAtomic, CUSTOM_BUILDING_DN_PIPE_ID);

  return pAtomic;
}

// 0x5D7200: not in Android's source, so it keeps the asm's name. Takes a share
// of the atomics each frame, chosen by their address, or them all at once when
// the balance moved further
void nvc(RpAtomic *pAtomic, RwBool bForce) {
  if (pAtomic == nullptr ||
      CCustomBuildingDNPipeline::ObjPipeline != pAtomic->pipeline)
    return;

  // a named single-use float is a paren node (#615 in the scheduler's log),
  // which puts the fsub a cycle later and bForce's load ahead of it, as the
  // original has them (#800)
  // PS2 Visuals (#5791): the PS2's every-frame mix, made again a step at a
  // time with no turns (CBuildingLightingPS2::DNUpdate)
  const CDNGeomExtension *pExtension =
      DNGEOMEXTENSION(RpAtomicGetGeometry(pAtomic));
  const RwInt32 ps2Update = CBuildingLightingPS2::DNUpdate(
      pExtension->m_fCurrentDNValue, pExtension->m_fCurrentAlphaValue,
      CCustomBuildingDNPipeline::m_fDNBalanceParam);
  if (ps2Update > 0 || (ps2Update == 0 && bForce)) {
    UpdateAtomicPrelitColours(pAtomic,
                              CCustomBuildingDNPipeline::m_fDNBalanceParam);
    return;
  }
  if (ps2Update == 0)
    return;

  float fCurrent =
      DNGEOMEXTENSION(RpAtomicGetGeometry(pAtomic))->m_fCurrentDNValue;
  float fDifference =
      fabs(fCurrent - CCustomBuildingDNPipeline::m_fDNBalanceParam);

  if (fDifference > 0.01f || bForce) {
    if ((((uint32)(uintptr_t)pAtomic / sizeof(RpAtomic)) & 0xF) ==
            CCustomBuildingDNPipeline::m_bCameraChange ||
        CCustomBuildingDNPipeline::m_AtmDNWorkingIndex || bForce ||
        fDifference > 0.3f)
      UpdateAtomicPrelitColours(pAtomic,
                                CCustomBuildingDNPipeline::m_fDNBalanceParam);
  }
}

// 0x5D72A0: not in Android's source, so its name is invented
// real name unknown: named after nvc, which it calls for each atomic (was
// sub_5d72a0)
static RpAtomic *nvcCB(RpAtomic *pAtomic, void *pData) {
  nvc(pAtomic, *(RwBool *)pData);
  return pAtomic;
}

// 0x5D72C0: not in Android's source, so its name is invented
// real name unknown: named after nvc: the clump's version (was sub_5d72c0)
void nvcClump(RpClump *pClump, RwBool bForce) {
  RpClumpForAllAtomics(pClump, nvcCB, &bForce);
}

RwBool CCustomBuildingDNPipeline::ExtraVertColourPluginAttach() {
  ms_extraVertColourPluginOffset = -1;

  ms_extraVertColourPluginOffset = RpGeometryRegisterPlugin(
      sizeof(CDNGeomExtension), rwID_EXTRAVERTCOLOURPLUGIN,
      pluginExtraVertColourConstructorCB, pluginExtraVertColourDestructorCB,
      nullptr);
  if (ms_extraVertColourPluginOffset != -1) {
    if (RpGeometryRegisterPluginStream(
            rwID_EXTRAVERTCOLOURPLUGIN, pluginExtraVertColourStreamReadCB,
            pluginExtraVertColourStreamWriteCB,
            pluginExtraVertColourStreamGetSizeCB) < 0)
      ms_extraVertColourPluginOffset = -1;
  }

  return ms_extraVertColourPluginOffset != -1;
}
