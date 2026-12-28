// Host unit test verifying skinned models left alive at engine teardown do not hang or fault:
// - uses RenderWare's real slab free lists, plugin registry, clump/geometry/frame/skin/hanim/matfx units
// - poisons freed heap blocks with 0xDD so any post-close slab use-after-free fails immediately
#include <rphanim.h>
#include <rpmatfx.h>
#include <rpskin.h>
#include <rpworld.h>
#include <rtanim.h>
#include <rwcore.h>

#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "plugin/skin2/bsplit.h"
#include "plugin/skin2/skin.h"
#include "src/baframe.h"
#include "src/baraster.h"
#include "src/batextur.h"
#include "src/plcore/bamatrix.h"
#include "src/plcore/bamemory.h"
#include "src/plcore/batkreg.h"
#include "src/plcore/bavector.h"
#include "world/baclump.h"
#include "world/bageomet.h"
#include "world/bamateri.h"

RwBool _rwStringOpen(void);
void _rwStringClose(void);

void *RwEngineInstance = NULL;
SkinGlobals _rpSkinGlobals;

static RwPluginRegistry engineTKList = {
    sizeof(RwGlobals), sizeof(RwGlobals), 0, 0, NULL, NULL};
static int g_skinDeinitCalls = 0;
static int g_skinDeinitAfterClose = 0;

RwInt32 RwEngineRegisterPlugin(RwInt32 size, RwUInt32 pluginID,
                               RwPluginObjectConstructor initCB,
                               RwPluginObjectDestructor termCB) {
  return _rwPluginRegistryAddPlugin(&engineTKList, size, pluginID, initCB,
                                    termCB, NULL);
}

RwInt32 RwEngineGetPluginOffset(RwUInt32 pluginID) {
  return _rwPluginRegistryGetPluginOffset(&engineTKList, pluginID);
}

// Platform hooks for skin2 and matfx matching native 3DS behavior.
RpGeometry *_rpSkinInitialize(RpGeometry *geometry) { return geometry; }

RpGeometry *_rpSkinDeinitialize(RpGeometry *geometry) {
  g_skinDeinitCalls++;
  if (!_rpSkinGlobals.freeList)
    g_skinDeinitAfterClose++;
  return geometry;
}

RwBool _rpSkinPipelinesCreate(RwUInt32 pipes) {
  (void)pipes;
  return TRUE;
}

RwBool _rpSkinPipelinesDestroy(void) { return TRUE; }

RpAtomic *_rpSkinPipelinesAttach(RpAtomic *atomic, RpSkinType type) {
  (void)type;
  return atomic;
}

RwStream *_rpSkinGeometryNativeRead(RwStream *stream, RpGeometry *geometry) {
  (void)geometry;
  return stream;
}

RwInt32 _rpSkinGeometryNativeSize(const RpGeometry *geometry) {
  (void)geometry;
  return 0;
}

RwStream *_rpSkinGeometryNativeWrite(RwStream *stream,
                                     const RpGeometry *geometry) {
  (void)geometry;
  return stream;
}

RwBool _rpMatFXPipelinesCreate(void) { return TRUE; }
RwBool _rpMatFXPipelinesDestroy(void) { return TRUE; }
RwTexture *_rpMatFXSetupBumpMapTexture(const RwTexture *baseTexture,
                                       const RwTexture *effectTexture) {
  (void)effectTexture;
  return (RwTexture *)baseTexture;
}
RwBool _rpMatFXSetupDualRenderState(struct MatFXDualData *dualData,
                                    RwRenderState state) {
  (void)dualData;
  (void)state;
  return TRUE;
}
RxPipeline *_rpMatFXPipelineAtomicSetup(RpAtomic *atomic) {
  (void)atomic;
  return NULL;
}
RxPipeline *_rpMatFXPipelineWorldSectorSetup(RpWorldSector *sector) {
  (void)sector;
  return NULL;
}
RpWorldSector *_rpMatFXWorldSectorSetup(RpWorldSector *sector) {
  return sector;
}
RpAtomic *_rpMatFXAtomicSetup(RpAtomic *atomic) { return atomic; }
RwInt32 RpWorldSectorRegisterPlugin(RwInt32 size, RwUInt32 pluginID,
                                    RwPluginObjectConstructor constructCB,
                                    RwPluginObjectDestructor destructCB,
                                    RwPluginObjectCopy copyCB) {
  (void)size;
  (void)pluginID;
  (void)constructCB;
  (void)destructCB;
  (void)copyCB;
  return 0;
}
RwInt32 RpWorldSectorRegisterPluginStream(
    RwUInt32 pluginID, RwPluginDataChunkReadCallBack readCB,
    RwPluginDataChunkWriteCallBack writeCB,
    RwPluginDataChunkGetSizeCallBack getSizeCB) {
  (void)pluginID;
  (void)readCB;
  (void)writeCB;
  (void)getSizeCB;
  return 0;
}

