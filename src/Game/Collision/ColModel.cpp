#include "ColModel.h"
#include "../../Game/Control/Route.h"
#include "../Core/General.h"
#include "../Core/Pools.h"
#include "../RwStuff/MemoryMgr.h"
#include "ColTriangle.h"
#include "Collision.h"
// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (849150-8491f0, between streaming.cpp's and ColStore.cpp's, into
// 96553c-965550, #383), so PC's Pools.h or Collision.h reached both headers
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"
#ifdef PLATFORM_3DS
#include "coll_select_3ds.h"
#endif

// Android's place (ColModel.cpp:10): CBox's and CSphere's implicit constructors
// come out here, at their first user, as the original's two at 40f010 and
// 40f020 do, and the constructor waits (#3750, std) Matches but for the
// encoding: cl addresses the temporaries as [esp + 0] with a zero byte, and the
// original as [esp]; a named local, one local reused and the setters' form
// leave it as it is
CBoundingBox::CBoundingBox() {
  m_boxBound.m_vecMin = CVector(1.0f, 1.0f, 1.0f);
  m_boxBound.m_vecMax = CVector(-1.0f, -1.0f, -1.0f);
}

CCollisionData::CCollisionData()
    : m_nNoOfSpheres(0), m_nNoOfBoxes(0), m_nNoOfTriangles(0), m_nNoOfLines(0),
      m_useDisksNotLines(false), m_useColModelSections(false),
      m_hasShadowTris(false), m_pSphereArray(nullptr), m_pBoxArray(nullptr),
      m_pLineArray(nullptr), m_pTriCompressedVectorArray(nullptr),
      m_pTriangleArray(nullptr), m_pTrianglePlaneArray(nullptr),
      m_nNoOfShadTriangles(0), m_nNoOfShadTriangleVerts(0),
      m_pTriCompressedShadVectorArray(nullptr), m_pShadTriangleArray(nullptr) {}

// the counts and arrays are cleared with the lines second, where Android's
// clears them third
void CCollisionData::RemoveCollisionVolumes() {
  if (m_pSphereArray)
    CMemoryMgr::Free(m_pSphereArray);

  if (m_pLineArray)
    CMemoryMgr::Free(m_pLineArray);

  if (m_pBoxArray)
    CMemoryMgr::Free(m_pBoxArray);

  if (m_pTriCompressedVectorArray)
    CMemoryMgr::Free(m_pTriCompressedVectorArray);

  if (m_pTriangleArray)
    CMemoryMgr::Free(m_pTriangleArray);

  if (m_pShadTriangleArray)
    CMemoryMgr::Free(m_pShadTriangleArray);

  if (m_pTriCompressedShadVectorArray)
    CMemoryMgr::Free(m_pTriCompressedShadVectorArray);

  CCollision::RemoveTrianglePlanes(this);

  m_nNoOfSpheres = 0;
  m_nNoOfLines = 0;
  m_nNoOfBoxes = 0;
  m_nNoOfTriangles = 0;

  m_pSphereArray = nullptr;
  m_pLineArray = nullptr;
  m_pBoxArray = nullptr;
  m_pTriCompressedVectorArray = nullptr;
  m_pTriangleArray = nullptr;

  m_pShadTriangleArray = nullptr;
  m_pTriCompressedShadVectorArray = nullptr;
}

