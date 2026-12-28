#include "ClumpLoad.h"
#include "MemoryMgr.h"
#include <string.h>

// RenderWare's own, from world/baclump.h, which isn't among the SDK's public
// headers
using rpGeometryList = struct rpGeometryList;

struct rpGeometryList {
  RpGeometry **geometries;
  RwInt32 numGeoms;
};

using _rpAtomicBinary304 = struct rpAtomicBinary304;

struct rpAtomicBinary304 {
  RwInt32 frameIndex; // 0x0
  RwInt32 geomIndex;  // 0x4
  RwInt32 flags;      // 0x8
  RwInt32 unused;     // 0xc
};

// defined last to first of the original's .bss (c87ae8-c87b07), as the
// precompiled header lays out the last defined first
static rpGeometryList gGeomList;
static RwInt32 streamPosition;
static rwFrameList gFrameList;
static RpClumpChunkInfo gClumpInfo;
static RwInt32 numberGeometrys = -1;

bool RpClumpStreamReadAtomics(RwStream *pStream, LoadAtomicCallback atomCB) {
  return true;
}

static rpGeometryList *GeometryListStreamRead(RwStream *pStream,
                                              rpGeometryList *geomList) {
  RwInt32 i, gl;
  RwUInt32 size, version;

  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return nullptr;
  }

  if (RwStreamRead(pStream, &gl, sizeof(gl)) != sizeof(gl)) {
    return nullptr;
  }

  geomList->numGeoms = gl;

  if (gl > 0) {
    geomList->geometries =
        (RpGeometry **)CMemoryMgr::Malloc(sizeof(RpGeometry *) * gl, 0);
    if (!geomList->geometries) {
      return nullptr;
    }
  } else {
    geomList->geometries = nullptr;
  }

  for (i = 0; i < gl; i++) {
    if (!RwStreamFindChunk(pStream, rwID_GEOMETRY, nullptr, &version)) {
      return nullptr;
    }

    if (!(geomList->geometries[i] = RpGeometryStreamRead(pStream))) {
      return nullptr;
    }
  }

  return geomList;
}

static rpGeometryList *GeometryListStreamRead1(RwStream *pStream,
                                               rpGeometryList *geomList) {
  RwInt32 i, gl;
  RwUInt32 size, version;

  numberGeometrys = 0;
  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return nullptr;
  }

  if (RwStreamRead(pStream, &gl, sizeof(gl)) != sizeof(gl)) {
    return nullptr;
  }

  numberGeometrys = gl / 2;

  geomList->numGeoms = gl;

  if (gl > 0) {
    geomList->geometries =
        (RpGeometry **)CMemoryMgr::Malloc(sizeof(RpGeometry *) * gl, 0);
    if (!geomList->geometries) {
      return nullptr;
    }

    memset(geomList->geometries, 0, sizeof(RpGeometry *) * gl);
  } else {
    geomList->geometries = nullptr;
  }

  for (i = 0; i < numberGeometrys; i++) {
    if (!RwStreamFindChunk(pStream, rwID_GEOMETRY, nullptr, &version)) {
      return nullptr;
    }

    // the list was allocated for numGeometries above
    // NOLINTNEXTLINE(clang-analyzer-core.NullDereference)
    if (!(geomList->geometries[i] = RpGeometryStreamRead(pStream))) {
      return nullptr;
    }
  }

  return geomList;
}

static rpGeometryList *GeometryListStreamRead2(RwStream *pStream,
                                               rpGeometryList *geomList) {
  RwInt32 i;
  RwUInt32 version;

  for (i = numberGeometrys; i < geomList->numGeoms; i++) {
    if (!RwStreamFindChunk(pStream, rwID_GEOMETRY, nullptr, &version)) {
      return nullptr;
    }

    if (!(geomList->geometries[i] = RpGeometryStreamRead(pStream))) {
      return nullptr;
    }
  }

  return geomList;
}

static RpAtomic *ClumpAtomicGtaStreamRead(RwStream *pStream, rwFrameList *fl,
                                          rpGeometryList *gl) {
  RwUInt32 size;
  RwUInt32 version;
  RpAtomic *pAtomic;

  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return nullptr;
  }

  {
    _rpAtomicBinary304 a304;
    RpGeometry *geom;

    if (size != RwStreamRead(pStream, &a304, size)) {
      return nullptr;
    }

    pAtomic = RpAtomicCreate();
    if (!pAtomic) {
      return nullptr;
    }

    rwObjectSetFlags(pAtomic, a304.flags);

    if (fl->numFrames) {
      RpAtomicSetFrame(pAtomic, fl->frames[a304.frameIndex]);
    }

    if (gl->numGeoms) {
      // the list was allocated for numGeometries above
      // NOLINTNEXTLINE(clang-analyzer-core.NullDereference)
      RpAtomicSetGeometry(pAtomic, gl->geometries[a304.geomIndex], 0);
    } else {
      if (!RwStreamFindChunk(pStream, rwID_GEOMETRY, nullptr, &version)) {
        RpAtomicDestroy(pAtomic);
        return nullptr;
      }

      geom = RpGeometryStreamRead(pStream);
      if (!geom) {
        RpAtomicDestroy(pAtomic);
        return nullptr;
      }

      RpAtomicSetGeometry(pAtomic, geom, 0);

      RpGeometryDestroy(geom);
    }

    return pAtomic;
  }
}

