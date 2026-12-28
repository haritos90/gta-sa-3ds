// The skin pipeline's reinstance
// (renderer/RWMBR/SDK/plugin/skin2/mbr/skinmbr.cpp, #4848): a GPU-skinned
// geometry locked after it was instanced must draw from the same vertex bytes
// as before. Android's reinstance wrote the skin bytes in the 3-weight layout
// at vertexStride - 8 into the stored array, which for a 4-weight one (four
// 16-bit weights and four byte indices, 12 bytes) overwrote w2/w3 with byte
// weights; and it wrote into the CPU copy of an array whose vertices had
// already gone to the GPU. Run by ctest.
//
// skinmbr.cpp is linked as it is; everything it calls is here: RenderWare's
// pipeline and skin calls, the default reinstance
// (nodeOpenGLAtomicAllInOne.cpp's: the instance callback once per mesh while
// the geometry is locked), the vertex array writer (positions only: the test's
// geometry has nothing else), and the emu arrays, which keep what each stored
// array would draw from. Unlike ImplArrays.cpp, whose GPU arrays free their CPU
// copy once uploaded (its emu_ArraysLock then gives NULL, and Android's
// reinstance would crash), they keep it reachable through emu_ArraysLock, so
// that Android's layout fault shows as changed bytes.
#include "RWMBR/SDK/gl2toes2/emuinternal.h"
#include "RWMBR/SDK/plugin/skin2/mbr/skinmbr.h"
#include "RWMBR/SDK/rq/es2/RQES2.h"
#include "RWMBR/SDK/world/pipe/p2/mbr/nodeOpenGLAtomicAllInOne.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int failures;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

// ---- the emu arrays: each stored array's vertices, as the draw would read
// them

struct TestArray {
  std::vector<RwUInt8> vertices;
  GLboolean cpuSide;
};

static RwUInt8 *currentVertices;
static GLuint currentSize;
static int liveArrays;

void emu_ArraysReset() {
  currentVertices = nullptr;
  currentSize = 0;
}

void emu_ArraysVertexAttrib(GLuint, GLint, GLenum, GLboolean, GLsizei) {}

void emu_ArraysVertex(GLvoid *vertexData, GLuint bufferSize, GLuint, GLuint) {
  currentVertices = (RwUInt8 *)vertexData;
  currentSize = bufferSize;
}

void emu_ArraysIndices(GLvoid *, GLenum, GLuint) {}

u_native emu_ArraysStore(GLboolean cpuSide, GLboolean claimCPUPtr) {
  TestArray *array = new TestArray;
  array->vertices.assign(currentVertices, currentVertices + currentSize);
  array->cpuSide = cpuSide;
  if (claimCPUPtr)
    free(currentVertices);
  liveArrays++;
  return (u_native)array;
}

void *emu_ArraysLock(u_native arrayRef) {
  return &((TestArray *)arrayRef)->vertices[0];
}

void emu_ArraysUnlock(u_native) {}

void emu_ArraysDelete(u_native arrayRef) {
  if (arrayRef) {
    delete (TestArray *)arrayRef;
    liveArrays--;
  }
}

void emu_SkinSetMatrices(float *, int) {}

// ---- RenderWare's calls

int RQMaxBones = 64;
RwUInt8 RwHackNoCompressedTexCoords = 1;

static RwGlobals engine;
void *RwEngineInstance = &engine;

// RwMalloc, through the engine's memory functions (the array's vertices, which
// emu_ArraysStore claims and frees)
static void *TestMalloc(size_t size, RwUInt32) { return malloc(size); }

static RpSkin testSkin;
static RpHAnimHierarchy testHierarchy;
static RwMatrix matrices[8];

RpSkin *RpSkinGeometryGetSkin(RpGeometry *) { return &testSkin; }

RpGeometry *RpSkinGeometrySetSkin(RpGeometry *geometry, RpSkin *) {
  return geometry;
}