// Matches but for two loop heads: cl pads the sphere and triangle copy loops to
// 16 bytes (a jmp over lea ecx, [ecx]), and the original doesn't, though it
// pads the others the same way
CCollisionData &CCollisionData::Copy(const CCollisionData &cCol) {
  uint32 i;
#ifdef PLATFORM_3DS
  PORT_COLL_SELECT_CHANGED(this);
#endif

  if (cCol.m_nNoOfSpheres == 0) {
    m_nNoOfSpheres = 0;
    if (m_pSphereArray)
      CMemoryMgr::Free(m_pSphereArray);
    m_pSphereArray = nullptr;
  } else {
    if (m_nNoOfSpheres != cCol.m_nNoOfSpheres) {
      m_nNoOfSpheres = cCol.m_nNoOfSpheres;
      if (m_pSphereArray)
        CMemoryMgr::Free(m_pSphereArray);
      m_pSphereArray = (CColSphere *)CMemoryMgr::Malloc(
          m_nNoOfSpheres * sizeof(CColSphere), 0);
    }
    for (i = 0; i < (uint32)m_nNoOfSpheres; i++)
      m_pSphereArray[i] = cCol.m_pSphereArray[i];
  }

  if (cCol.m_nNoOfLines == 0) {
    m_nNoOfLines = 0;
    if (m_pLineArray)
      CMemoryMgr::Free(m_pLineArray);
    m_pLineArray = nullptr;
  } else if (cCol.m_useDisksNotLines) {
    if (m_nNoOfDisks != cCol.m_nNoOfDisks || !m_useDisksNotLines) {
      m_nNoOfDisks = cCol.m_nNoOfDisks;
      if (m_pDiskArray)
        CMemoryMgr::Free(m_pDiskArray);
      m_pDiskArray =
          (CColDisk *)CMemoryMgr::Malloc(m_nNoOfDisks * sizeof(CColDisk), 0);
    }
    for (i = 0; i < (uint32)m_nNoOfDisks; i++)
      m_pDiskArray[i] = cCol.m_pDiskArray[i];
  } else {
    if (m_nNoOfLines != cCol.m_nNoOfLines || m_useDisksNotLines) {
      m_nNoOfLines = cCol.m_nNoOfLines;
      if (m_pLineArray)
        CMemoryMgr::Free(m_pLineArray);
      m_pLineArray =
          (CColLine *)CMemoryMgr::Malloc(m_nNoOfLines * sizeof(CColLine), 0);
    }
    for (i = 0; i < (uint32)m_nNoOfLines; i++)
      m_pLineArray[i] = cCol.m_pLineArray[i];
  }

  m_useDisksNotLines = cCol.m_useDisksNotLines;
  m_hasShadowTris = cCol.m_hasShadowTris;

  if (cCol.m_nNoOfBoxes == 0) {
    m_nNoOfBoxes = 0;
    if (m_pBoxArray)
      CMemoryMgr::Free(m_pBoxArray);
    m_pBoxArray = nullptr;
  } else {
    if (m_nNoOfBoxes != cCol.m_nNoOfBoxes) {
      m_nNoOfBoxes = cCol.m_nNoOfBoxes;
      if (m_pBoxArray)
        CMemoryMgr::Free(m_pBoxArray);
      m_pBoxArray =
          (CColBox *)CMemoryMgr::Malloc(m_nNoOfBoxes * sizeof(CColBox), 0);
    }
    for (i = 0; i < (uint32)m_nNoOfBoxes; i++)
      m_pBoxArray[i] = cCol.m_pBoxArray[i];
  }

  if (cCol.m_nNoOfTriangles == 0) {
    m_nNoOfTriangles = 0;
    if (m_pTriangleArray)
      CMemoryMgr::Free(m_pTriangleArray);
    m_pTriangleArray = nullptr;
    if (m_pTriCompressedVectorArray)
      CMemoryMgr::Free(m_pTriCompressedVectorArray);
    m_pTriCompressedVectorArray = nullptr;
  } else {
    uint16 nCompressedEntries = 0;
    for (i = 0; i < (uint32)cCol.m_nNoOfTriangles; i++) {
      if (cCol.m_pTriangleArray[i].m_nIndex1 > nCompressedEntries)
        nCompressedEntries = cCol.m_pTriangleArray[i].m_nIndex1;
      if (cCol.m_pTriangleArray[i].m_nIndex2 > nCompressedEntries)
        nCompressedEntries = cCol.m_pTriangleArray[i].m_nIndex2;
      if (cCol.m_pTriangleArray[i].m_nIndex3 > nCompressedEntries)
        nCompressedEntries = cCol.m_pTriangleArray[i].m_nIndex3;
    }
    nCompressedEntries++;

    if (m_pTriCompressedVectorArray)
      CMemoryMgr::Free(m_pTriCompressedVectorArray);

    if (nCompressedEntries > 0) {
      m_pTriCompressedVectorArray = (CollisionVector *)CMemoryMgr::Malloc(
          nCompressedEntries * sizeof(CollisionVector), 0);
      for (i = 0; i < nCompressedEntries; i++)
        m_pTriCompressedVectorArray[i] = cCol.m_pTriCompressedVectorArray[i];
    }

    if (m_nNoOfTriangles != cCol.m_nNoOfTriangles) {
      m_nNoOfTriangles = cCol.m_nNoOfTriangles;
      if (m_pTriangleArray)
        CMemoryMgr::Free(m_pTriangleArray);
      m_pTriangleArray = (CColTriangle *)CMemoryMgr::Malloc(
          m_nNoOfTriangles * sizeof(CColTriangle), 0);
    }
    for (i = 0; i < (uint32)m_nNoOfTriangles; i++)
      m_pTriangleArray[i] = cCol.m_pTriangleArray[i];
  }

  if (cCol.m_nNoOfShadTriangles == 0 || !cCol.m_hasShadowTris) {
    m_nNoOfShadTriangles = 0;
    m_nNoOfShadTriangleVerts = 0;

    if (m_pShadTriangleArray)
      CMemoryMgr::Free(m_pShadTriangleArray);
    m_pShadTriangleArray = nullptr;

    if (m_pTriCompressedShadVectorArray)
      CMemoryMgr::Free(m_pTriCompressedShadVectorArray);
    m_pTriCompressedShadVectorArray = nullptr;
  } else {
    uint16 nCompressedEntries = 0;
    for (i = 0; i < (uint32)cCol.m_nNoOfShadTriangles; i++) {
      if (cCol.m_pShadTriangleArray[i].m_nIndex1 > nCompressedEntries)
        nCompressedEntries = cCol.m_pShadTriangleArray[i].m_nIndex1;
      if (cCol.m_pShadTriangleArray[i].m_nIndex2 > nCompressedEntries)
        nCompressedEntries = cCol.m_pShadTriangleArray[i].m_nIndex2;
      if (cCol.m_pShadTriangleArray[i].m_nIndex3 > nCompressedEntries)
        nCompressedEntries = cCol.m_pShadTriangleArray[i].m_nIndex3;
    }
    nCompressedEntries++;

    if (m_pTriCompressedShadVectorArray)
      CMemoryMgr::Free(m_pTriCompressedShadVectorArray);

    if (nCompressedEntries > 0) {
      m_pTriCompressedShadVectorArray = (CollisionVector *)CMemoryMgr::Malloc(
          nCompressedEntries * sizeof(CollisionVector), 0);
      for (i = 0; i < nCompressedEntries; i++)
        m_pTriCompressedShadVectorArray[i] =
            cCol.m_pTriCompressedShadVectorArray[i];
    }

    if (m_nNoOfShadTriangles != cCol.m_nNoOfShadTriangles) {
      m_nNoOfShadTriangles = cCol.m_nNoOfShadTriangles;
      if (m_pShadTriangleArray)
        CMemoryMgr::Free(m_pShadTriangleArray);
      m_pShadTriangleArray = (CColTriangle *)CMemoryMgr::Malloc(
          m_nNoOfShadTriangles * sizeof(CColTriangle), 0);
    }
    for (i = 0; i < (uint32)m_nNoOfShadTriangles; i++)
      m_pShadTriangleArray[i] = cCol.m_pShadTriangleArray[i];

    m_nNoOfShadTriangleVerts = cCol.m_nNoOfShadTriangleVerts;
  }

  return *this;
}

