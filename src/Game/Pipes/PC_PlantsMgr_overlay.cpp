#include "../Core/FileLoader.h"
#include "../Core/FileMgr.h"
#include "../Core/SurfaceTable.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/color.h"
#include "../RwStuff/TxdStore.h"
#include "../RwStuff/handy.h"
#include "../VU/CustomGrassPipe/PlantSurfPropMgr.h"
#include "PC_GrassRenderer.h"
#include "PC_PlantsMgr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// the original's file works out Camera.h's constants at startup (8509a0, #383)
#include "../Core/Camera.h"
#ifdef PLATFORM_3DS
#include "heap_rescue_3ds.h"
#endif

// The numbers left bare in this file (#4452): LoadPlantsDat's `case`s are
// plants.dat's columns in order (NUM_PLANT_CONFIG_FIELDS of them, each case
// naming its field), the grass sets' subscripts are the four slots' and
// models', written out one by one as Android has them, and the rest are buffer
// sizes, full white and the streaming space made for the grass models

// PC's grass models and textures, which CPlantMgr::Initialise loads: the
// original has these functions from 5dd040, between PC_PlantsMgr.cpp's last
// (CPlantMgr::Update) and this file's, and Initialise after ReloadConfig
// (5dd910), and tex_gras07Si at c09174, this file's .bss (its own section comes
// after PC_PlantsMgr.cpp's function statics). So they were in this file:
// Initialise calls loadGrassModelSet with a convention cl only gives a static
// of the same object.
static RwTexture *tex_gras07Si;

static RpClump *ReadGrassClump(const char *pPath) {
  RpClump *pClump = nullptr;
  RwStream *pStream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, pPath);

  if (pStream && RwStreamFindChunk(pStream, rwID_CLUMP, nullptr, nullptr))
    pClump = RpClumpStreamRead(pStream);

  RwStreamClose(pStream, nullptr);

  return pClump;
}

static RwTexture *ReadGrassTexture(const char *pName, const char *pMask) {
  RwTexture *pTexture = RwTextureRead(pName, pMask);
  RwTextureSetFilterMode(pTexture, rwFILTERLINEAR);
  RwTextureSetAddressing(pTexture, rwTEXTUREADDRESSWRAP);
  return pTexture;
}

static RpMaterial *setGrassMaterial(RpMaterial *pMaterial, void *pData) {
  RwRGBA *pColor = (RwRGBA *)pData;
  pMaterial->color = *pColor;
  RpMaterialSetTexture(pMaterial, tex_gras07Si);
  return pMaterial;
}

static void setGrassMaterials(RpAtomic *pAtomic, RwRGBA color) {
  RpGeometryForAllMaterials(RpAtomicGetGeometry(pAtomic), setGrassMaterial,
                            &color);
}

// The loop walks a copy of each triangle pointer: the original copies
// pTriangles into esi ahead of the loop's test
// (`rep movsd; mov esi, eax; jle`) and keeps the new array as a difference from
// it. Indexed with i, cl walks the new array instead and copies it inside the
// test; with the two copies declared the other way round it's 24 bytes off.
static RpAtomic *copyAtomicGeometry(RpAtomic *pAtomic) {
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);

  if (RpGeometryGetFlags(pGeometry) & rpGEOMETRYPRELIT)
    return pAtomic;

  int32 numVertices = pGeometry->numVertices;
  int32 numTriangles = pGeometry->numTriangles;
  RpMorphTarget *pMorphTarget = pGeometry->morphTarget;

  RpGeometry *pNewGeometry = RpGeometryCreate(
      numVertices, numTriangles,
      rpGEOMETRYTRISTRIP | rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT);
  RwTexCoords *pTexCoords = pGeometry->texCoords[0];
  RwTexCoords *pNewTexCoords = pNewGeometry->texCoords[0];

  memcpy(pNewGeometry->morphTarget->verts, pMorphTarget->verts,
         numVertices * sizeof(RwV3d));
  memcpy(pNewTexCoords, pTexCoords, numVertices * sizeof(RwTexCoords));

  RpTriangle *pTriangles = pGeometry->triangles;
  RpTriangle *pNewTriangles = pNewGeometry->triangles;
  memcpy(pNewTriangles, pTriangles, numTriangles * sizeof(RpTriangle));

  RpTriangle *pTri = pTriangles;
  RpTriangle *pNewTri = pNewTriangles;
  for (int32 i = 0; i < numTriangles; i++) {
    RpGeometryTriangleSetMaterial(
        pNewGeometry, pNewTri, RpGeometryTriangleGetMaterial(pGeometry, pTri));
    pTri++;
    pNewTri++;
  }

  RpGeometryUnlock(pNewGeometry);
  pNewGeometry->flags |= rpGEOMETRYPOSITIONS;
  RpAtomicSetGeometry(pAtomic, pNewGeometry, rpATOMICSAMEBOUNDINGSPHERE);

  return pAtomic;
}