const RwMatrixWeights *RpSkinGetVertexBoneWeights(RpSkin *skin) {
  return skin->vertexMaps.matrixWeights;
}

const RwUInt32 *RpSkinGetVertexBoneIndices(RpSkin *skin) {
  return skin->vertexMaps.matrixIndices;
}

RpHAnimHierarchy *RpSkinAtomicGetHAnimHierarchy(const RpAtomic *) {
  return &testHierarchy;
}

RwMatrix *_rpSkinPrepareAtomicMatrix(RpAtomic *, RpSkin *, RpHAnimHierarchy *) {
  return matrices;
}

void _rpSkinGenericMatrixBlend(RwInt32, const RwMatrixWeights *,
                               const RwUInt32 *, const RwMatrix *, RwUInt8 *,
                               const RwV3d *, RwUInt8 *, const RwV3d *,
                               RwUInt32) {}

RwError *RwErrorSet(RwError *code) { return code; }
RwInt32 _rwerror(RwInt32, ...) { return 0; }
RwStream *_rwStreamWriteVersionedChunkHeader(RwStream *stream, RwInt32, RwInt32,
                                             RwUInt32, RwUInt32) {
  return stream;
}
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) {
  return FALSE;
}
RwUInt32 RwStreamRead(RwStream *, void *, RwUInt32) { return 0; }
RwStream *RwStreamReadInt32(RwStream *, RwInt32 *, RwUInt32) { return nullptr; }
RwStream *RwStreamWrite(RwStream *, const void *, RwUInt32) { return nullptr; }
RwStream *RwStreamWriteInt32(RwStream *, const RwInt32 *, RwUInt32) {
  return nullptr;
}

// the pipeline: one node, whose callbacks _rpSkinOpenGLPipelineCreate sets are
// kept
static RxPipeline testPipeline;
static RxPipelineNode testNode;
static RxNodeDefinition testNodeDefinition;
static RxOpenGLAllInOneInstanceCallBack skinInstanceCB;
static RxOpenGLAllInOneReinstanceCallBack skinReinstanceCB;

RxPipeline *RxPipelineCreate(void) { return &testPipeline; }
RxLockedPipe *RxPipelineLock(RxPipeline *pipeline) { return pipeline; }
RxPipeline *RxLockedPipeUnlock(RxLockedPipe *pipeline) { return pipeline; }
RxLockedPipe *RxLockedPipeAddFragment(RxLockedPipe *pipeline, RwUInt32 *,
                                      RxNodeDefinition *, ...) {
  return pipeline;
}
RxPipelineNode *RxPipelineFindNodeByName(RxPipeline *, const RwChar *,
                                         RxPipelineNode *, RwInt32 *) {
  return &testNode;
}
void _rxPipelineDestroy(RxPipeline *) {}
RxNodeDefinition *RxNodeDefinitionGetOpenGLAtomicAllInOne() {
  return &testNodeDefinition;
}

void RxOpenGLAllInOneSetInstanceCallBack(
    RxPipelineNode *, RxOpenGLAllInOneInstanceCallBack callback) {
  skinInstanceCB = callback;
}

void RxOpenGLAllInOneSetReinstanceCallBack(
    RxPipelineNode *, RxOpenGLAllInOneReinstanceCallBack callback) {
  skinReinstanceCB = callback;
}

void RxOpenGLAllInOneSetRenderCallBack(RxPipelineNode *,
                                       RxOpenGLAllInOneRenderCallBack) {}

// nodeOpenGLAtomicAllInOne.cpp's default reinstance: the instance callback for
// each mesh while the geometry is locked
static RwBool DefaultReinstanceCB(void *object, RwResEntry *resEntry,
                                  const RpMeshHeader *meshHeader, const RwBool,
                                  RxOpenGLAllInOneInstanceCallBack instanceCB) {
  RpGeometry *geometry = RpAtomicGetGeometry((RpAtomic *)object);
  RxOpenGLMeshInstanceData *instanceData =
      (RxOpenGLMeshInstanceData *)((RxOpenGLResEntryHeader *)(resEntry + 1) +
                                   1);

  if (geometry->lockedSinceLastInst) {
    for (RwUInt16 i = 0; i < meshHeader->numMeshes; i++)
      instanceCB(object, instanceData + i, FALSE, TRUE);
    geometry->lockedSinceLastInst = 0;
  }

  return TRUE;
}

