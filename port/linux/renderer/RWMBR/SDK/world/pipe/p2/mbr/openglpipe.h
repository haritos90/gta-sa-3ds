#pragma once

#include "../../../../../../OSWrapper/arch64define.h"
#include "../../../../driver/mbr/drvmodel.h"
#include "../../../../gl2toes2/stubbedgl.h"
#include "../../../../os/mbr/ostypes.h"
#include "../../../../src/pipe/p2/p2core.h"
#include "../../../../src/plcore/baresour.h"
#include "../../../bamateri.h"
#include "../../../bamesh.h"

using RxOpenGLResEntryHeader = struct RxOpenGLResEntryHeader;

struct RxOpenGLResEntryHeader {
  RwUInt16 serialNumber;
  RwUInt16 numMeshes;
};

using RxOpenGLMeshInstanceData = struct RxOpenGLMeshInstanceData;

struct RxOpenGLMeshInstanceData {
  RwUInt32 primType;
  RwUInt32 vertexDesc;
  RwUInt32 vertexStride;
  RwUInt32 numVertices;
  RwUInt32 vertexDataSize;
  u_native emuArrayRef;
  RwUInt32 minVertexIdx;
  u_native vertexBufferRef;
  u_native indexBufferRef;
  RwUInt32 indexOffset;
  RwUInt32 numIndices;
  RwUInt16 *indexData;
  RpMaterial *material;
  RwBool vertexAlpha;
  void DrawStored();
};

using RxOpenGLAllInOneInstanceCallBack = RwBool (*)(void *,
                                                    RxOpenGLMeshInstanceData *,
                                                    const RwBool, const RwBool);

using RxOpenGLAllInOneReinstanceCallBack =
    RwBool (*)(void *, RwResEntry *, const RpMeshHeader *, const RwBool,
               RxOpenGLAllInOneInstanceCallBack);

using RxOpenGLAllInOneLightingCallBack = void (*)(void *);

using RxOpenGLAllInOneRenderCallBack = void (*)(RwResEntry *, void *,
                                                const RwUInt8, const RwUInt32);

using _rxOpenGLAllInOnePrivateData = struct _rxOpenGLAllInOnePrivateData;

struct _rxOpenGLAllInOnePrivateData {
  RwBool instanceDLandVA;
  RxOpenGLAllInOneInstanceCallBack instanceCB;
  RxOpenGLAllInOneReinstanceCallBack reinstanceCB;
  RxOpenGLAllInOneLightingCallBack lightingCB;
  RxOpenGLAllInOneRenderCallBack renderCB;
};

// functions (defined in openglpipe.cpp)
// static RwUInt32 openglAllInOneInitRefCount;

extern "C" GLenum _rwOpenGLPrimConvTbl[7];

extern "C" RwBool _rwOpenGLVertexArrayEnabled;

extern "C" RwBool _rwOpenGLNormalArrayEnabled;

extern "C" RwBool _rwOpenGLColorArrayEnabled;

extern "C" RwBool *_rwOpenGLTexCoordArrayEnabled;

RwResEntry *_rxOpenGLInstance(void *object, void *owner,
                              RwResEntry **resEntryPtr,
                              RpMeshHeader *meshHeader,
                              const RwBool instanceDLandVA,
                              RxOpenGLAllInOneInstanceCallBack instanceCB);

extern "C" bool skipBlendRender;

extern "C" bool skipNonblendRender;

void _rpSkipBlendRender(bool doSkip);

void _rpSkipNonblendRender(bool doSkip);

RwBool _rxOpenGLReinstance(void *object, const RpMeshHeader *meshHeader,
                           RxOpenGLMeshInstanceData *instanceData,
                           const RwBool instanceDLandVA,
                           RxOpenGLAllInOneInstanceCallBack instanceCB);

void _rxOpenGLDefaultAllInOneRenderCB(RwResEntry *repEntry, void *object,
                                      const RwUInt8 type, const RwUInt32 flags);
// PC: one mesh by D3D9's rules, the default render callback's
// (d3dDefaultCallback) or PC's custom pipelines' (openglpipe.cpp)
void _rxOpenGLRenderMeshPC(RxOpenGLMeshInstanceData *instanceData,
                           const RwUInt32 flags,
                           const RwBool d3dDefaultCallback);

void _rxOpenGLMeshGetNumVerticesAndMinIndex(RxVertexIndex *indices,
                                            RwUInt32 numIndices,
                                            RwUInt32 *numVertices,
                                            RwUInt32 *minIndex);

RwBool _rxOpenGLAllInOnePipelineInit(RxPipelineNode *node);

void _rxOpenGLAllInOnePipelineTerm(RxPipelineNode *node);

void RxOpenGLAllInOneSetInstanceCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneInstanceCallBack instanceCB);

RxOpenGLAllInOneInstanceCallBack
RxOpenGLAllInOneGetInstanceCallBack(RxPipelineNode *node);

void RxOpenGLAllInOneSetReinstanceCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneReinstanceCallBack reinstanceCB);

RxOpenGLAllInOneReinstanceCallBack
RxOpenGLAllInOneGetReinstanceCallBack(RxPipelineNode *node);

void RxOpenGLAllInOneSetLightingCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneLightingCallBack lightingCB);

RxOpenGLAllInOneLightingCallBack
RxOpenGLAllInOneGetLightingCallBack(RxPipelineNode *node);

void RxOpenGLAllInOneSetRenderCallBack(RxPipelineNode *node,
                                       RxOpenGLAllInOneRenderCallBack renderCB);

RxOpenGLAllInOneRenderCallBack
RxOpenGLAllInOneGetRenderCallBack(RxPipelineNode *node);

void RxOpenGLAllInOneSetInstanceDLandVA(RxPipelineNode *node,
                                        const RwBool instanceDLandVA);

RwBool RxOpenGLAllInOneGetInstanceDLandVA(RxPipelineNode *node);
