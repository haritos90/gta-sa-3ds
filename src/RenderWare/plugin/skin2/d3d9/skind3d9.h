#ifndef SKIND3D9_H
#define SKIND3D9_H

#include <rphanim.h>
#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

/* The skin plugin's D3D9 header (skind3d9.c's; Android's mbr/skinmbr.h is its
   OpenGL counterpart, where libGTASA's DWARF declares the two platform
   structs). Android's skin.h includes mbr/skinmbr.h in its include block (line
   6), before its own types; our skin.h includes this further down, right after
   its typedefs that name the two structs (libGTASA's DWARF has those typedefs
   at skin.h:54/55), so it sits next to the types that use them */

/* D3D9's is 8 bytes here (Android's OpenGL one has a single maxWeights). The
   SDK's headers don't have it, so the field names are ours */

/* the vertex shader's bone matrices: each takes three constants (its transposed
   4x3), after the constants the shader keeps for itself, which
   _rpSkinD3D9CreatePlainPipe leaves out of maxNumBones */
#define rpSKIND3D9CONSTANTSPERBONE 3   /* real name unknown */
#define rpSKIND3D9RESERVEDCONSTANTS 12 /* real name unknown */

struct SkinPlatformData {
  /* how many bone matrices the vertex shader needs: the split data's boneLimit,
   * or numUsedBones (_rxD3D9SkinInstance) */
  RwUInt32 numShaderBones;
  /* whether the atomic is skinned by the vertex shader
   * (_rwD3D9SkinUseVertexShader, set by _rxD3D9SkinInstance) */
  RwBool useVertexShader;
};

/* D3D9's is 0x2c bytes here (Android's OpenGL one has its four pipelines and
   two more fields). The SDK's headers don't have it, so the field names past
   the pipelines are ours */
struct SkinGlobalPlatform {
  /* indexed by RpSkinD3D9Pipeline - 1, as Android's are by its OpenGL one:
     _rpSkinPipelinesDestroy (7c86f0) clears all four, c978c4-c978d3 */
  RxPipeline *pipelines[rpSKIND3D9PIPELINEMAX - 1];

  /* what the bone matrices in the cache were last prepared for
   * (_rwD3D9SkinPrepareMatrix) */
  const RpHAnimHierarchy *lastHierarchy;
  RwUInt32 lastRenderFrame;
  const RwFrame *lastFrame;

  /* the device's capabilities, as _rpSkinD3D9CreatePlainPipe found them */
  RwBool hardwareTL;        /* D3DDEVCAPS_HWTRANSFORMANDLIGHT */
  RwBool hardwareVS;        /* vertex and pixel shaders 1.1 */
  RwUInt32 maxNumBones;     /* how many bone matrices fit in the vertex shader's
                               constants */
  RwUInt32 maxNumConstants; /* MaxVertexShaderConst */
};

/* What the skin plugin's D3D9 objects (the SDK's plugin/skin2/d3d9) share. The
   SDK's headers don't have the node's private data, so its type and field names
   are ours */

/* The vertex shader pipeline's callbacks, which
 * _rpD3D9SkinVertexShaderAtomicRender takes as a block */
typedef struct _rxD3D9SkinVertexShaderNodeData _rxD3D9SkinVertexShaderNodeData;

struct _rxD3D9SkinVertexShaderNodeData {
  _rxD3D9VertexShaderBeginCallBack beginCallback;
  _rxD3D9VertexShaderLightingCallBack lightingCallback;
  _rxD3D9VertexShaderGetMaterialShaderCallBack getMaterialShaderCallback;
  _rxD3D9VertexShaderMeshRenderCallBack meshRenderCallback;
  _rxD3D9VertexShaderEndCallBack endCallback;
};

/* What the skinned atomic all-in-one node keeps in its private data (0x1c
   bytes, as nodeD3D9SkinAtomicAllInOneCSL says): the fixed function pipeline's
   callbacks, then the vertex shader pipeline's, which are NULL without vertex
   shaders */
typedef struct _rxD3D9SkinInstanceNodeData _rxD3D9SkinInstanceNodeData;

struct _rxD3D9SkinInstanceNodeData {
  RxD3D9AllInOneRenderCallBack renderCallback;
  RxD3D9AllInOneLightingCallBack lightingCallback;

  _rxD3D9SkinVertexShaderNodeData vertexShaderNode;
};

/* functions (defined in skind3d9.c) that other files use */
RwBool _rwSkinD3D9AtomicAllInOneNode(RxPipelineNode *self,
                                     const RxPipelineNodeParam *params);
void _rpD3D9SkinVertexShaderAtomicRender(
    _rxD3D9SkinVertexShaderNodeData *vertexShaderNode, RpAtomic *atomic,
    RpGeometry *geometry, RpSkin *skin, RpHAnimHierarchy *hierarchy);
void _rpD3D9SkinFFPAtomicRender(_rxD3D9SkinInstanceNodeData *privateData,
                                RwResEntry *resEntry, RpAtomic *atomic,
                                RwUInt32 flags);

/* the platform functions rpskin.c calls (Android's skinmbr.h) */
extern RwBool _rpSkinPipelinesDestroy(void);
extern RwInt32 _rpSkinGeometryNativeSize(const RpGeometry *geometry);
extern RwStream *_rpSkinGeometryNativeWrite(RwStream *stream,
                                            const RpGeometry *geometry);
extern RwStream *_rpSkinGeometryNativeRead(RwStream *stream,
                                           RpGeometry *geometry);

#endif