RxOpenGLAllInOneReinstanceCallBack
RxOpenGLAllInOneGetReinstanceCallBack(RxPipelineNode *) {
  return DefaultReinstanceCB;
}

// the vertex array writer: the positions, at the start of each vertex (the
// test's geometry has nothing else)
void _rxOpenGLAllInOneAtomicInstanceVertexArray(
    RxOpenGLMeshInstanceData *instanceData, const RpAtomic *,
    const RpGeometry *geometry, RpGeometryFlag, RwInt32,
    const RwBool reinstance, RwUInt8 *baseVertexMem, RwRGBA *, RwRGBA *) {
  if ((geometry->lockedSinceLastInst & rpGEOMETRYLOCKVERTICES) || !reinstance) {
    const RwV3d *position =
        geometry->morphTarget[0].verts + instanceData->minVertexIdx;
    for (RwUInt32 i = 0; i < instanceData->numVertices; i++)
      memcpy(baseVertexMem + i * instanceData->vertexStride, &position[i],
             sizeof(RwV3d));
  }
}

// ---- the test

enum { NUMVERTICES = 6 };

// instance a skinned geometry with these weights, lock it (lockMode),
// reinstance it, and compare the arrays drawn
static void Run(const char *name, const RwMatrixWeights *weights,
                RwUInt32 lockMode, RwUInt32 expectedSkinBytes) {
  // header storage for a resource entry, its header and one mesh's instance
  // data, as _rxOpenGLInstance lays it out
  static RwUInt8 resEntryMemory[sizeof(RwResEntry) +
                                sizeof(RxOpenGLResEntryHeader) +
                                sizeof(RxOpenGLMeshInstanceData)];
  RwResEntry *resEntry = (RwResEntry *)resEntryMemory;
  RxOpenGLMeshInstanceData *instanceData =
      (RxOpenGLMeshInstanceData *)((RxOpenGLResEntryHeader *)(resEntry + 1) +
                                   1);

  RwV3d positions[NUMVERTICES];
  RwMatrixWeights skinWeights[NUMVERTICES];
  RwUInt32 skinIndices[NUMVERTICES];
  RpMorphTarget morphTarget;
  RpGeometry geometry;
  RpAtomic atomic;
  RpMeshHeader meshHeader;

  memset(resEntryMemory, 0, sizeof(resEntryMemory));
  memset(&morphTarget, 0, sizeof(morphTarget));
  memset(&geometry, 0, sizeof(geometry));
  memset(&atomic, 0, sizeof(atomic));
  memset(&meshHeader, 0, sizeof(meshHeader));

  for (int i = 0; i < NUMVERTICES; i++) {
    positions[i].x = (RwReal)i;
    positions[i].y = (RwReal)(i * 2);
    positions[i].z = (RwReal)(i * 3);
    skinWeights[i] = weights[i];
    skinIndices[i] =
        0x03020100u + 0x01010101u * (RwUInt32)i; // four bones, a byte each
  }

  morphTarget.verts = positions;
  geometry.morphTarget = &morphTarget;
  geometry.numMorphTargets = 1;
  geometry.numVertices = NUMVERTICES;
  geometry.flags = rpGEOMETRYPOSITIONS;
  atomic.geometry = &geometry;
  meshHeader.numMeshes = 1;

  memset(&testSkin, 0, sizeof(testSkin));
  testSkin.boneData.numBones = 4;
  testSkin.vertexMaps.maxWeights = 4;
  testSkin.vertexMaps.matrixWeights = skinWeights;
  testSkin.vertexMaps.matrixIndices = skinIndices;
  testHierarchy.numNodes = 4;

  instanceData->numVertices = NUMVERTICES;
  instanceData->minVertexIdx = 0;

  // the first instance
  CHECK(skinInstanceCB(&atomic, instanceData, FALSE, FALSE));
  CHECK(instanceData->vertexStride == sizeof(RwV3d) + expectedSkinBytes);
  std::vector<RwUInt8> before =
      ((TestArray *)instanceData->emuArrayRef)->vertices;
  CHECK(before.size() == NUMVERTICES * instanceData->vertexStride);

  // the lock (RpGeometryLock without the polygons keeps the mesh, so its
  // resource entry is reinstanced) and the next draw's reinstance
  geometry.lockedSinceLastInst = lockMode;
  CHECK(
      skinReinstanceCB(&atomic, resEntry, &meshHeader, FALSE, skinInstanceCB));
  CHECK(geometry.lockedSinceLastInst == 0);
  CHECK(liveArrays == 1);

  const TestArray *after = (const TestArray *)instanceData->emuArrayRef;
  CHECK(after->vertices == before);
  CHECK(!after->cpuSide); // still drawn from the GPU, as the first instance's

  if (after->vertices != before) {
    fprintf(stderr, "%s: the vertex bytes changed on reinstance:\n", name);
    for (size_t i = 0; i < before.size() && i < after->vertices.size(); i++)
      if (before[i] != after->vertices[i])
        fprintf(stderr, "  vertex %u byte %u: %02x -> %02x\n",
                (unsigned)(i / instanceData->vertexStride),
                (unsigned)(i % instanceData->vertexStride), before[i],
                after->vertices[i]);
  }

  emu_ArraysDelete(instanceData->emuArrayRef);
  instanceData->emuArrayRef = 0;
}