void CCollisionData::CalculateTrianglePlanes() {
#ifdef PLATFORM_3DS
  PORT_COLL_SELECT_PLANES_ADDED(this);
#endif
  // room for the link pointer after the planes (SetLinkPtr)
  m_pTrianglePlaneArray = (CColTrianglePlane *)CMemoryMgr::Malloc(
      // the ports' (#4421): room for an 8-byte link pointer at an 8-byte
      // boundary too
      m_nNoOfTriangles * sizeof(CColTrianglePlane) + sizeof(CColTrianglePlane) +
          sizeof(void *),
      0);

  for (int32 i = 0; i < m_nNoOfTriangles; i++)
    m_pTrianglePlaneArray[i].Set(m_pTriCompressedVectorArray,
                                 m_pTriangleArray[i]);
}

// the vectors are compressed here, 1/128 to a unit (CompressedFloat.h)
void CCollisionData::GetTrianglePoint(CVector &pt, int32 index) const {
  pt.x = DecompressTranslationFloat(m_pTriCompressedVectorArray[index].x);
  pt.y = DecompressTranslationFloat(m_pTriCompressedVectorArray[index].y);
  pt.z = DecompressTranslationFloat(m_pTriCompressedVectorArray[index].z);
}

void CCollisionData::GetShadTrianglePoint(CVector &pt, int32 index) const {
  pt.x = DecompressTranslationFloat(m_pTriCompressedShadVectorArray[index].x);
  pt.y = DecompressTranslationFloat(m_pTriCompressedShadVectorArray[index].y);
  pt.z = DecompressTranslationFloat(m_pTriCompressedShadVectorArray[index].z);
}