// Symbols referenced by linked rw_objects_3ds units that this test does not invoke
RwInt32 _rxPipelineGlobalsOffset = 0;
RpWorld *RpAtomicGetWorld(const RpAtomic *atomic) {
  (void)atomic;
  return NULL;
}
RxPipeline *RxPipelineExecute(RxPipeline *pipeline, void *data,
                              RwBool heapReset) {
  (void)pipeline;
  (void)data;
  (void)heapReset;
  return NULL;
}
RwBool _rwDeviceSystemRequest(RwDevice *device, RwInt32 requestID, void *pOut,
                              void *pInOut, RwInt32 nIn) {
  (void)device;
  (void)requestID;
  (void)pOut;
  (void)pInOut;
  (void)nIn;
  return FALSE;
}
RwUInt32 _rwGetNumEngineInstances(void) { return 0; }
void _rwPipeInitForCamera(const RwCamera *camera) { (void)camera; }
RwBool _rwpathisabsolute(const RwChar *path) {
  (void)path;
  return TRUE;
}
}  // extern "C"

namespace {

int failures = 0;
#define CHECK(condition)                                                        \
  do {                                                                          \
    if (!(condition)) {                                                         \
      printf("FAIL line %d: %s\n", __LINE__, #condition);                       \
      failures++;                                                               \
    }                                                                           \
  } while (0)

const int ENGINE_BYTES = 64 * 1024;
RwUInt64 g_engineStorage[ENGINE_BYTES / sizeof(RwUInt64)];

std::map<void *, size_t> g_live;
int g_doubleOrInvalidFrees = 0;

void *TrackedMalloc(size_t bytes, RwUInt32 hint) {
  (void)hint;
  void *ptr = malloc(bytes ? bytes : 1);
  if (ptr)
    g_live[ptr] = bytes;
  return ptr;
}

void *TrackedCalloc(size_t count, size_t bytes, RwUInt32 hint) {
  (void)hint;
  void *ptr = calloc(count ? count : 1, bytes ? bytes : 1);
  if (ptr)
    g_live[ptr] = count * bytes;
  return ptr;
}

void TrackedFree(void *memory) {
  if (!memory)
    return;
  std::map<void *, size_t>::iterator it = g_live.find(memory);
  if (it == g_live.end()) {
    printf("FAIL: invalid or double RwFree(%p)\n", memory);
    g_doubleOrInvalidFrees++;
    failures++;
    return;
  }
  // Poison freed blocks so any post-close slab dereference triggers a fault
  if (it->second > 0)
    memset(memory, 0xDD, it->second);
  g_live.erase(it);
  free(memory);
}

void *TrackedRealloc(void *memory, size_t bytes, RwUInt32 hint) {
  (void)hint;
  if (memory)
    g_live.erase(memory);
  void *ptr = realloc(memory, bytes ? bytes : 1);
  if (ptr)
    g_live[ptr] = bytes;
  return ptr;
}

RwBool StubStdFunc(void *pOut, void *pInOut, RwInt32 nIn) {
  (void)pOut;
  (void)pInOut;
  (void)nIn;
  return TRUE;
}

RwBool StubTextureSetRaster(void *texture, void *raster, RwInt32 nIn) {
  (void)nIn;
  ((RwTexture *)texture)->raster = (RwRaster *)raster;
  return TRUE;
}

// Start RenderWare with real slab free lists and the game's plugin attachment order
void StartSession() {
  memset(g_engineStorage, 0, sizeof(g_engineStorage));
  memset(&_rpSkinGlobals, 0, sizeof(_rpSkinGlobals));
  g_skinDeinitCalls = 0;
  g_skinDeinitAfterClose = 0;

  RwGlobals *globals = (RwGlobals *)g_engineStorage;
  RwEngineInstance = globals;
  globals->memoryAlloc = _rwFreeListAllocReal;
  globals->memoryFree = _rwFreeListFreeReal;
  for (size_t i = 0; i < sizeof(globals->stdFunc) / sizeof(globals->stdFunc[0]);
       i++) {
    globals->stdFunc[i] = StubStdFunc;
  }
  globals->stdFunc[rwSTANDARDTEXTURESETRASTER] = StubTextureSetRaster;

  RwMemoryFunctions funcs = {TrackedMalloc, TrackedFree, TrackedRealloc,
                             TrackedCalloc};
  CHECK(_rwStringOpen());
  CHECK(_rwMemoryOpen(&funcs));
  CHECK(_rwPluginRegistryOpen());

  // Register core modules so they close after world and extension plugins.
  CHECK(RwEngineRegisterPlugin(sizeof(rwVectorGlobals), rwID_VECTORMODULE,
                               _rwVectorOpen, _rwVectorClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(rwMatrixGlobals), rwID_MATRIXMODULE,
                               _rwMatrixOpen, _rwMatrixClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(rwFrameGlobals), rwID_FRAMEMODULE,
                               _rwFrameOpen, _rwFrameClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(rwRasterGlobals), rwID_RASTERMODULE,
                               _rwRasterOpen, _rwRasterClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(rwTextureGlobals), rwID_TEXTUREMODULE,
                               _rwTextureOpen, _rwTextureClose) >= 0);

  // Register world modules in the exact order of RpWorldPluginAttach.
  CHECK(RwEngineRegisterPlugin(sizeof(rpMaterialGlobals), rwID_MATERIALMODULE,
                               _rpMaterialOpen, _rpMaterialClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(rpMeshGlobals), rwID_MESHMODULE,
                               _rpMeshOpen, _rpMeshClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(RwFreeList *), rwID_GEOMETRYMODULE,
                               _rpGeometryOpen, _rpGeometryClose) >= 0);
  CHECK(RwEngineRegisterPlugin(sizeof(rpClumpGlobals), rwID_CLUMPMODULE,
                               _rpClumpOpen, _rpClumpClose) >= 0);

  // Attach extension plugins afterward so their close callbacks precede clumps.
  CHECK(RpSkinPluginAttach());
  CHECK(RtAnimInitialize());
  CHECK(RpHAnimPluginAttach());
  CHECK(RpMatFXPluginAttach());

  CHECK(_rwPluginRegistryInitObject(&engineTKList, RwEngineInstance) != NULL);
}

void StopSession() {
  // Exact reverse-order teardown performed by RwEngineStop -> RwEngineTerm
  _rwPluginRegistryDeInitObject(&engineTKList, RwEngineInstance);
  _rwPluginRegistryClose();
  _rwMemoryClose();
  _rwStringClose();
}

RpGeometry *CreateSkinnedGeometry(bool withMatFX, RpSkin **outSkin) {
  const RwInt32 numVerts = 4;
  const RwInt32 numTris = 2;
  const RwUInt32 numBones = 3;

  RpGeometry *geometry =
      RpGeometryCreate(numVerts, numTris, rpGEOMETRYTEXTURED);
  CHECK(geometry != NULL);
  if (!geometry)
    return NULL;

  RpMaterial *material = RpMaterialCreate();
  CHECK(material != NULL);
  if (withMatFX && material) {
    RwRaster *raster = RwRasterCreate(8, 8, 32, rwRASTERTYPETEXTURE);
    RwTexture *texture = RwTextureCreate(raster);
    CHECK(raster != NULL && texture != NULL);
    RpMatFXMaterialSetEffects(material, rpMATFXEFFECTENVMAP);
    RpMatFXMaterialSetupEnvMap(material, texture, NULL, FALSE, 0.5f);
    RwTextureDestroy(texture);
  }

  RpTriangle *tris = RpGeometryGetTriangles(geometry);
  RpGeometryTriangleSetVertexIndices(geometry, &tris[0], 0, 1, 2);
  RpGeometryTriangleSetMaterial(geometry, &tris[0], material);
  RpGeometryTriangleSetVertexIndices(geometry, &tris[1], 1, 2, 3);
  RpGeometryTriangleSetMaterial(geometry, &tris[1], material);
  RpMaterialDestroy(material);

  RwMatrixWeights weights[4];
  RwUInt32 indices[4];
  RwMatrix invMatrices[3];
  for (int i = 0; i < 4; i++) {
    weights[i].w0 = 0.75f;
    weights[i].w1 = 0.25f;
    weights[i].w2 = 0.0f;
    weights[i].w3 = 0.0f;
    indices[i] = (RwUInt32)(i % 3) | ((RwUInt32)((i + 1) % 3) << 8);
  }
  for (RwUInt32 b = 0; b < numBones; b++)
    rwMatrixInitializeIdentity(&invMatrices[b], rwMATRIXTYPEORTHONORMAL);

  RpSkin *skin = RpSkinCreate(numVerts, numBones, weights, indices, invMatrices);
  CHECK(skin != NULL);
  if (skin) {
    // Exercise split-data allocation and teardown alongside base skin buffers.
    CHECK(_rpSkinSplitDataCreate(skin, 16, numBones, 1, 1) != NULL);
    CHECK(RpSkinGeometrySetSkin(geometry, skin) == geometry);
  }
  if (outSkin)
    *outSkin = skin;
  return geometry;
}

RpClump *CreateSkinnedClump(bool withHierarchy, bool withMatFX,
                            RpSkin **outSkin,
                            RpHAnimHierarchy **outHierarchy) {
  RpClump *clump = RpClumpCreate();
  RwFrame *root = RwFrameCreate();
  RwFrame *child = RwFrameCreate();
  RpAtomic *atomic = RpAtomicCreate();
  RpGeometry *geometry = CreateSkinnedGeometry(withMatFX, outSkin);
  CHECK(clump && root && child && atomic && geometry);

  RwFrameAddChild(root, child);
  RpClumpSetFrame(clump, root);

  RpHAnimHierarchy *hierarchy = NULL;
  if (withHierarchy) {
    RwInt32 nodeIDs[2] = {1, 2};
    RwUInt32 nodeFlags[2] = {rpHANIMPUSHPARENTMATRIX, rpHANIMPOPPARENTMATRIX};
    hierarchy = RpHAnimHierarchyCreate(
        2, nodeFlags, nodeIDs, rpHANIMHIERARCHYLOCALSPACEMATRICES,
        sizeof(RpHAnimInterpFrame));
    CHECK(hierarchy != NULL);
    RpHAnimFrameSetID(root, 1);
    RpHAnimFrameSetID(child, 2);
    RpHAnimFrameSetHierarchy(root, hierarchy);
    RpHAnimHierarchyAttach(hierarchy);
    RpSkinAtomicSetHAnimHierarchy(atomic, hierarchy);
  }
  if (outHierarchy)
    *outHierarchy = hierarchy;

  RpAtomicSetFrame(atomic, root);
  RpAtomicSetGeometry(atomic, geometry, 0);
  RpGeometryDestroy(geometry);
  RpClumpAddAtomic(clump, atomic);
  return clump;
}

void DummyFreeListCallback(void *object, void *data) {
  (void)object;
  (*(int *)data)++;
}

void TestNormalLifecycle() {
  StartSession();

  RpSkin *skin = NULL;
  RpHAnimHierarchy *hierarchy = NULL;
  RpClump *clump = CreateSkinnedClump(true, true, &skin, &hierarchy);
  CHECK(clump != NULL);
  CHECK(skin != NULL);
  CHECK(RpSkinGetNumBones(skin) == 3);
  CHECK(RpSkinIsSplit(skin) != FALSE);
  CHECK(hierarchy != NULL);

  RpClumpDestroy(clump);
  CHECK(g_skinDeinitCalls == 1);
  CHECK(g_skinDeinitAfterClose == 0);

  StopSession();
  CHECK(_rpSkinGlobals.freeList == NULL);
  CHECK(g_live.empty());
  CHECK(g_doubleOrInvalidFrees == 0);
}

void TestSurvivingSkinnedModelsAtShutdown() {
  StartSession();

  // 1. Full skinned clump with HAnim hierarchy and MatFX material left alive
  RpSkin *leakedSkin1 = NULL;
  RpHAnimHierarchy *leakedHierarchy1 = NULL;
  RpClump *clump1 =
      CreateSkinnedClump(true, true, &leakedSkin1, &leakedHierarchy1);
  CHECK(clump1 != NULL && leakedSkin1 != NULL && leakedHierarchy1 != NULL);

  // 2. Second skinned clump with two atomics sharing one skinned geometry
  RpSkin *leakedSkin2 = NULL;
  RpClump *clump2 = RpClumpCreate();
  RwFrame *frame2 = RwFrameCreate();
  RpAtomic *atomic2a = RpAtomicCreate();
  RpAtomic *atomic2b = RpAtomicCreate();
  RpGeometry *sharedGeom = CreateSkinnedGeometry(false, &leakedSkin2);
  CHECK(clump2 && frame2 && atomic2a && atomic2b && sharedGeom && leakedSkin2);
  RpClumpSetFrame(clump2, frame2);
  RpAtomicSetFrame(atomic2a, frame2);
  RpAtomicSetFrame(atomic2b, frame2);
  RpAtomicSetGeometry(atomic2a, sharedGeom, 0);
  RpAtomicSetGeometry(atomic2b, sharedGeom, 0);
  RpGeometryDestroy(sharedGeom);
  RpClumpAddAtomic(clump2, atomic2a);
  RpClumpAddAtomic(clump2, atomic2b);

  // 3. Standalone skinned atomic left in atomicFreeList (outside any clump)
  RpSkin *leakedSkin3 = NULL;
  RpAtomic *standaloneAtomic = RpAtomicCreate();
  RpGeometry *standaloneGeom = CreateSkinnedGeometry(true, &leakedSkin3);
  CHECK(standaloneAtomic && standaloneGeom && leakedSkin3);
  RpAtomicSetGeometry(standaloneAtomic, standaloneGeom, 0);
  RpGeometryDestroy(standaloneGeom);

  // Shut down without destroying any of the three skinned models first.
  // MatFXClose, HAnimClose, and SkinClose run before _rpClumpClose.
  StopSession();

  CHECK(_rpSkinGlobals.freeList == NULL);
  // All three skinned geometries must have hit SkinGeometryDestructor after SkinClose.
  CHECK(g_skinDeinitCalls == 3);
  CHECK(g_skinDeinitAfterClose == 3);
  CHECK(g_live.empty());
  CHECK(g_doubleOrInvalidFrees == 0);

  // Direct post-close calls with stale poisoned pointers or NULL must return cleanly.
  CHECK(RpSkinDestroy(leakedSkin1) == NULL);
  CHECK(RpSkinDestroy(NULL) == NULL);
  CHECK(RpHAnimHierarchyDestroy(leakedHierarchy1) == NULL);
  CHECK(RpHAnimHierarchyDestroy(NULL) == NULL);
}

void TestClosedAndZeroedFreeListGuards() {
  int dummy = 0;
  CHECK(_rwFreeListFreeReal(NULL, &dummy) == NULL);

  RwFreeList zeroed;
  memset(&zeroed, 0, sizeof(zeroed));
  CHECK(_rwFreeListFreeReal(&zeroed, &dummy) == NULL);

  int visited = 0;
  CHECK(RwFreeListForAllUsed(NULL, DummyFreeListCallback, &visited) == NULL);
  CHECK(RwFreeListForAllUsed(&zeroed, DummyFreeListCallback, &visited) ==
        &zeroed);
  CHECK(visited == 0);
}

}  // namespace

int main() {
  TestNormalLifecycle();
  TestSurvivingSkinnedModelsAtShutdown();
  TestClosedAndZeroedFreeListGuards();

  if (failures) {
    printf("skin_destroy_3ds: %d failure(s)\n", failures);
    return 1;
  }
  printf("skin_destroy_3ds: ok\n");
  return 0;
}