#ifndef PLATFORM_3DS
// PS2 Visuals (#5791): the PS2's grass meshes (its InstanceGrassMesh) take the
// first 32 indices of the model's first mesh, a strip in the file, as 8 strips
// of 4 vertices each: 8 quads, apart from each other. grass1_ to grass3_ are
// laid out for that (as one strip, they'd join the quads with triangles of
// their own). Here as 16 triangles, each quad's two in the strip's facing; the
// copy is prelit and textured, as copyAtomicGeometry's
#define GRASS_PS2_MESH_VERTICES 32 // the PS2's numGrassModelVertices
#define GRASS_PS2_QUAD_VERTICES 4

static bool8 copyAtomicGeometryPS2Quads(RpAtomic *pAtomic) {
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
  const RpMeshHeader *pHeader = pGeometry->mesh;
  if (!pHeader || pHeader->numMeshes == 0)
    return false;
  const RpMesh *pMesh = (const RpMesh *)(pHeader + 1);
  if (pMesh->numIndices < GRASS_PS2_MESH_VERTICES)
    return false;

  const int32 numVertices = pGeometry->numVertices;
  const int32 numQuads = GRASS_PS2_MESH_VERTICES / GRASS_PS2_QUAD_VERTICES;
  for (int32 i = 0; i < GRASS_PS2_MESH_VERTICES; i++)
    if (pMesh->indices[i] >= numVertices)
      return false;

  RpGeometry *pNewGeometry = RpGeometryCreate(
      numVertices, numQuads * 2, rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT);
  if (!pNewGeometry)
    return false;
  memcpy(pNewGeometry->morphTarget->verts, pGeometry->morphTarget->verts,
         numVertices * sizeof(RwV3d));
  memcpy(pNewGeometry->texCoords[0], pGeometry->texCoords[0],
         numVertices * sizeof(RwTexCoords));

  RpTriangle *pNewTri = pNewGeometry->triangles;
  for (int32 q = 0; q < numQuads; q++) {
    const RxVertexIndex *pQuad = pMesh->indices + q * GRASS_PS2_QUAD_VERTICES;
    RpGeometryTriangleSetVertexIndices(pNewGeometry, pNewTri, pQuad[0],
                                       pQuad[1], pQuad[2]);
    RpGeometryTriangleSetMaterial(pNewGeometry, pNewTri, pMesh->material);
    pNewTri++;
    RpGeometryTriangleSetVertexIndices(pNewGeometry, pNewTri, pQuad[1],
                                       pQuad[3], pQuad[2]);
    RpGeometryTriangleSetMaterial(pNewGeometry, pNewTri, pMesh->material);
    pNewTri++;
  }

  RpGeometryUnlock(pNewGeometry);
  pNewGeometry->flags |= rpGEOMETRYPOSITIONS;
  RpAtomicSetGeometry(pAtomic, pNewGeometry, rpATOMICSAMEBOUNDINGSPHERE);
  RpGeometryDestroy(pNewGeometry); // the atomic's reference keeps it

  return true;
}
#endif

static bool8 setGeometryPreLitLum(RpGeometry *pGeometry, CRGBA color) {
  if (!(RpGeometryGetFlags(pGeometry) & rpGEOMETRYPRELIT))
    return false;

  RpGeometryLock(pGeometry, rpGEOMETRYLOCKALL);

  uint32 *pPreLit = (uint32 *)pGeometry->preLitLum;
  if (pPreLit) {
    int32 numVertices = pGeometry->numVertices;
    uint32 value = *(uint32 *)&color;
    for (int32 i = 0; i < numVertices; i++)
      pPreLit[i] = value;
  }

  RpGeometryUnlock(pGeometry);

  return true;
}