void CCollisionData::RemoveTrianglePlanes() {
#ifdef PLATFORM_3DS
  PORT_COLL_SELECT_CHANGED(this);
#endif
  if (m_pTrianglePlaneArray)
    CMemoryMgr::Free(m_pTrianglePlaneArray);
  m_pTrianglePlaneArray = nullptr;
}

void CCollisionData::SetLinkPtr(CLink<CCollisionData *> *pLink) {
  u_native ptr = (u_native)&m_pTrianglePlaneArray[m_nNoOfTriangles];
  // the ports' (#4421): aligned to a pointer's size, as Android's arm64 build
  // has it
  ptr = (ptr + sizeof(void *) - 1) & ~(u_native)(sizeof(void *) - 1);
  *(CLink<CCollisionData *> **)ptr = pLink;
}

CLink<CCollisionData *> *CCollisionData::GetLinkPtr() {
  u_native ptr = (u_native)&m_pTrianglePlaneArray[m_nNoOfTriangles];
  // the ports' (#4421): aligned to a pointer's size, as Android's arm64 build
  // has it
  ptr = (ptr + sizeof(void *) - 1) & ~(u_native)(sizeof(void *) - 1);
  return *(CLink<CCollisionData *> **)ptr;
}

// Android's frees the uncompressed data first when m_deleteUncompressed is set;
// here that bit decides whether the data is freed at all
CColModel::~CColModel() {
  if (m_deleteUncompressed && m_pColData) {
    if (m_useSingleAlloc) {
      CCollision::RemoveTrianglePlanes(m_pColData);
      CMemoryMgr::Free(m_pColData);
    } else {
      m_pColData->RemoveCollisionVolumes();
      delete m_pColData;
    }
  }
}

// without Android's freeing of the uncompressed data
void CColModel::MakeMultipleAlloc() {
  if (!m_useSingleAlloc)
    return;

  CCollisionData *p_newCollData = new CCollisionData;

  p_newCollData->Copy(*m_pColData);

#ifdef PLATFORM_3DS
  CCollision::RemoveTrianglePlanes(m_pColData);
  PORT_COLL_SELECT_CHANGED(m_pColData);
#endif
  CMemoryMgr::Free(m_pColData);
  m_pColData = p_newCollData;
  m_useSingleAlloc = false;
}

CColModel &CColModel::operator=(const CColModel &cCol) {
  // (a model copied onto itself would have its data copied over itself)
  if (this == &cCol)
    return *this;
  GetBoundSphere() = cCol.GetBoundSphere();
  GetBoundBox() = cCol.GetBoundBox();

  if (m_pColData)
    m_pColData->Copy(*cCol.m_pColData);

  return *this;
}

void CColModel::AllocateData() {
  m_useSingleAlloc = false;

  m_pColData = new CCollisionData;
}