static rpGeometryList *GeometryListDeinitialize(rpGeometryList *geomList) {
  if (geomList->numGeoms) {
    RwInt32 i;

    for (i = 0; i < geomList->numGeoms; i++) {
      if (geomList->geometries[i]) {
        RpGeometryDestroy(geomList->geometries[i]);
      }
    }

    CMemoryMgr::Free(geomList->geometries);
  }

  geomList->numGeoms = 0;

  return geomList;
}

RpClump *RpClumpGtaStreamRead(RwStream *pStream) {
  RwUInt32 size;
  RwUInt32 version;

  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return nullptr;
  }

  {
    RpClump *pClump;
    RpAtomic *pAtomic;
    RpClumpChunkInfo cl;
    rwFrameList fl;
    rpGeometryList gl;
    RwInt32 i;
    RwUInt32 chunkversion;

    if (RwStreamRead(pStream, &cl, sizeof(cl)) != sizeof(cl)) {
      return nullptr;
    }

    pClump = RpClumpCreate();
    if (!pClump) {
      return nullptr;
    }

    if (!RwStreamFindChunk(pStream, rwID_FRAMELIST, nullptr, &chunkversion)) {
      return nullptr;
    }

    if (!_rwFrameListStreamRead(pStream, &fl)) {
      RpClumpDestroy(pClump);
      return nullptr;
    }

    if (!RwStreamFindChunk(pStream, rwID_GEOMETRYLIST, nullptr,
                           &chunkversion)) {
      _rwFrameListDeinitialize(&fl);
      RpClumpDestroy(pClump);
      return nullptr;
    }

    if (!GeometryListStreamRead(pStream, &gl)) {
      _rwFrameListDeinitialize(&fl);
      RpClumpDestroy(pClump);
      return nullptr;
    }

    RpClumpSetFrame(pClump, fl.frames[0]);

    for (i = 0; i < cl.numAtomics; i++) {
      if (!RwStreamFindChunk(pStream, rwID_ATOMIC, nullptr, &version)) {
        GeometryListDeinitialize(&gl);
        _rwFrameListDeinitialize(&fl);
        RpClumpDestroy(pClump);
        return nullptr;
      }

      pAtomic = ClumpAtomicGtaStreamRead(pStream, &fl, &gl);
      if (!pAtomic) {
        GeometryListDeinitialize(&gl);
        _rwFrameListDeinitialize(&fl);
        RpClumpDestroy(pClump);
        return nullptr;
      }

      RpClumpAddAtomic(pClump, pAtomic);
    }

    GeometryListDeinitialize(&gl);
    _rwFrameListDeinitialize(&fl);

    return pClump;
  }
}

bool RpClumpGtaStreamRead1(RwStream *pStream) {
  RwUInt32 size;
  RwUInt32 version;

  if (!RwStreamFindChunk(pStream, rwID_STRUCT, &size, &version)) {
    return false;
  }

  {
    RwUInt32 chunkversion;

    if (RwStreamRead(pStream, &gClumpInfo, sizeof(gClumpInfo)) !=
        sizeof(gClumpInfo)) {
      return false;
    }

    if (!RwStreamFindChunk(pStream, rwID_FRAMELIST, nullptr, &chunkversion)) {
      return false;
    }

    if (!_rwFrameListStreamRead(pStream, &gFrameList)) {
      return false;
    }

    if (!RwStreamFindChunk(pStream, rwID_GEOMETRYLIST, nullptr,
                           &chunkversion)) {
      _rwFrameListDeinitialize(&gFrameList);
      return false;
    }

    if (!GeometryListStreamRead1(pStream, &gGeomList)) {
      _rwFrameListDeinitialize(&gFrameList);
      return false;
    }

    streamPosition = pStream->Type.memory.position;

    return true;
  }
}

RpClump *RpClumpGtaStreamRead2(RwStream *pStream) {
  RwUInt32 version;
  int i;
  RpClump *pClump;
  RpAtomic *pAtomic;

  pClump = RpClumpCreate();
  if (!pClump) {
    return nullptr;
  }

  RwStreamSkip(pStream, streamPosition - pStream->Type.memory.position);

  if (!GeometryListStreamRead2(pStream, &gGeomList)) {
    GeometryListDeinitialize(&gGeomList);
    _rwFrameListDeinitialize(&gFrameList);
    RpClumpDestroy(pClump);
    return nullptr;
  }

  RpClumpSetFrame(pClump, gFrameList.frames[0]);

  for (i = 0; i < gClumpInfo.numAtomics; i++) {
    if (!RwStreamFindChunk(pStream, rwID_ATOMIC, nullptr, &version)) {
      GeometryListDeinitialize(&gGeomList);
      _rwFrameListDeinitialize(&gFrameList);
      RpClumpDestroy(pClump);
      return nullptr;
    }

    pAtomic = ClumpAtomicGtaStreamRead(pStream, &gFrameList, &gGeomList);
    if (!pAtomic) {
      GeometryListDeinitialize(&gGeomList);
      _rwFrameListDeinitialize(&gFrameList);
      RpClumpDestroy(pClump);
      return nullptr;
    }

    RpClumpAddAtomic(pClump, pAtomic);
  }

  GeometryListDeinitialize(&gGeomList);
  _rwFrameListDeinitialize(&gFrameList);

  return pClump;
}

void RpClumpGtaCancelStream() {
  GeometryListDeinitialize(&gGeomList);
  _rwFrameListDeinitialize(&gFrameList);
  gFrameList.numFrames = 0;
}