// CPlantMgr::Initialise passes ppAtomics and ppNames in ecx and eax. The
// geometry keeps its prelit colours (set to white here) and drops its normals
// and lighting, as the mask the original clears (0x30) says.
#ifdef PLATFORM_3DS
static bool8 loadGrassModelSet(RpAtomic **ppAtomics, const char **ppNames) {
  PortHeapRequiredScope cloneScope;
#else
// PS2 Visuals (#5791): bPS2Quads makes the PS2's 8 quads of each model
// (copyAtomicGeometryPS2Quads), and a model that doesn't load or doesn't fit
// fails the set, where PC's would crash
static bool8 loadGrassModelSet(RpAtomic **ppAtomics, const char **ppNames,
                               bool8 bPS2Quads = false) {
#endif
  char path[128];
  RwRGBA color = {0, 0, 0, 50};

  for (int32 i = 0; i < NUM_PLANT_MODELS_PER_SET; i++) {
    sprintf(path, "models\\grass\\%s", ppNames[i]);

    RpClump *pClump = ReadGrassClump(path);
#ifndef PLATFORM_3DS
    if (bPS2Quads && !pClump)
      return false;
#endif
    RpAtomic *pAtomic = GetFirstAtomic(pClump);
#ifndef PLATFORM_3DS
    if (bPS2Quads && !pAtomic) {
      RpClumpDestroy(pClump);
      return false;
    }
#endif

    SetFilterModeOnAtomicsTextures(pAtomic, rwFILTERMIPLINEAR);
#ifdef PLATFORM_3DS
    copyAtomicGeometry(pAtomic);
#else
    if (!bPS2Quads)
      copyAtomicGeometry(pAtomic);
    else if (!copyAtomicGeometryPS2Quads(pAtomic)) {
      RpClumpDestroy(pClump);
      return false;
    }
#endif

    RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
    RpGeometryLock(pGeometry, rpGEOMETRYLOCKALL);
    RpGeometrySetFlags(pGeometry, (RpGeometryGetFlags(pGeometry) &
                                   ~(rpGEOMETRYNORMALS | rpGEOMETRYLIGHT)) |
                                      rpGEOMETRYMODULATEMATERIALCOLOR);
    RpGeometryUnlock(pGeometry);

    setGeometryPreLitLum(pGeometry, CRGBA(255, 255, 255, 255));

    setGrassMaterials(pAtomic, color);

    RpAtomic *pClone = RpAtomicClone(pAtomic);
    RpClumpDestroy(pClump);

    SetFilterModeOnAtomicsTextures(pClone, rwFILTERLINEAR);
    RpAtomicSetFrame(pClone, RwFrameCreate());

    ppAtomics[i] = pClone;
  }

  return true;
}

CPlantSurfProp *CPlantSurfPropMgr::AllocSurfProperties(uint16 nSurfaceType,
                                                       bool8 restartAlloc) {
  if (restartAlloc) {
    m_countSurfPropsAllocated = 0;
    return nullptr;
  }

  if (m_countSurfPropsAllocated >= PLANTSURFPROP_MAX_PROPS) {
    return nullptr;
  }

  CPlantSurfProp *pSurfProp = &m_SurfPropTab[m_countSurfPropsAllocated];
  m_countSurfPropsAllocated++;

  m_SurfPropPtrTab[nSurfaceType] = pSurfProp;

  return pSurfProp;
}

// Android's is empty. PC's reads data\plants.dat: one surface's plant per line,
// as 18 fields
bool8 CPlantSurfPropMgr::LoadPlantsDat(const char *pFilename) {
  CFileMgr::SetDir("DATA");
  s_native fd = CFileMgr::OpenFile(pFilename, "r");
  CFileMgr::SetDir("");

  int32 lineNum = 0;
  char *pLine;
  while ((pLine = CFileLoader::LoadLine(fd)) != nullptr) {
    lineNum++;

    if (!strcmp(pLine, ";the end"))
      break;

    if (pLine[0] == ';')
      continue;

    uint32 field = 0;
    char delimiters[] = " \t";
    char *pToken = strtok(pLine, delimiters);
    CPlantSurfProp *pSurfProp = nullptr;
    CPlantSurfPropPlantData *pPlantData = nullptr;
    do {
      switch (field) {
      case 0: {
        uint16 nSurfaceType = g_surfaceInfos.GetSurfaceIdFromName(pToken);
        if (nSurfaceType == 0) {
          char errorMsg[128];
          sprintf(errorMsg,
                  "Unknown surface name '%s' in 'Plants.dat' (line %d)! See "
                  "Andrzej to fix this.",
                  pToken, lineNum);
          return false;
        }

        pSurfProp = GetSurfProperties(nSurfaceType);
        if (pSurfProp == nullptr) {
          pSurfProp = AllocSurfProperties(nSurfaceType, false);
          if (pSurfProp == nullptr)
            return false;
        }
        break;
      }
      case 1: {
        uint16 nPlant = atoi(pToken);
        if (nPlant > 2)
          nPlant = 0;
        pPlantData = &pSurfProp->m_PlantData[nPlant];
        break;
      }
      case 2:
        pSurfProp->m_nPlantSlotID = atoi(pToken);
        break;
      case 3:
        pPlantData->m_nModelID = atoi(pToken);
        break;
      case 4:
        pPlantData->m_nTextureID = atoi(pToken);
        break;
      case 5:
        pPlantData->m_rgbaColor.red = atoi(pToken);
        break;
      case 6:
        pPlantData->m_rgbaColor.green = atoi(pToken);
        break;
      case 7:
        pPlantData->m_rgbaColor.blue = atoi(pToken);
        break;
      case 8:
        pPlantData->m_nIntensity = atoi(pToken);
        break;
      case 9:
        pPlantData->m_nIntensityVar = atoi(pToken);
        break;
      case 10:
        pPlantData->m_rgbaColor.alpha = atoi(pToken);
        break;
      case 11:
        pPlantData->m_fScaleXY = atof(pToken);
        break;
      case 12:
        pPlantData->m_fScaleZ = atof(pToken);
        break;
      case 13:
        pPlantData->m_fScaleVarXY = atof(pToken);
        break;
      case 14:
        pPlantData->m_fScaleVarZ = atof(pToken);
        break;
      case 15:
        pPlantData->m_fWindBendScale = atof(pToken);
        break;
      case 16:
        pPlantData->m_fWindBendVar = atof(pToken);
        break;
      case 17:
        pPlantData->m_fDensity = atof(pToken);
        break;
      }

      pToken = strtok(nullptr, delimiters);
      field++;
    } while (pToken);

    if (field < NUM_PLANT_CONFIG_FIELDS)
      return false;
  }

  CFileMgr::CloseFile(fd);
  return true;
}

bool CGrassRenderer::Initialise() { return true; }

bool8 CPlantSurfPropMgr::Initialise() {
  AllocSurfProperties(0, true);

  for (int32 i = 0; i < PLANTSURFPROP_NUM_SURFACE_TYPES; i++)
    m_SurfPropPtrTab[i] = nullptr;

  for (int32 i = 0; i < PLANTSURFPROP_MAX_PROPS; i++) {
    CPlantSurfProp *pSurfProp = &m_SurfPropTab[i];

    pSurfProp->m_nPlantSlotID = 0;

    for (int32 n = 0; n < PLANTSURFPROP_NUM_PLANTS; n++) {
      pSurfProp->m_PlantData[n].m_nModelID = 0xFFFF;

      pSurfProp->m_PlantData[n].m_nTextureID = 0;
      pSurfProp->m_PlantData[n].m_rgbaColor = CRGBA(255, 255, 255, 255);

      pSurfProp->m_PlantData[n].m_nIntensity = 255;
      pSurfProp->m_PlantData[n].m_nIntensityVar = 0;

      pSurfProp->m_PlantData[n].m_fScaleXY = 1.0f;
      pSurfProp->m_PlantData[n].m_fScaleZ = 1.0f;

      pSurfProp->m_PlantData[n].m_fScaleVarXY = 0.0f;
      pSurfProp->m_PlantData[n].m_fScaleVarZ = 0.0f;
      pSurfProp->m_PlantData[n].m_fWindBendScale = 0.0f;
      pSurfProp->m_PlantData[n].m_fWindBendVar = 0.0f;
      pSurfProp->m_PlantData[n].m_fDensity = 0.0f;
    }
  }

  // PC loads the plants here, where Android's Initialise ends with the defaults
  return LoadPlantsDat("PLANTS.DAT") != false;
}

bool8 CPlantMgr::ReloadConfig() {
  // PC stops if the surface properties don't load
  if (!CPlantSurfPropMgr::Initialise())
    return false;

  for (int32 i = 0; i < NUM_PLANT_SLOTS; i++)
    m_CloseLocTriListHead[i] = nullptr;

  m_UnusedLocTriListHead = &m_LocTrisTab[0];

  for (int32 i = 0; i < MAX_NUM_PLANT_LOCTRIS; i++) {
    CPlantLocTri *pLocTri = &m_LocTrisTab[i];

    // Android zeroes each coordinate; PC copies a zero vector, which cl builds
    // once on the stack
    pLocTri->m_V1 = CVector(0.0f, 0.0f, 0.0f);
    pLocTri->m_V2 = CVector(0.0f, 0.0f, 0.0f);
    pLocTri->m_V3 = CVector(0.0f, 0.0f, 0.0f);
    pLocTri->m_Center = CVector(0.0f, 0.0f, 0.0f);

    pLocTri->m_nSurfaceType = 0;
    for (int32 n = 0; n < PLANTSURFPROP_NUM_PLANTS; n++)
      pLocTri->m_nMaxNumPlants[n] = 0;

    // The links are set through the array with an if each, where Android has
    // ternaries through pLocTri: the original stores the next link at [i * 54h
    // + m_LocTrisTab + 4Ch] where pLocTri's fields above go through its
    // register, and the i == 0 arm stores straight to
    // m_LocTrisTab[0].m_pPrevTri, which only a store of its own in that arm,
    // written through the array, gives (cl folds the index there)
    if (i == 0)
      m_LocTrisTab[i].m_pPrevTri = nullptr;
    else
      m_LocTrisTab[i].m_pPrevTri = &m_LocTrisTab[i - 1];

    if (i == MAX_NUM_PLANT_LOCTRIS - 1)
      m_LocTrisTab[i].m_pNextTri = nullptr;
    else
      m_LocTrisTab[i].m_pNextTri = &m_LocTrisTab[i + 1];
  }

  m_CloseColEntListHead = nullptr;
  m_UnusedColEntListHead = &m_ColEntCacheTab[0];

  for (int32 i = 0; i < MAX_NUM_PLANT_COLENTRIES; i++) {
    CPlantColEntEntry *pEntry = &m_ColEntCacheTab[i];

    pEntry->m_pEntity = nullptr;
    pEntry->m_LocTriArray = nullptr;
    pEntry->m_nNumTris = 0;
#ifdef PLATFORM_3DS
    pEntry->m_nNumLocTris = 0;
#endif

    // the links through the array with an if each, as above: the i == 0 arm
    // stores straight to m_ColEntCacheTab[0]
    if (i == 0)
      m_ColEntCacheTab[i].m_pPrevEntry = nullptr;
    else
      m_ColEntCacheTab[i].m_pPrevEntry = &m_ColEntCacheTab[i - 1];

    if (i == MAX_NUM_PLANT_COLENTRIES - 1)
      m_ColEntCacheTab[i].m_pNextEntry = nullptr;
    else
      m_ColEntCacheTab[i].m_pNextEntry = &m_ColEntCacheTab[i + 1];
  }

  return true;
}

bool8 CPlantMgr::Initialise() {
  if (!ReloadConfig())
    return false;

  CStreaming::MakeSpaceFor(0x8800);
  CStreaming::ImGonnaUseStreamingMemory();
  CTxdStore::PushCurrentTxd();

  int32 txdSlot = CTxdStore::FindTxdSlot("grass_pc");
  if (txdSlot == -1)
    txdSlot = CTxdStore::AddTxdSlot("grass_pc");

  CTxdStore::LoadTxd(txdSlot, "models\\grass\\plant1.txd");
  CTxdStore::AddRef(txdSlot);
  CTxdStore::SetCurrentTxd(txdSlot);

  PC_PlantTextureTab0[0] = ReadGrassTexture("txgrass0_0", nullptr);
  PC_PlantTextureTab0[1] = ReadGrassTexture("txgrass0_1", nullptr);
  PC_PlantTextureTab0[2] = ReadGrassTexture("txgrass0_2", nullptr);
  PC_PlantTextureTab0[3] = ReadGrassTexture("txgrass0_3", nullptr);
  PC_PlantTextureTab1[0] = ReadGrassTexture("txgrass1_0", nullptr);
  PC_PlantTextureTab1[1] = ReadGrassTexture("txgrass1_1", nullptr);
  PC_PlantTextureTab1[2] = ReadGrassTexture("txgrass1_2", nullptr);
  PC_PlantTextureTab1[3] = ReadGrassTexture("txgrass1_3", nullptr);
  tex_gras07Si = ReadGrassTexture("gras07Si", nullptr);

  CTxdStore::PopCurrentTxd();
  CStreaming::IHaveUsedStreamingMemory();

  PC_PlantSlotTextureTab[0] = PC_PlantTextureTab0;
  PC_PlantSlotTextureTab[1] = PC_PlantTextureTab1;
  PC_PlantSlotTextureTab[2] = PC_PlantTextureTab0;
  PC_PlantSlotTextureTab[3] = PC_PlantTextureTab1;

  const char *grass0[NUM_PLANT_MODELS_PER_SET] = {
      "grass0_1.dff", "grass0_2.dff", "grass0_3.dff", "grass0_4.dff"};
  if (!loadGrassModelSet(PC_PlantModelsTab0, grass0))
    return false;

  const char *grass1[NUM_PLANT_MODELS_PER_SET] = {
      "grass1_1.dff", "grass1_2.dff", "grass1_3.dff", "grass1_4.dff"};
  if (!loadGrassModelSet(PC_PlantModelsTab1, grass1))
    return false;

  PC_PlantModelSlotTab[0] = PC_PlantModelsTab0;
  PC_PlantModelSlotTab[1] = PC_PlantModelsTab1;
  PC_PlantModelSlotTab[2] = PC_PlantModelsTab0;
  PC_PlantModelSlotTab[3] = PC_PlantModelsTab1;

#ifndef PLATFORM_3DS
  // PS2 Visuals (#5791): the sets the PS2 draws, grass2_ and grass3_ as its 8
  // quads (CPlantMgr::Render's SelectPlantModels). If they don't load, PC's
  // sets stay
  const char *grass2[NUM_PLANT_MODELS_PER_SET] = {
      "grass2_1.dff", "grass2_2.dff", "grass2_3.dff", "grass2_4.dff"};
  const char *grass3[NUM_PLANT_MODELS_PER_SET] = {
      "grass3_1.dff", "grass3_2.dff", "grass3_3.dff", "grass3_4.dff"};
  if (!loadGrassModelSet(PC_PlantModelsTab2, grass2, true) ||
      !loadGrassModelSet(PC_PlantModelsTab3, grass3, true)) {
    for (int32 i = 0; i < NUM_PLANT_MODELS_PER_SET * 2; i++) {
      RpAtomic *&pAtomic =
          i < NUM_PLANT_MODELS_PER_SET
              ? PC_PlantModelsTab2[i]
              : PC_PlantModelsTab3[i - NUM_PLANT_MODELS_PER_SET];
      if (!pAtomic)
        continue;
      RwFrame *pFrame = RpAtomicGetFrame(pAtomic);
      RpAtomicSetFrame(pAtomic, nullptr);
      RwFrameDestroy(pFrame);
      RpAtomicDestroy(pAtomic);
      pAtomic = nullptr;
    }
  }
#endif

  CGrassRenderer::SetPlantModelsTab(0, PC_PlantModelSlotTab[0]);
  CGrassRenderer::SetPlantModelsTab(1, PC_PlantModelSlotTab[0]);
  CGrassRenderer::SetPlantModelsTab(2, PC_PlantModelSlotTab[0]);
  CGrassRenderer::SetPlantModelsTab(3, PC_PlantModelSlotTab[0]);
  CGrassRenderer::SetCloseFarAlphaDist(GRASS_CLOSE_ALPHA_DIST,
                                       GRASS_FAR_ALPHA_DIST);

  return true;
}