// Matches but for the base and index of six adds, all the other way round (lea
// ecx, [edi + ebp] for the original's [ebp + edi]); the pointer's form and the
// locals' signedness leave them as they are
void CColModel::AllocateData(int32 numSpheres, int32 numBoxes, int32 numLines,
                             int32 numVertices, int32 numTriangles,
                             bool bUseDisksNotLines) {
  int32 size;
  int32 offset;

  m_useSingleAlloc = true;

  size = sizeof(CCollisionData);
  size += sizeof(CColSphere) * numSpheres;
  if (bUseDisksNotLines)
    size += sizeof(CColDisk) * numLines;
  else
    size += sizeof(CColLine) * numLines;
  size += sizeof(CColBox) * numBoxes;
  size += sizeof(CollisionVector) * numVertices;
  size = align4bytes(size);
  size += sizeof(CColTriangle) * numTriangles;

  m_pColData = (CCollisionData *)CMemoryMgr::Malloc(size, 0);
  // Fix from SilentPatch (MIT, by Silent): the data is CMemoryMgr::Malloc's,
  // not CCollisionData's constructor's, and PC sets every field below but the
  // flags and the shadow triangles, which keep whatever the heap had. The
  // temporary models made here (CTempColModels' peds' and the detached car
  // parts': doors, bumpers, panels, bonnets) could then have colmodel sections
  // or shadow triangles they haven't, and the collision and stencil shadow code
  // read sections or triangles from garbage pointers (the crash on car
  // explosions). Cleared as the constructor clears them
  m_pColData->m_flags = 0;
  m_pColData->m_nNoOfShadTriangles = 0;
  m_pColData->m_nNoOfShadTriangleVerts = 0;
  m_pColData->m_pTriCompressedShadVectorArray = nullptr;
  m_pColData->m_pShadTriangleArray = nullptr;
  m_pColData->m_nNoOfSpheres = numSpheres;
  m_pColData->m_nNoOfLines = numLines;
  m_pColData->m_nNoOfBoxes = numBoxes;
  m_pColData->m_nNoOfTriangles = numTriangles;

  offset = sizeof(CCollisionData);
  m_pColData->m_pSphereArray = (CColSphere *)((uint8 *)m_pColData + offset);
  offset += numSpheres * sizeof(CColSphere);

  if (numLines) {
    m_pColData->m_pLineArray = (CColLine *)((uint8 *)m_pColData + offset);
    if (bUseDisksNotLines)
      offset += numLines * sizeof(CColDisk);
    else
      offset += numLines * sizeof(CColLine);
  } else {
    m_pColData->m_pLineArray = nullptr;
  }

  if (numBoxes) {
    m_pColData->m_pBoxArray = (CColBox *)((uint8 *)m_pColData + offset);
    offset += numBoxes * sizeof(CColBox);
  } else {
    m_pColData->m_pBoxArray = nullptr;
  }

  if (numVertices) {
    m_pColData->m_pTriCompressedVectorArray =
        (CollisionVector *)((uint8 *)m_pColData + offset);
    offset = align4bytes(offset + numVertices * sizeof(CollisionVector));
  } else {
    m_pColData->m_pTriCompressedVectorArray = nullptr;
  }

  if (numTriangles)
    m_pColData->m_pTriangleArray =
        (CColTriangle *)((uint8 *)m_pColData + offset);
  else
    m_pColData->m_pTriangleArray = nullptr;

  m_pColData->m_pTrianglePlaneArray = nullptr;
  m_pColData->m_useDisksNotLines = bUseDisksNotLines;
}

void CColModel::AllocateData(int32 size) {
  m_useSingleAlloc = true;

  m_pColData = (CCollisionData *)CMemoryMgr::Malloc(size, 0);
}

// without Android's freeing of the uncompressed data
void CColModel::RemoveCollisionVolumes() {
  if (m_pColData) {
    if (m_useSingleAlloc) {
      CCollision::RemoveTrianglePlanes(m_pColData);
      CMemoryMgr::Free(m_pColData);
    } else {
      m_pColData->RemoveCollisionVolumes();
      delete m_pColData;
    }

    m_pColData = nullptr;
  }
}

void CColModel::CalculateTrianglePlanes() {
  if (m_pColData)
    m_pColData->CalculateTrianglePlanes();
}

void CColModel::RemoveTrianglePlanes() {
  if (m_pColData)
    m_pColData->RemoveTrianglePlanes();
}

// the third bit starts set here, where Android's starts it clear
CColModel::CColModel()
    : m_level(0), m_hasCollisionVolumes(false), m_useSingleAlloc(false),
      m_pColData(nullptr) {
  m_deleteUncompressed = true;
}

void *CColModel::operator new(size_t nSize) {
  return CPools::GetColModelPool().New();
}

// A draft, and out of the #ifdef for the CPool::Delete it brings, which matches
// and is at 40fbf0. One byte: lea eax, [ecx + edx] for the original's [edx +
// ecx] (symptoms/*pool-delete-lea-operands*)
void CColModel::operator delete(void *pVoid) {
  CPools::GetColModelPool().Delete((CColModel *)pVoid);
}