int main() {
  static RwMatrix cache[8];
  _rpSkinGlobals.matrixCache.aligned = cache;
  engine.memoryFuncs.rwmalloc = TestMalloc;

  CHECK(_rpSkinOpenGLPipelineCreate(rpSKINTYPEGENERIC, nullptr) != nullptr);
  CHECK(skinInstanceCB != nullptr && skinReinstanceCB != nullptr);
  if (!skinInstanceCB || !skinReinstanceCB)
    return 1;

  // four weights, the fourth large enough (0.07 or more) for the 16-bit layout:
  // 8 bytes of weights, 4 of indices
  static const RwMatrixWeights fourWeights[NUMVERTICES] = {
      {0.4f, 0.3f, 0.2f, 0.1f},   {0.25f, 0.25f, 0.25f, 0.25f},
      {1.0f, 0.0f, 0.0f, 0.0f},   {0.5f, 0.5f, 0.0f, 0.0f},
      {0.6f, 0.2f, 0.12f, 0.08f}, {0.7f, 0.1f, 0.1f, 0.1f},
  };
  Run("four weights, vertices locked", fourWeights, rpGEOMETRYLOCKVERTICES, 12);
  Run("four weights, prelight locked", fourWeights, rpGEOMETRYLOCKPRELIGHT, 12);

  // a fourth weight that never reaches 0.07: three byte weights and a pad, then
  // the indices
  static const RwMatrixWeights threeWeights[NUMVERTICES] = {
      {0.5f, 0.3f, 0.2f, 0.0f}, {0.25f, 0.25f, 0.45f, 0.05f},
      {1.0f, 0.0f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.0f, 0.0f},
      {0.6f, 0.2f, 0.2f, 0.0f}, {0.7f, 0.2f, 0.1f, 0.0f},
  };
  Run("three weights, vertices locked", threeWeights, rpGEOMETRYLOCKVERTICES,
      8);

  if (failures) {
    fprintf(stderr, "skin_reinstance: %d failed\n", failures);
    return 1;
  }

  printf("skin_reinstance: ok\n");
  return 0;
}
