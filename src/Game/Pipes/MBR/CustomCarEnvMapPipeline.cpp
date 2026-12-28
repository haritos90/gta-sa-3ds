#include "CustomCarEnvMapPipeline.h"
#include "../../../RenderWare/plugin/matfx/effectPipes.h"
#include "../../Maths/Vector.h"
#include "../../RwStuff/PipelinePlugin.h"
#include "CustomPipelinesCommon.h"
#include <math.h>
#include <string.h>
#if defined(_WIN64)
#include <stddef.h>
#include <stdint.h>
#endif
// Direct3D 9 (the DirectX 9.0b SDK's)
#include <d3d9.h>
// the original's file works out Camera.h's constants at startup (8507e0, #383)
#include "../../Core/Camera.h"
#include "../../Effects/fx.h"
#include "../../ModelInfo/VehicleModelInfo.h"
#include "../../Renderer/clouds.h"
#include "../../RwStuff/lights.h"

// RenderWare's D3D9 driver; not in the SDK's headers
#include "../../../RenderWare/driver/d3d9/d3d9rendst.h"

#include "../../RwStuff/VisibilityPlugins.h"
#include "../VehicleShinePS2.h"

// The numbers left bare in this file (#4452) are Android's literals too, or
// PC's own Direct3D values: the specular light's colours and range, the
// lighting and shininess scales (1.85f, 24.0f, 100.0f, clamped to 255), the
// texture matrices' 4 x 4 identity, the vertex declaration's 5 elements and the
// texture factor's full alpha

// defined below, after CreatePipe, its caller
RwBool IsEnvirinmentMappingSupprted();

// name ours, not the original's (unconfirmed): a material's slot in the
// specular map plugin (the env map plugin's ENVMAPPIPEDATAPTRPTR is
// CustomCarEnvMapPipeline.h's)
#define SPECMAPPIPEDATAPTRPTR(_material)                                       \
  ((CustomSpecMapPipeMaterialData *                                            \
        *)((uint8 *)(_material) +                                              \
           CCustomCarEnvMapPipeline::ms_specularMapPluginOffset))
// the specular map plugin's data itself, as ENVMAPPIPEDATAPTR is the env map
// plugin's
#define SPECMAPPIPEDATAPTR(_material) (*SPECMAPPIPEDATAPTRPTR(_material))

int32 CCustomCarEnvMapPipeline::ms_envMapPluginOffset = -1;
int32 CCustomCarEnvMapPipeline::ms_envMapAtmPluginOffset = -1;
int32 CCustomCarEnvMapPipeline::ms_specularMapPluginOffset = -1;
float CCustomCarEnvMapPipeline::m_EnvMapLightingMult = 1.0f;
CustomSpecMapPipeMaterialDataPool
    *CCustomCarEnvMapPipeline::m_gSpecMapPipeMatDataPool;
CustomEnvMapPipeAtomicDataPool
    *CCustomCarEnvMapPipeline::m_gEnvMapPipeAtmDataPool;
CustomEnvMapPipeMaterialDataPool
    *CCustomCarEnvMapPipeline::m_gEnvMapPipeMatDataPool;
RxPipeline *CCustomCarEnvMapPipeline::ObjPipeline;
CustomEnvMapPipeMaterialData CCustomCarEnvMapPipeline::fakeEnvMapPipeMatData;
// 0xC02CB0: the zeroed light the specular pass sets. This file's: its three
// users (CreatePipe, CustomPipeRenderCB and CClouds::RenderHorizon, which fills
// it) all sit in this file's code, and CustomBuildingRenderer.cpp, the unit
// between CustomBuildingPipeline.cpp and this one, never reads it. Defined
// last, it comes first in the file's .bss (c02cb0-c02d18, then
// fakeEnvMapPipeMatData's c02d18); the texture transforms of the two
// environment map stages (c02d38, c02d78) are CustomPipeRenderCB's statics and
// come after the file's .bss, matrix2 first real name unknown: named from its
// use: the light the specular pass sets (was unk_c02cb0). A D3DLIGHT9, as
// CClouds::RenderHorizon fills it
D3DLIGHT9 specularLight;

CCustomCarEnvMapPipeline::CCustomCarEnvMapPipeline() {}

CCustomCarEnvMapPipeline::~CCustomCarEnvMapPipeline() {}

RpMaterial *
CCustomCarEnvMapPipeline::CustomPipeMaterialSetup(RpMaterial *pMaterial,
                                                  void *__unused__) {
  CARFX_SET_PASS_CFG(pMaterial, 0);

  const RpMatFXMaterialFlags effects = RpMatFXMaterialGetEffects(pMaterial);
  if (effects == rpMATFXEFFECTENVMAP)
    SetFxEnvTexture(pMaterial, NULL);

  uint32 passMask = 0;

  if (GetFxEnvShininess(pMaterial) != 0.0f) {
    RwTexture *pEnvMapTex = GetFxEnvTexture(pMaterial);
    if (pEnvMapTex) {
      if (IsTextureUsingEnvMap2FX(GetFxEnvTexture(pMaterial)))
        passMask = CARFX_ENVMAP2_PASS_BIT;
      else
        passMask = CARFX_ENVMAP1_PASS_BIT;
    }
  }

  if (GetFxSpecSpecularity(pMaterial) != 0.0f && GetFxSpecTexture(pMaterial))
    passMask |= CARFX_SPECMAP_PASS_BIT;

  uint32 matPassMask = CARFX_GET_PASS_CFG(pMaterial);
  matPassMask &= ~CARFX_PASS_BITS;
  matPassMask |= passMask;
  CARFX_SET_PASS_CFG(pMaterial, matPassMask);

  return pMaterial;
}

RpAtomic *CCustomCarEnvMapPipeline::CustomPipeAtomicSetup(RpAtomic *pAtomic) {
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);

  RpGeometryForAllMaterials(pGeometry, CustomPipeMaterialSetup, NULL);
  pAtomic->pipeline = ObjPipeline;
  SetPipelineID(pAtomic, CUSTOM_CAR_ENVMAP_PIPE_ID);

  return pAtomic;
}

// 0x5D80D0: PC's D3D9 instancing of a car's vertices (positions, both sets of
// texture coordinates and normals in one stream): CustomBuildingPipeline.cpp's
// CustomBuildingPipeInstanceD3D9CB, with a second set of texture coordinates in
// place of the colours. Not in Android's source, which has OpenGL's, so its
// name is invented. Nothing refers to it: CreateCustomD3D9ObjPipe keeps the
// all-in-one node's own instance callback real name unknown: named from what it
// is: a D3D9 instance callback (not in Android, which has OpenGL's); nothing
// refers to it (was sub_5D80D0)
RwBool CustomCarPipeInstanceD3D9CB(void *object,
                                   RxD3D9ResEntryHeader *resEntryHeader,
                                   RwBool reinstance) {
  RpAtomic *atomic = (RpAtomic *)object;
  RpGeometry *geometry = RpAtomicGetGeometry(atomic);
  RwUInt32 geometryFlags = RpGeometryGetFlags(geometry);
  RpMorphTarget *morphTarget = &geometry->morphTarget[0];
  bool textured =
      (geometryFlags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2)) != 0;
  bool textured2 = (geometryFlags & rpGEOMETRYTEXTURED2) != 0;
  bool normals = (geometryFlags & rpGEOMETRYNORMALS) != 0;
  D3DVERTEXELEMENT9 declaration[5];
  RxD3D9VertexStream *vertexStream;
  RwUInt8 *lockedVertexBuffer;
  RwUInt32 lockFlags;
  IDirect3DVertexBuffer9 *vertexBuffer;
  RwInt32 i;

  if (!reinstance) {
    RwUInt32 declarationIndex;
    RwUInt32 offset;
    RwInt32 numMeshes;
    RxD3D9InstanceData *instancedData;

    resEntryHeader->totalNumVertex = geometry->numVertices;

    vertexStream = &resEntryHeader->vertexStream[0];
    if (vertexStream->vertexBuffer != NULL) {
      RwD3D9DestroyVertexBuffer(
          vertexStream->stride,
          vertexStream->stride * resEntryHeader->totalNumVertex,
          vertexStream->vertexBuffer, vertexStream->offset);
      vertexStream->vertexBuffer = NULL;
    }

    vertexStream->offset = 0;
    vertexStream->managed = FALSE;
    vertexStream->dynamicLock = FALSE;

    declaration[0].Stream = 0;
    declaration[0].Offset = 0;
    declaration[0].Type = D3DDECLTYPE_FLOAT3;
    declaration[0].Method = D3DDECLMETHOD_DEFAULT;
    declaration[0].Usage = D3DDECLUSAGE_POSITION;
    declaration[0].UsageIndex = 0;
    declarationIndex = 1;
    offset = sizeof(RwV3d);
    vertexStream->stride = sizeof(RwV3d);
    vertexStream->geometryFlags = rpGEOMETRYLOCKVERTICES;

    if (textured) {
      declaration[declarationIndex].Stream = 0;
      declaration[declarationIndex].Offset = (RwUInt16)offset;
      declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT2;
      declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
      declaration[declarationIndex].Usage = D3DDECLUSAGE_TEXCOORD;
      declaration[declarationIndex].UsageIndex = 0;
      declarationIndex++;
      offset += sizeof(RwV2d);
      vertexStream->stride += sizeof(RwV2d);
      vertexStream->geometryFlags |= rpGEOMETRYLOCKTEXCOORDS;
    }

    if (textured2) {
      declaration[declarationIndex].Stream = 0;
      declaration[declarationIndex].Offset = (RwUInt16)offset;
      declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT2;
      declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
      declaration[declarationIndex].Usage = D3DDECLUSAGE_TEXCOORD;
      declaration[declarationIndex].UsageIndex = 1;
      declarationIndex++;
      offset += sizeof(RwV2d);
      vertexStream->stride += sizeof(RwV2d);
      vertexStream->geometryFlags |= rpGEOMETRYLOCKTEXCOORDS2;
    }

    if (normals) {
      declaration[declarationIndex].Stream = 0;
      declaration[declarationIndex].Offset = (RwUInt16)offset;
      declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT3;
      declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
      declaration[declarationIndex].Usage = D3DDECLUSAGE_NORMAL;
      declaration[declarationIndex].UsageIndex = 0;
      declarationIndex++;
      offset += sizeof(RwV3d);
      vertexStream->stride += sizeof(RwV3d);
      vertexStream->geometryFlags |= rpGEOMETRYLOCKNORMALS;
    }

    declaration[declarationIndex].Stream = 0xFF;
    declaration[declarationIndex].Offset = 0;
    declaration[declarationIndex].Type = D3DDECLTYPE_UNUSED;
    declaration[declarationIndex].Method = 0;
    declaration[declarationIndex].Usage = 0;
    declaration[declarationIndex].UsageIndex = 0;

    if (!RwD3D9CreateVertexDeclaration(declaration,
                                       &resEntryHeader->vertexDeclaration))
      return FALSE;

    // the SDK's own instance code (nodeD3D9WorldSectorAllInOne.c) works out
    // vbSize ahead of `managed` the same way, and the local keeps
    // &vertexStream->offset in a register for the loop below (#687, as
    // DNInstance's #800)
    RwUInt32 vbSize = vertexStream->stride * resEntryHeader->totalNumVertex;
    vertexStream->managed = TRUE;

    if (!RwD3D9CreateVertexBuffer(vertexStream->stride, vbSize,
                                  &vertexStream->vertexBuffer,
                                  &vertexStream->offset))
      return FALSE;

    resEntryHeader->useOffsets = FALSE;

    instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
    numMeshes = resEntryHeader->numMeshes;
    while (numMeshes-- > 0) {
      instancedData->baseIndex =
          instancedData->minVert + vertexStream->offset / vertexStream->stride;
      instancedData++;
    }
  } else {
    RwUInt32 numElements = 0;
    IDirect3DVertexDeclaration9 *vertexDeclaration =
        (IDirect3DVertexDeclaration9 *)resEntryHeader->vertexDeclaration;
    vertexDeclaration->GetDeclaration(declaration, &numElements);
  }

  lockedVertexBuffer = NULL;
  if (!reinstance) {
    lockFlags = rpGEOMETRYLOCKALL;
    vertexStream = &resEntryHeader->vertexStream[0];
    vertexBuffer = (IDirect3DVertexBuffer9 *)vertexStream->vertexBuffer;
    vertexBuffer->Lock(vertexStream->offset,
                       vertexStream->stride * resEntryHeader->totalNumVertex,
                       (void **)&lockedVertexBuffer, D3DLOCK_NOSYSLOCK);
  } else {
    lockFlags = geometry->lockedSinceLastInst;
    vertexStream = &resEntryHeader->vertexStream[0];
    if (lockFlags == rpGEOMETRYLOCKALL ||
        (lockFlags & vertexStream->geometryFlags)) {
      vertexBuffer = (IDirect3DVertexBuffer9 *)vertexStream->vertexBuffer;
      vertexBuffer->Lock(vertexStream->offset,
                         vertexStream->stride * resEntryHeader->totalNumVertex,
                         (void **)&lockedVertexBuffer, D3DLOCK_NOSYSLOCK);
    }
  }

  if (lockedVertexBuffer == NULL)
    return TRUE;

  if (lockFlags & rpGEOMETRYLOCKVERTICES) {
    const RwV3d *pos = morphTarget->verts;

    i = 0;
    while (declaration[i].Usage != D3DDECLUSAGE_POSITION ||
           declaration[i].UsageIndex != 0)
      i++;

    _rpD3D9VertexDeclarationInstV3d(
        declaration[i].Type, lockedVertexBuffer + declaration[i].Offset, pos,
        resEntryHeader->totalNumVertex,
        resEntryHeader->vertexStream[declaration[i].Stream].stride);
  }

  if (textured && (lockFlags & rpGEOMETRYLOCKTEXCOORDS)) {
    const RwV2d *texCoord = (const RwV2d *)geometry->texCoords[0];

    i = 0;
    while (declaration[i].Usage != D3DDECLUSAGE_TEXCOORD ||
           declaration[i].UsageIndex != 0)
      i++;

    _rpD3D9VertexDeclarationInstV2d(
        declaration[i].Type, lockedVertexBuffer + declaration[i].Offset,
        texCoord, resEntryHeader->totalNumVertex,
        resEntryHeader->vertexStream[declaration[i].Stream].stride);
  }

  if (textured2 && (lockFlags & rpGEOMETRYLOCKTEXCOORDS2)) {
    const RwV2d *texCoord = (const RwV2d *)geometry->texCoords[1];

    i = 0;
    while (declaration[i].Usage != D3DDECLUSAGE_TEXCOORD ||
           declaration[i].UsageIndex != 1)
      i++;

    _rpD3D9VertexDeclarationInstV2d(
        declaration[i].Type, lockedVertexBuffer + declaration[i].Offset,
        texCoord, resEntryHeader->totalNumVertex,
        resEntryHeader->vertexStream[declaration[i].Stream].stride);
  }

  if (normals && (lockFlags & rpGEOMETRYLOCKNORMALS)) {
    const RwV3d *normal = morphTarget->normals;

    i = 0;
    while (declaration[i].Usage != D3DDECLUSAGE_NORMAL ||
           declaration[i].UsageIndex != 0)
      i++;

    _rpD3D9VertexDeclarationInstV3d(
        declaration[i].Type, lockedVertexBuffer + declaration[i].Offset, normal,
        resEntryHeader->totalNumVertex,
        resEntryHeader->vertexStream[declaration[i].Stream].stride);
  }

  if (lockedVertexBuffer != NULL) {
    vertexBuffer = (IDirect3DVertexBuffer9 *)vertexStream->vertexBuffer;
    vertexBuffer->Unlock();
  }

  return TRUE;
}

// 0x5D8490: the all-in-one node's reinstance callback, as Android's name goes
RwBool CCustomCarEnvMapPipeline::CustomPipeInstanceCB(
    void *object, RwResEntry *resEntry,
    RxD3D9AllInOneInstanceCallBack instanceCallback) {
  if (instanceCallback &&
      !instanceCallback(object, (RxD3D9ResEntryHeader *)(resEntry + 1), TRUE))
    return FALSE;

  return TRUE;
}

// cl only emits it for its one caller, CustomPipeRenderCB, which stays compiled
// for it Android's _rpMatFXSyncEnvMap1Data, as this binary's label names it
static RwBool D3D9GetTransScaleVector(CustomEnvMapPipeMaterialData *pEnvMatData,
                                      RpAtomic *pAtomic, RwV2d *outVec) {
  float fTransSclX = pEnvMatData->GetfEnvTransSclX();
  float fTransSclY = pEnvMatData->GetfEnvTransSclY();
  const float WIDTH_OF_SECTOR = fTransSclX * 50.0f;
  const float DEPTH_OF_SECTOR = fTransSclY * 50.0f;

  RpClump *currentClump = RpAtomicGetClump(pAtomic);
  const RwMatrix *atomicLtm;

  if (currentClump)
    atomicLtm = RwFrameGetLTM(RpClumpGetFrame(currentClump));
  else
    atomicLtm = RwFrameGetLTM(RpAtomicGetFrame(pAtomic));

  RwV3d MapPos = atomicLtm->pos;

  float fInvWidth = 1.0f / WIDTH_OF_SECTOR;
  outVec->x =
      -((MapPos.x - WIDTH_OF_SECTOR * (int)(MapPos.x * fInvWidth)) * fInvWidth);
  float fInvDepth = 1.0f / DEPTH_OF_SECTOR;
  outVec->y =
      -((MapPos.y - DEPTH_OF_SECTOR * (int)(MapPos.y * fInvDepth)) * fInvDepth);

  return TRUE;
}

// (tagacc, 2026-11-15) MATCHES with the move test as `vecMove.Magnitude2DSqr()
// > 0.0f`: through the inline, vecMove's fields are first read in the late
// pool, after DotProduct reads vecForward's, which turns the dot product's x
// term (near3's requirement below). `vecMove.MagnitudeSqr()` matches too; the
// written-out sum is 2 bytes off. The function is PC only and Steam's copy is
// changed code, so its forms rest on 1.0's asm alone: the choices made only for
// the bytes were tagged under #2659 (closed). (fmb, 2026-11-20) The maintainer
// accepted them as one of equal forms (class T on #3296):
// `vecMove.MagnitudeSqr()` gives the same bytes as the Magnitude2DSqr test, and
// no witness can choose. (steamdr, 2026-11-15) Steam's VC10 copy is 5f40a0 (by
// hand). It's 632 bytes (230 masked instructions) off VC10's code for this
// text, and not by form: Steam divides each sector difference by the sector
// size in each arm (`fsub; fdiv`), where 1.0's asm and this text multiply by a
// reciprocal computed once, and its frame is 0x38 against 0x3c. So the
// re-release changed this code, and Steam can't settle the dot product's x
// term. A draft, compiled as CustomPipeRenderCB calls it. The code lines up,
// but for its frame: the original keeps the sizes and their inverses in other
// slots, and fst where this has fstp 0x5D8590: not in Android's source, which
// only has one environment map pass, so its name is invented. Slides the second
// pass's map along as the vehicle moves
// Tried (n4a): a parentheses search (scored by instruction count) found
// nothing; WIDTH/DEPTH not const, without the TransScl locals, in the other
// order, and both inverses ahead of the ftols are no better (36-44
// instructions). Also tried (nslot, 2026-11-12): class-type locals declared at
// the function's top or declared and then assigned, each function-scope local
// moved into the innermost block that holds its uses or into a block of its
// own, and chained assignments split: no change. (solo2, 2026-11-13) The clamp
// at the end is MIN then MAX: the original tests `fV < 0.1f` with `test ah, 5;
// jnp` and `fV > 0.0f` with `test ah, 41h; je`, the 0.1 path jumping past the
// second test, which is what the two macros give (an if/else-if of `>=` and
// `<=` gives `test ah, 1` and `jp`, the other way round for NaN). 24 -> 21
// instructions; the frame and the fstp/fld of the inverses are what's left.
// Each sector product as `MapPos.y * fInvDepth`, or MapPos as a CVector,
// changes nothing. (solo65, 2026-11-14) 60 -> 38 masked instructions (443 -> 36
// bytes, the original's size), and with the frame's offsets masked
// (`rank-drafts.py --stack`) none: only stack slots differ. What the asm
// showed: the original keeps each inverse on the x87 stack (`fdiv; fst [inv];
// fmul [MapPos.y]`) and reuses it from that slot, which is C2's temporary for
// `(1.0f / DEPTH_OF_SECTOR)` written at each use (the named fInvDepth/fInvWidth
// were stored, reloaded and multiplied the other way round); the `-=` arm's
// `fsubr [fOffsetU]` is a float Abs (CMaths::Abs here; fabsf and a cast of the
// double fabs give the same), as with the double fabs cl loads fOffsetU first;
// vecForward is copied whole through `lea ecx, [ebp+10h]`, CVector(const RwV3d
// &); and the sectors of the two passes are four variables (frame-model.py
// `original` had one nSectorX at two of the original's offsets), which puts
// WIDTH_OF_SECTOR and DEPTH_OF_SECTOR in the original's slots. Left: the
// original packs nSectorX with nPrevSectorY, nSectorY with nPrevSectorX and
// fPrevDist, fDist with the TransScl conversions, and has MapPos below vecMove;
// here fPrevDist shares DEPTH_OF_SECTOR's slot and vecMove is below MapPos
// (both 11 references, vecMove reaching them first). `whatif` gets the 4-byte
// slots with nSectorY one reference more than nSectorX (9:-1,10:+1); the stores
// after the bBackwards test written in both arms aren't merged (745 bytes);
// vecMove built by its constructor, and the move test as Magnitude2DSqr,
// MagnitudeSqr or DotProduct, change nothing. (frame, 2026-11-15) The FRAME
// MATCHES now (36 -> 8 bytes): each sector's fraction is written in both arms
// of an if/else on the sector's low bit, as cl hoists the shared Abs(...) ahead
// of the test and keeps only the `1.0f -` in one arm, but counts the frame
// references before that. The original's list, computed with frame-model.py and
// the #2554 packing rule (size, references, who reached the count first; size 4
// then 12): fOffsetU 8, 1/WIDTH 7, 1/DEPTH 7, WIDTH 6, DEPTH 6, nSectorX 3,
// nSectorY 3, nPrevSectorX 3, nPrevSectorY 3, fPrevDist 3, fDist 3, the two
// TransScl conversions 2 each; MapPos 13, vecMove 11, vecForward 7, vecAt 6.
// Packed: fOffsetU | 1/WIDTH | 1/DEPTH | WIDTH | DEPTH | nSectorX+nPrevSectorY
// | nSectorY+nPrevSectorX+fPrevDist | fDist+conversions | MapPos | vecMove |
// vecForward+vecAt (esp+4 up), which is every one of the original's slots. With
// one-arm ifs every sector had 2 references, so fPrevDist and fDist (3) came
// first and fPrevDist took DEPTH's slot, and MapPos tied vecMove at 11. Left, 8
// bytes, operand order only: the original computes vecMove's x*x before y*y and
// loads vecMove.x first in the dot product's x term (here y*y first,
// vecForward.x first). Assigning vecMove.y first fixes the first two (17 bytes:
// the stores then go y first), the constructor, Magnitude*, DotProduct's
// argument order and Normalise order don't. (frame2, 2026-11-15) 8 -> 4 bytes:
// a bracket round the move test's x*x (#1706) puts it first, as the original
// has it (brackets round y*y, round both, the whole sum, or the sum swapped
// don't). Left: the dot product's x term, vecMove.x loaded first in the
// original. Not moved by DotProduct's argument order, the sum written out in
// either order with or without a bracket round its x term, or the two Normalise
// calls swapped (6). (near3, 2026-11-15) 4 -> 2 bytes, and the x*x bracket is
// gone: vecMove built by its constructor and the move test reading y first. The
// operand ranks are the fields' symbol numbers (32 x number, the higher first),
// and a field gets its number at its FIRST READ: in pass 1 from a pool that
// ends at 31, then from a late pool. The original's order says vecMove.y is
// early (below vecForward.y), vecMove.x late (above vecForward.x, and the move
// test's x*x ahead of y*y with no bracket) and vecMove.z below vecForward.z.
// With the constructor nothing reads vecMove's fields before the move test,
// which then takes y = $31 (the pool's last) and x = $256; vecForward's fields
// come from the DotProduct inline ($268, $271, $272). Left: the dot product's x
// term, as $256 < $268, so vecMove.x has to be read for the first time after
// vecForward.x is; both are late, and the move test comes first in every walk
// order seen. (fm-2659, 2026-11-18) Each fraction as one ternary, `(n & 1) ?
// Abs(d) : 1.0f - Abs(d)`, matches as the both-arm if/else did (both arms count
// the shared Abs's references), as do the if/else with its test negated or `==
// 0`; `% 2` gives another frame, and the one-arm forms (`fU = Abs(d); if (!(n &
// 1)) fU = 1.0f - fU;`, or a ternary on fU) stay 36 bytes off. For vecMove,
// MagnitudeSqr matches; assigning its fields one by one, building it as a
// difference of two CVectors and testing `x != 0.0f || y != 0.0f` don't. real
// name unknown: named from its use in
// CCustomCarEnvMapPipeline::CustomPipeRenderCB (was sub_5d8590)
static bool CalculateEnvMapTransScale(RpAtomic *pAtomic,
                                      CustomEnvMapPipeMaterialData *pEnvMatData,
                                      CustomEnvMapPipeAtomicData *pAtomicData,
                                      RwV2d *outVec) {
  RpClump *currentClump = RpAtomicGetClump(pAtomic);
  const RwMatrix *atomicLtm;

  if (currentClump)
    atomicLtm = RwFrameGetLTM(RpClumpGetFrame(currentClump));
  else
    atomicLtm = RwFrameGetLTM(RpAtomicGetFrame(pAtomic));

  float fTransSclX = pEnvMatData->GetfEnvTransSclX();
  float fTransSclY = pEnvMatData->GetfEnvTransSclY();
  const float WIDTH_OF_SECTOR = fTransSclX * 50.0f;
  const float DEPTH_OF_SECTOR = fTransSclY * 50.0f;
  RwV3d MapPos = atomicLtm->pos;
  float fOffsetU = pAtomicData->fOffsetU;
  uint16 nFrame = (uint16)RWSRCGLOBAL(renderFrame);

  if (pEnvMatData->nCurrentRenderFrame != nFrame) {
    pEnvMatData->nCurrentRenderFrame = nFrame;

    int32 nSectorY = (1.0f / DEPTH_OF_SECTOR) * MapPos.y;
    int32 nSectorX = (1.0f / WIDTH_OF_SECTOR) * MapPos.x;

    // Each sector's fraction counts up across an odd sector and down across an
    // even one
    float fU =
        (nSectorX & 1)
            ? CMaths::Abs((nSectorX * WIDTH_OF_SECTOR - MapPos.x) *
                          (1.0f / WIDTH_OF_SECTOR))
            : 1.0f - CMaths::Abs((nSectorX * WIDTH_OF_SECTOR - MapPos.x) *
                                 (1.0f / WIDTH_OF_SECTOR));
    float fV =
        (nSectorY & 1)
            ? CMaths::Abs((nSectorY * DEPTH_OF_SECTOR - MapPos.y) *
                          (1.0f / DEPTH_OF_SECTOR))
            : 1.0f - CMaths::Abs((nSectorY * DEPTH_OF_SECTOR - MapPos.y) *
                                 (1.0f / DEPTH_OF_SECTOR));
    float fDist = fV + fU;

    float fPrevX = pAtomicData->fPrevMapPosX;
    float fPrevY = pAtomicData->fPrevMapPosY;

    int32 nPrevSectorY = (1.0f / DEPTH_OF_SECTOR) * fPrevY;
    int32 nPrevSectorX = (1.0f / WIDTH_OF_SECTOR) * fPrevX;

    fU = (nPrevSectorX & 1)
             ? CMaths::Abs((nPrevSectorX * WIDTH_OF_SECTOR - fPrevX) *
                           (1.0f / WIDTH_OF_SECTOR))
             : 1.0f - CMaths::Abs((nPrevSectorX * WIDTH_OF_SECTOR - fPrevX) *
                                  (1.0f / WIDTH_OF_SECTOR));
    fV = (nPrevSectorY & 1)
             ? CMaths::Abs((nPrevSectorY * DEPTH_OF_SECTOR - fPrevY) *
                           (1.0f / DEPTH_OF_SECTOR))
             : 1.0f - CMaths::Abs((nPrevSectorY * DEPTH_OF_SECTOR - fPrevY) *
                                  (1.0f / DEPTH_OF_SECTOR));
    float fPrevDist = fV + fU;

    CVector vecMove(MapPos.x - fPrevX, MapPos.y - fPrevY, 0.0f);

    bool bBackwards = false;
    if (vecMove.MagnitudeSqr() > 0.0f) {
      CVector vecForward(atomicLtm->up);

      vecMove.Normalise();
      vecForward.Normalise();

      if (DotProduct(vecForward, vecMove) < 0.0f)
        bBackwards = true;
    }

    if (bBackwards) {
      fOffsetU -= CMaths::Abs(fPrevDist - fDist);
      if (fOffsetU < 0.0f)
        fOffsetU += 1.0f;
    } else {
      fOffsetU += CMaths::Abs(fPrevDist - fDist);
      if (fOffsetU >= 1.0f)
        fOffsetU -= 1.0f;
    }

    pAtomicData->fOffsetU = fOffsetU;
    pAtomicData->fPrevMapPosX = MapPos.x;
    pAtomicData->fPrevMapPosY = MapPos.y;
  }

  RwV3d vecAt = atomicLtm->at;
  float fV = vecAt.x + vecAt.y;

  fV = MIN(fV, 0.1f);
  fV = MAX(fV, 0.0f);

  if (vecAt.z < 0.0f)
    fV = 1.0f - fV;

  outVec->x = -fOffsetU;
  outVec->y = fV;

  return true;
}

// PS2 Visuals (#5791): the PS2's car shine, a mesh's environment map and
// specular map each an additive pass after it (VehicleShinePS2.h), drawn here
// through a vertex shader that works their texture coordinates out as the PS2's
// VU1 does: D3D9's fixed function can't add the second texture coordinates to
// the normal's, nor reflect the light. The pixels are fixed function: the
// texture times the vertex colour, doubled (D3DTOP_MODULATE2X: the PS2's
// colour goes to almost 2), added to the frame.

/* fxc 10.1 (the Windows 10 SDK's) /T vs_2_0 /O3 of:
     float4x4 transform : register(c0);
     float4 rowU : register(c4);
     float4 rowV : register(c5);
     float4 rowW : register(c6);
     float4 shine : register(c7);
     float4 fog : register(c8);
     struct Out {
       float4 position : POSITION;
       float4 colour : COLOR0;
       float2 st : TEXCOORD0;
       float fog : FOG;
     };
     Out main(float4 position : POSITION, float3 normal : NORMAL) {
       Out o;
       o.position = mul(position, transform);
       float3 N = float3(dot(normal, rowU.xyz), dot(normal, rowV.xyz),
   dot(normal, rowW.xyz)); float3 L = float3(rowU.w, rowV.w, rowW.w); float3 R =
   L - 2.0 * dot(N, L) * N; float2 env = float2(dot(float4(normal, 1.0), rowU),
   dot(float4(normal, 1.0), rowV)); o.st = lerp(env, 0.5 + 0.5 * R.xy, shine.y);
       float lit = lerp(1.0, R.z < 0.0 ? 1.0 : 0.0, shine.y);
       o.colour = float4(shine.xxx * lit, 1.0);
       o.fog = saturate((fog.x - o.position.w) * fog.y);
       return o;
     }
   for the environment map from the normal alone, and the specular map: c0-c3
   the world, view and projection matrix's columns, c4-c6 the pass's u, v and w
   (VehicleShinePS2Pass), c7 its colour / 2 and 1 for the specular map, c8 the
   fog's end and 1 / (end - start), for D3D9's vertex fog (table fog takes the
   depth itself) */
static const RwUInt32 ShineVertexShaderCode[] = {
    0xfffe0200, 0x0043fffe, 0x42415443, 0x0000001c, 0x000000df, 0xfffe0200,
    0x00000006, 0x0000001c, 0x00008100, 0x000000d8, 0x00000094, 0x00080002,
    0x00220001, 0x00000098, 0x00000000, 0x000000a8, 0x00040002, 0x00120001,
    0x00000098, 0x00000000, 0x000000ad, 0x00050002, 0x00160001, 0x00000098,
    0x00000000, 0x000000b2, 0x00060002, 0x001a0001, 0x00000098, 0x00000000,
    0x000000b7, 0x00070002, 0x001e0001, 0x00000098, 0x00000000, 0x000000bd,
    0x00000002, 0x00020004, 0x000000c8, 0x00000000, 0x00676f66, 0x00030001,
    0x00040001, 0x00000001, 0x00000000, 0x55776f72, 0x776f7200, 0x6f720056,
    0x73005777, 0x656e6968, 0x61727400, 0x6f66736e, 0xab006d72, 0x00030003,
    0x00040004, 0x00000001, 0x00000000, 0x325f7376, 0x4d00305f, 0x6f726369,
    0x74666f73, 0x29522820, 0x534c4820, 0x6853204c, 0x72656461, 0x6d6f4320,
    0x656c6970, 0x30312072, 0xab00312e, 0x05000051, 0xa00f0009, 0x3f800000,
    0x00000000, 0x3f000000, 0xbf800000, 0x0200001f, 0x80000000, 0x900f0000,
    0x0200001f, 0x80000003, 0x900f0001, 0x03000009, 0xc0010000, 0x90e40000,
    0xa0e40000, 0x03000009, 0xc0020000, 0x90e40000, 0xa0e40001, 0x03000009,
    0xc0040000, 0x90e40000, 0xa0e40002, 0x03000008, 0x80010000, 0x90e40001,
    0xa0e40004, 0x03000008, 0x80020000, 0x90e40001, 0xa0e40005, 0x03000008,
    0x80040000, 0x90e40001, 0xa0e40006, 0x02000001, 0x80010001, 0xa0ff0004,
    0x02000001, 0x80020001, 0xa0ff0005, 0x02000001, 0x80040001, 0xa0ff0006,
    0x03000008, 0x80080000, 0x80e40000, 0x80e40001, 0x03000002, 0x80080000,
    0x80ff0000, 0x80ff0000, 0x04000004, 0x80070000, 0x80ff0000, 0x81e40000,
    0x80e40001, 0x04000004, 0x80030000, 0x80e40000, 0xa0aa0009, 0xa0aa0009,
    0x0300000c, 0x80040000, 0x80aa0000, 0xa0550009, 0x03000002, 0x80040000,
    0x80aa0000, 0xa0ff0009, 0x02000001, 0x80010001, 0xa0000009, 0x04000004,
    0x80040000, 0xa0550007, 0x80aa0000, 0x80000001, 0x03000005, 0xd0070000,
    0x80aa0000, 0xa0000007, 0x04000004, 0x800f0001, 0x90240001, 0xa0400009,
    0xa0150009, 0x03000009, 0x80010002, 0x80e40001, 0xa0e40004, 0x03000009,
    0x80020002, 0x80e40001, 0xa0e40005, 0x03000002, 0x80030000, 0x80e40000,
    0x81e40002, 0x04000004, 0xe0030000, 0xa0550007, 0x80e40000, 0x80e40002,
    0x03000009, 0x80010000, 0x90e40000, 0xa0e40003, 0x03000002, 0x80020000,
    0x81000000, 0xa0000008, 0x02000001, 0xc0080000, 0x80000000, 0x03000005,
    0x80010000, 0x80550000, 0xa0550008, 0x0300000b, 0x80010000, 0x80000000,
    0xa0550009, 0x0300000a, 0xc00f0001, 0x80000000, 0xa0000009, 0x02000001,
    0xd0080000, 0xa0000009, 0x0000ffff,
};

/* fxc 10.1 /T vs_2_0 /O3 of:
     float4x4 transform : register(c0);
     float4 rowU : register(c4);
     float4 rowV : register(c5);
     float4 rowW : register(c6);
     float4 shine : register(c7);
     float4 fog : register(c8);
     struct Out {
       float4 position : POSITION;
       float4 colour : COLOR0;
       float2 st : TEXCOORD0;
       float fog : FOG;
     };
     Out main(float4 position : POSITION, float3 normal : NORMAL, float2 uv2 :
   TEXCOORD1) { Out o; o.position = mul(position, transform); o.st =
   float2(dot(float4(normal, 1.0), rowU) + dot(uv2, rowW.xy),
                     dot(float4(normal, 1.0), rowV) + dot(uv2, rowW.zw));
       o.colour = float4(shine.xxx, 1.0);
       o.fog = saturate((fog.x - o.position.w) * fog.y);
       return o;
     }
   for the second environment map, from the normal and the second texture
   coordinates (the vertex declaration has them: rpGEOMETRYTEXTURED2) */
static const RwUInt32 Shine2VertexShaderCode[] = {
    0xfffe0200, 0x0043fffe, 0x42415443, 0x0000001c, 0x000000df, 0xfffe0200,
    0x00000006, 0x0000001c, 0x00008100, 0x000000d8, 0x00000094, 0x00080002,
    0x00220001, 0x00000098, 0x00000000, 0x000000a8, 0x00040002, 0x00120001,
    0x00000098, 0x00000000, 0x000000ad, 0x00050002, 0x00160001, 0x00000098,
    0x00000000, 0x000000b2, 0x00060002, 0x001a0001, 0x00000098, 0x00000000,
    0x000000b7, 0x00070002, 0x001e0001, 0x00000098, 0x00000000, 0x000000bd,
    0x00000002, 0x00020004, 0x000000c8, 0x00000000, 0x00676f66, 0x00030001,
    0x00040001, 0x00000001, 0x00000000, 0x55776f72, 0x776f7200, 0x6f720056,
    0x73005777, 0x656e6968, 0x61727400, 0x6f66736e, 0xab006d72, 0x00030003,
    0x00040004, 0x00000001, 0x00000000, 0x325f7376, 0x4d00305f, 0x6f726369,
    0x74666f73, 0x29522820, 0x534c4820, 0x6853204c, 0x72656461, 0x6d6f4320,
    0x656c6970, 0x30312072, 0xab00312e, 0x05000051, 0xa00f0009, 0x3f800000,
    0x00000000, 0x00000000, 0x00000000, 0x0200001f, 0x80000000, 0x900f0000,
    0x0200001f, 0x80000003, 0x900f0001, 0x0200001f, 0x80010005, 0x900f0002,
    0x03000009, 0xc0010000, 0x90e40000, 0xa0e40000, 0x03000009, 0xc0020000,
    0x90e40000, 0xa0e40001, 0x03000009, 0xc0040000, 0x90e40000, 0xa0e40002,
    0x04000004, 0x800f0000, 0x90240001, 0xa0400009, 0xa0150009, 0x03000009,
    0x80010001, 0x80e40000, 0xa0e40004, 0x03000009, 0x80010000, 0x80e40000,
    0xa0e40005, 0x03000005, 0x800f0002, 0x90440002, 0xa0e40006, 0x03000002,
    0x80060000, 0x80f40002, 0x80e00002, 0x03000002, 0xe0010000, 0x80550000,
    0x80000001, 0x03000002, 0xe0020000, 0x80aa0000, 0x80000000, 0x03000009,
    0x80010000, 0x90e40000, 0xa0e40003, 0x03000002, 0x80020000, 0x81000000,
    0xa0000008, 0x02000001, 0xc0080000, 0x80000000, 0x03000005, 0x80010000,
    0x80550000, 0xa0550008, 0x0300000b, 0x80010000, 0x80000000, 0xa0550009,
    0x0300000a, 0xc00f0001, 0x80000000, 0xa0000009, 0x02000001, 0x80030000,
    0xa0e40009, 0x04000004, 0xd00f0000, 0xa0000007, 0x80400000, 0x80150000,
    0x0000ffff,
};

static void *ShineVertexShader = NULL;
static void *Shine2VertexShader = NULL;
static RwBool ShineVertexShadersFailed = FALSE; /* the device takes no vs_2_0 */

static void DestroyShineVertexShaders() {
  if (ShineVertexShader)
    RwD3D9DeleteVertexShader(ShineVertexShader);
  if (Shine2VertexShader)
    RwD3D9DeleteVertexShader(Shine2VertexShader);
  ShineVertexShader = NULL;
  Shine2VertexShader = NULL;
  ShineVertexShadersFailed = FALSE;
}

// the passes' draw, also the buildings' PS2 environment map pass
// (CustomBuildingPipeline.cpp's D3D9RenderBuildingPS2, #5791)
void D3D9DrawShinePassesPS2(RxD3D9ResEntryHeader *resEntryHeader,
                            RxD3D9InstanceData *instancedData,
                            const VehicleShinePS2Pass *passes,
                            RwInt32 numPasses) {
  if (numPasses == 0)
    return;

  if (!ShineVertexShader && !ShineVertexShadersFailed) {
    if (!RwD3D9CreateVertexShader(ShineVertexShaderCode, &ShineVertexShader) ||
        !RwD3D9CreateVertexShader(Shine2VertexShaderCode,
                                  &Shine2VertexShader)) {
      DestroyShineVertexShaders();
      ShineVertexShadersFailed = TRUE;
    }
  }
  if (ShineVertexShadersFailed)
    return;

  // the vertices as the fixed function places them: world, view, projection
  D3DMATRIX world, view, projection, worldView, transform;
  RwD3D9GetTransform(D3DTS_WORLD, &world);
  RwD3D9GetTransform(D3DTS_VIEW, &view);
  RwD3D9GetTransform(D3DTS_PROJECTION, &projection);
  for (RwInt32 r = 0; r < 4; r++) {
    for (RwInt32 c = 0; c < 4; c++) {
      worldView.m[r][c] =
          world.m[r][0] * view.m[0][c] + world.m[r][1] * view.m[1][c] +
          world.m[r][2] * view.m[2][c] + world.m[r][3] * view.m[3][c];
    }
  }
  for (RwInt32 r = 0; r < 4; r++) {
    for (RwInt32 c = 0; c < 4; c++) {
      transform.m[r][c] = worldView.m[r][0] * projection.m[0][c] +
                          worldView.m[r][1] * projection.m[1][c] +
                          worldView.m[r][2] * projection.m[2][c] +
                          worldView.m[r][3] * projection.m[3][c];
    }
  }
  float constants[9][4];
  for (RwInt32 c = 0; c < 4; c++) {
    for (RwInt32 r = 0; r < 4; r++)
      constants[c][r] = transform.m[r][c];
  }
  RwUInt32 fogStart, fogEnd;
  RwD3D9GetRenderState(D3DRS_FOGSTART, &fogStart);
  RwD3D9GetRenderState(D3DRS_FOGEND, &fogEnd);
  float start, end;
  memcpy(&start, &fogStart, sizeof(start));
  memcpy(&end, &fogEnd, sizeof(end));
  constants[8][0] = end;
  constants[8][1] = end > start ? 1.0f / (end - start) : 0.0f;
  constants[8][2] = 0.0f;
  constants[8][3] = 0.0f;

  // added (ALPHA_2's Cs * FIX + Cd), fogged to black (the pass's FOGCOL 0),
  // depth tested where the mesh is (ZTST GEQUAL: the PS2's z grows nearer) and
  // not written
  void *vertexAlpha, *srcBlend, *destBlend, *zWrite, *fogColour;
  RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vertexAlpha);
  RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcBlend);
  RwRenderStateGet(rwRENDERSTATEDESTBLEND, &destBlend);
  RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zWrite);
  RwRenderStateGet(rwRENDERSTATEFOGCOLOR, &fogColour);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEFOGCOLOR, nullptr);

  RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
  RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
  RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
  RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
  RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  _rwD3D9SetPixelShader(NULL);

  for (RwInt32 i = 0; i < numPasses; i++) {
    const VehicleShinePS2Pass &pass = passes[i];
    for (RwInt32 c = 0; c < 4; c++) {
      constants[4][c] = pass.u[c];
      constants[5][c] = pass.v[c];
      constants[6][c] = pass.w[c];
    }
    constants[7][0] = pass.colour * 0.5f;
    constants[7][1] = pass.specular ? 1.0f : 0.0f;
    constants[7][2] = 0.0f;
    constants[7][3] = 0.0f;

    RwD3D9SetTexture(pass.texture, 0);
    _rwD3D9SetVertexShader(pass.texCoords1 ? Shine2VertexShader
                                           : ShineVertexShader);
    RwD3D9SetVertexShaderConstant(0, constants, 9);

    if (resEntryHeader->indexBuffer != NULL)
      _rwD3D9DrawIndexedPrimitive(
          resEntryHeader->primType, instancedData->baseIndex, 0,
          instancedData->numVertices, instancedData->startIndex,
          instancedData->numPrimitives);
    else
      _rwD3D9DrawPrimitive(resEntryHeader->primType, instancedData->baseIndex,
                           instancedData->numPrimitives);
  }

  _rwD3D9SetVertexShader(NULL);
  RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
  RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
  RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, vertexAlpha);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, srcBlend);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, destBlend);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, zWrite);
  RwRenderStateSet(rwRENDERSTATEFOGCOLOR, fogColour);
}

static void DrawShinePS2(RxD3D9ResEntryHeader *resEntryHeader,
                         RxD3D9InstanceData *instancedData, RpAtomic *atomic,
                         RwUInt32 geometryFlags) {
  VehicleShinePS2Pass passes[2];
  RwInt32 numPasses = CVehicleShinePS2::GetPasses(
      atomic, instancedData->material,
      (geometryFlags & rpGEOMETRYTEXTURED2) ? TRUE : FALSE, passes);
  D3D9DrawShinePassesPS2(resEntryHeader, instancedData, passes, numPasses);
}

// Fix from SilentPatch (MIT, by Silent): CustomPipeRenderCB's specular light is
// device light 8, past every light RenderWare numbers for the world (the sun
// and the six extra directionals, 0-6). PC used 1, the index RenderWare had
// given one of the atomic's own lights: that light was replaced for the
// specular mesh and switched off for the atomic's meshes after it, so lights on
// vehicles came and went with their materials
#define SPECULAR_LIGHT_INDEX 8

void CCustomCarEnvMapPipeline::CustomPipeRenderCB(RwResEntry *repEntry,
                                                  void *object, RwUInt8 type,
                                                  RwUInt32 flags) {
  RxD3D9ResEntryHeader *resEntryHeader;
  RxD3D9InstanceData *instancedData;
  RwInt32 numMeshes;
  RwBool noLighting;
  RwUInt32 lighting = FALSE;
  float fLightingMult = m_EnvMapLightingMult * 1.85f;
  RpAtomic *atomic = (RpAtomic *)object;
  const RwUInt32 geometryFlags =
      RpGeometryGetFlags(RpAtomicGetGeometry(atomic));
  const bool bNoExtraPasses = (CVisibilityPlugins::GetAtomicId(atomic) &
                               (VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES_LOD |
                                VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES)) != 0;
  // Fix from SilentPatch (MIT, by Silent): blown-up vehicles are coloured right
  // and don't shine. A wreck's atomics have VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES
  // (BlowUpCar) and RenderOneNonRoad draws it scorched, with the directional
  // light off (WorldReplaceNormalLightsWithScorched). bNoExtraPasses keeps the
  // environment maps off it, but at Visual FX quality High and up the specular
  // pass below ignores it, and its light (ambient 0.75, diffuse 0.25:
  // CClouds::RenderHorizon) lit the wreck's specular materials far above the
  // scorched darkness and made them shine. A scorched wreck gets no specular
  // pass either. (SilentPatch also skips the two environment map passes there,
  // which bNoExtraPasses already does in this source.)
  const bool bScorched = (CVisibilityPlugins::GetAtomicId(atomic) &
                          VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES) &&
                         !(RpLightGetFlags(pDirect) & rpLIGHTLIGHTATOMICS);

  const bool bShinePS2 = CVehicleShinePS2::IsOn() != FALSE;

  _rwD3D9EnableClippingIfNeeded(atomic, type);

  RwD3D9GetRenderState(D3DRS_LIGHTING, &lighting);
  if (!lighting && !(flags & rxGEOMETRY_PRELIT)) {
    noLighting = TRUE;

    RwD3D9SetTexture(NULL, 0);
    RwD3D9SetRenderState(D3DRS_TEXTUREFACTOR, 0xFF000000);
    RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TFACTOR);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_TFACTOR);
  } else {
    noLighting = FALSE;
  }

  resEntryHeader = (RxD3D9ResEntryHeader *)(repEntry + 1);
  instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);

  if (resEntryHeader->indexBuffer != NULL)
    RwD3D9SetIndices(resEntryHeader->indexBuffer);

  _rwD3D9SetStreams(resEntryHeader->vertexStream, resEntryHeader->useOffsets);

  RwD3D9SetVertexDeclaration(resEntryHeader->vertexDeclaration);

  numMeshes = resEntryHeader->numMeshes;
  while (numMeshes-- > 0) {
    RpMaterial *pMaterial = instancedData->material;
    uint32 passMask = CARFX_GET_PASS_CFG(pMaterial);
    CustomEnvMapPipeMaterialData *pEnvMatData = ENVMAPPIPEDATAPTR(pMaterial);
    bool bEnvMap1 = (passMask & CARFX_ENVMAP1_PASS_BIT) && !bNoExtraPasses;
    // the flag's test as a `?:` (or a bool cast): its `shr 7; test dl, 1` is
    // the original's, where `!= 0` and the bare
    // `&` give a `test al, al; js` 13 bytes shorter (#3470; no copy of an
    // inline helper is in the original)
    bool bEnvMap2 = (passMask & CARFX_ENVMAP2_PASS_BIT) && !bNoExtraPasses &&
                    ((geometryFlags & rpGEOMETRYTEXTURED2) ? true : false);
    bool bSpecMap;
    float fSpecular;
    float fPower;

    if (g_fx.GetFxQuality() >= FX_QUALITY_HIGH)
      bSpecMap = (passMask >> 2) & 1;
    else
      bSpecMap = (passMask & CARFX_SPECMAP_PASS_BIT) && !bNoExtraPasses;
    if (bScorched)
      bSpecMap = false;
    // PS2 Visuals (#5791): the mesh is drawn with neither, and the PS2's
    // passes follow it (DrawShinePS2)
    if (bShinePS2) {
      bEnvMap1 = false;
      bEnvMap2 = false;
      bSpecMap = false;
    }

    if (bSpecMap && lighting) {
      CustomSpecMapPipeMaterialData *pSpecMatData =
          SPECMAPPIPEDATAPTR(pMaterial);

      RwD3D9SetLight(SPECULAR_LIGHT_INDEX, &specularLight);
      RwD3D9EnableLight(SPECULAR_LIGHT_INDEX, TRUE);

      fSpecular = fLightingMult * pSpecMatData->fSpecularity * 2.0f;
      if (fSpecular > 1.0f)
        fSpecular = 1.0f;

      fPower = pSpecMatData->fSpecularity * 100.0f;

      RwD3D9SetRenderState(D3DRS_SPECULARENABLE, TRUE);
      RwD3D9SetRenderState(D3DRS_LOCALVIEWER, FALSE);
      RwD3D9SetRenderState(D3DRS_SPECULARMATERIALSOURCE, D3DMCS_MATERIAL);
    } else {
      RwD3D9SetRenderState(D3DRS_SPECULARENABLE, FALSE);
      fSpecular = 0.0f;
      fPower = 0.0f;
    }

    RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);

    if (bEnvMap1) {
      static RwReal matrix[4][4];
      RwV2d transScale;

      RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,
                       (void *)rwTEXTUREADDRESSWRAP);

      transScale.x = 0.0f;
      transScale.y = 0.0f;

      matrix[0][0] = pEnvMatData->GetfEnvScaleX();
      matrix[1][1] = pEnvMatData->GetfEnvScaleY();
      matrix[2][2] = matrix[3][3] = 1.0f;

      D3D9GetTransScaleVector(pEnvMatData, atomic, &transScale);

      matrix[2][0] = transScale.x;
      matrix[2][1] = transScale.y;

      RwD3D9SetTransform(D3DTS_TEXTURE1, matrix);
      RwD3D9SetTexture(pEnvMatData->pEnvTexture, 1);

      int32 shininess =
          pEnvMatData->GetfShininess() * fLightingMult * ENVMAP_SHININESS_SCALE;
      if (shininess > 255)
        shininess = 255;

      RwD3D9SetRenderState(D3DRS_TEXTUREFACTOR,
                           D3DCOLOR_ARGB(0xFF, (RwUInt8)shininess,
                                         (RwUInt8)shininess,
                                         (RwUInt8)shininess));
      RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MULTIPLYADD);
      RwD3D9SetTextureStageState(1, D3DTSS_COLORARG0, D3DTA_CURRENT);
      RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
      RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TFACTOR);
      RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
      RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
      RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
      RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX,
                                 D3DTSS_TCI_CAMERASPACENORMAL | 1);
      RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS,
                                 D3DTTFF_COUNT3 | D3DTTFF_PROJECTED);
      RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
    }

    if (bEnvMap2) {
      static RwReal matrix2[4][4];
      RwV2d transScale;

      RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,
                       (void *)rwTEXTUREADDRESSWRAP);

      transScale.x = 0.0f;
      transScale.y = 0.0f;

      CustomEnvMapPipeAtomicData *pAtomicData =
          AllocEnvMapPipeAtomicData(atomic);
      if (pAtomicData)
        CalculateEnvMapTransScale(atomic, pEnvMatData, pAtomicData,
                                  &transScale);

      matrix2[0][0] = matrix2[1][1] = matrix2[2][2] = matrix2[3][3] = 1.0f;
      matrix2[2][0] = transScale.x;
      matrix2[2][1] = transScale.y;

      RwD3D9SetTransform(D3DTS_TEXTURE1, matrix2);
      RwD3D9SetTexture(pEnvMatData->pEnvTexture, 1);

      int32 shininess = fLightingMult * 24.0f;
      if (shininess > 255)
        shininess = 255;

      RwD3D9SetRenderState(D3DRS_TEXTUREFACTOR,
                           ((RwUInt8)shininess << 24) | 0xFFFFFF);
      RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_BLENDFACTORALPHA);
      RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
      RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
      RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
      RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
      RwD3D9SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
      RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
      RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS,
                                 D3DTTFF_COUNT2);
      RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
    }

    if (instancedData->vertexAlpha ||
        instancedData->material->color.alpha != 0xFF)
      _rwD3D9RenderStateVertexAlphaEnable(TRUE);
    else
      _rwD3D9RenderStateVertexAlphaEnable(FALSE);

    if (!noLighting) {
      if (lighting) {
        RwRGBA color;
        color.red = instancedData->material->color.red;
        color.green = instancedData->material->color.green;
        color.blue = instancedData->material->color.blue;
        color.alpha = instancedData->material->color.alpha;

        // the colours that mark the car's paint and lights (VehicleModelInfo.h)
        // count as black here
        switch (*(RwUInt32 *)&color & VEHICLE_MATCOL_MASK) {
        case VEHICLE_MATCOL_LIGHT_REAR_RIGHT:
        case VEHICLE_MATCOL_LIGHT_FRONT_LEFT:
        case VEHICLE_MATCOL_PRIMARY:
        case VEHICLE_MATCOL_LIGHT_REAR_LEFT:
        case VEHICLE_MATCOL_SECONDARY:
        case VEHICLE_MATCOL_LIGHT_FRONT_RIGHT:
        case VEHICLE_MATCOL_QUATERNARY:
        case VEHICLE_MATCOL_TERTIARY:
          color.red = color.green = color.blue = 0;
          break;
        }

        SetSurfacePropertiesWithSpecular(&instancedData->material->surfaceProps,
                                         &color, flags, fSpecular, fPower);
      }

      D3D9RenderPreLit(resEntryHeader, instancedData, flags,
                       instancedData->material->texture);
      if (bShinePS2 && lighting)
        DrawShinePS2(resEntryHeader, instancedData, atomic, geometryFlags);
    } else {
      D3D9RenderNotLit(resEntryHeader, instancedData);
    }

    if (bSpecMap && lighting) {
      RwD3D9SetRenderState(D3DRS_SPECULARENABLE, FALSE);
      RwD3D9EnableLight(SPECULAR_LIGHT_INDEX, FALSE);
    }

    instancedData++;
  }

  RestoreSurfaceProperties();

  RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
  RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
}

RxPipeline *CCustomCarEnvMapPipeline::CreateCustomD3D9ObjPipe() {
  RxPipeline *pipe = RxPipelineCreate();

  if (pipe) {
    RxLockedPipe *lpipe = RxPipelineLock(pipe);
    if (lpipe) {
      RxNodeDefinition *instanceNode = RxNodeDefinitionGetD3D9AtomicAllInOne();

      lpipe = RxLockedPipeAddFragment(lpipe, NULL, instanceNode, NULL);
      if (RxLockedPipeUnlock(lpipe)) {
        RxPipelineNode *allinone =
            RxPipelineFindNodeByName(pipe, instanceNode->name, NULL, NULL);

        RxD3D9AllInOneSetInstanceCallBack(
            allinone, RxD3D9AllInOneGetInstanceCallBack(allinone));
        RxD3D9AllInOneSetReinstanceCallBack(allinone, CustomPipeInstanceCB);
        RxD3D9AllInOneSetRenderCallBack(allinone, CustomPipeRenderCB);

        pipe->pluginId = CUSTOM_CAR_ENVMAP_PIPE_ID;
        pipe->pluginData = CUSTOM_CAR_ENVMAP_PIPE_ID;

        return pipe;
      }
    }

    RxPipelineDestroy(pipe);
  }

  return NULL;
}

RwBool CCustomCarEnvMapPipeline::CreatePipe() {
  ObjPipeline = CreateCustomD3D9ObjPipe();
  if (!ObjPipeline)
    return FALSE;

  if (!IsEnvirinmentMappingSupprted())
    return FALSE;

  memset(&specularLight, 0, sizeof(specularLight));

  m_gEnvMapPipeMatDataPool = new CustomEnvMapPipeMaterialDataPool(
      NUM_ENVMAP_PIPE_MATERIAL_DATA, "CustomEnvMapPipeMatDataPool");
  m_gEnvMapPipeAtmDataPool = new CustomEnvMapPipeAtomicDataPool(
      NUM_ENVMAP_PIPE_ATOMIC_DATA, "CustomEnvMapPipeAtmDataPool");
  m_gSpecMapPipeMatDataPool = new CustomSpecMapPipeMaterialDataPool(
      NUM_SPECMAP_PIPE_MATERIAL_DATA, "CustomSpecMapPipeMaterialDataPool");

  return TRUE;
}

void CCustomCarEnvMapPipeline::DestroyPipe() {
  DestroyShineVertexShaders();

  delete m_gEnvMapPipeMatDataPool;
  m_gEnvMapPipeMatDataPool = NULL;

  delete m_gEnvMapPipeAtmDataPool;
  m_gEnvMapPipeAtmDataPool = NULL;

  delete m_gSpecMapPipeMatDataPool;
  m_gSpecMapPipeMatDataPool = NULL;

  if (ObjPipeline) {
    RxPipelineDestroy(ObjPipeline);
    ObjPipeline = NULL;
  }
}

// CClouds::RenderHorizon (5d8870) and IsEnvirinmentMappingSupprted (5d8980) are
// this file's: the original has them between CalculateEnvMapTransScale (5d8590)
// and GetFXMatEnvTexture (5d89d0), in the run of this file's code, and Android
// has neither (it has no D3D). The light's direction is copied a float at a
// time, as D3DVECTOR has no conversion from CVector; it compiles to the same
// three moves as a struct copy
void CClouds::RenderHorizon() {
  memset(&specularLight, 0, sizeof(specularLight));

  RwMatrix *pMatrix = RwFrameGetMatrix(RpLightGetFrame(pDirect));
  CVector dir = pMatrix->at;
  dir.Normalise();
  specularLight.Direction.x = dir.x;
  specularLight.Direction.y = dir.y;
  specularLight.Direction.z = dir.z;

  specularLight.Type = D3DLIGHT_DIRECTIONAL;
  // Fix from SilentPatch (MIT, by Silent; this part by aap): the specular
  // pass's light adds only specular, no diffuse or ambient. CustomPipeRenderCB
  // turns it on for every mesh with a specular map, on top of the world's
  // lights, and its 0.25 diffuse and 0.75 ambient lit those parts of a vehicle
  // (its paint, mostly) again: the sun's directional light a second time (once
  // timecyc.dat's directional multiplier is read as 1.0, #5094), and an ambient
  // term far above the timecycle's at night. 0.0 for both, alpha kept at 1.0.
  specularLight.Diffuse.r = 0.0f;
  specularLight.Diffuse.g = 0.0f;
  specularLight.Diffuse.b = 0.0f;
  specularLight.Diffuse.a = 1.0f;
  specularLight.Ambient.r = 0.0f;
  specularLight.Ambient.g = 0.0f;
  specularLight.Ambient.b = 0.0f;
  specularLight.Ambient.a = 1.0f;
  specularLight.Specular.r = 0.65f;
  specularLight.Specular.g = 0.65f;
  specularLight.Specular.b = 0.65f;
  specularLight.Specular.a = 1.0f;
  specularLight.Range = 1000.0f;
  specularLight.Falloff = 0.0f;
  specularLight.Attenuation0 = 1.0f;
  specularLight.Attenuation1 = 0.0f;
  specularLight.Attenuation2 = 0.0f;
}

// The device takes the environment map's passes: more than one blend stage, two
// textures at a time and the two texture ops, and its shade caps' bit 9
RwBool IsEnvirinmentMappingSupprted() {
  const D3DCAPS9 *pCaps = (const D3DCAPS9 *)RwD3D9GetCaps();

  // d3d9caps.h's MaxTextureBlendStages is a DWORD, and this test is signed
  if ((Int32)pCaps->MaxTextureBlendStages <= 1)
    return FALSE;
  if (pCaps->MaxSimultaneousTextures < 2)
    return FALSE;
  if (!((pCaps->TextureOpCaps >> 13) & 1))
    return FALSE;
  if (!((pCaps->TextureOpCaps >> 24) & 1))
    return FALSE;
  return (pCaps->ShadeCaps >> 9) & 1;
}

// the material's MatFX environment map texture (its second pass's)
static RwTexture *GetFXMatEnvTexture(RpMaterial *pMaterial) {
  if (!pMaterial)
    return NULL;

  rpMatFXMaterialData *pMaterialData = *MATFXMATERIALGETDATA(pMaterial);

  RwTexture *envTexture = pMaterialData->data[rpSECONDPASS].data.envMap.texture;
  return envTexture;
}

// PC sets the addressing before the filter mode, where Android sets the filter
// mode first
void CCustomCarEnvMapPipeline::SetFxEnvTexture(RpMaterial *pMaterial,
                                               RwTexture *fxTexture) {
  CustomEnvMapPipeMaterialData *pData =
      DuplicateCustomEnvMapPipeMaterialData(ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  if (!fxTexture) {
    pData->pEnvTexture = GetFXMatEnvTexture(pMaterial);

    if (pData->pEnvTexture == NULL || pData->GetfShininess() == 0.0f) {
      m_gEnvMapPipeMatDataPool->Delete(pData);
      CustomEnvMapPipeMaterialData **ppData = ENVMAPPIPEDATAPTRPTR(pMaterial);
      *ppData = &fakeEnvMapPipeMatData;
      pData = *ppData;
    }
  } else {
    pData->pEnvTexture = fxTexture;
  }

  RwTexture *pTexture = pData->pEnvTexture;
  if (pTexture) {
    RwTextureSetAddressing(pTexture, rwTEXTUREADDRESSWRAP);
    RwTextureSetFilterMode(pTexture, rwFILTERLINEAR);
  }
}

RwTexture *CCustomCarEnvMapPipeline::GetFxEnvTexture(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return NULL;

  return pData->pEnvTexture;
}

void CCustomCarEnvMapPipeline::SetFxEnvScale(RpMaterial *pMaterial,
                                             float envScaleX, float envScaleY) {
  CustomEnvMapPipeMaterialData *pData =
      DuplicateCustomEnvMapPipeMaterialData(ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  pData->SetfEnvScaleX(envScaleX);
  pData->SetfEnvScaleY(envScaleY);
}

float CCustomCarEnvMapPipeline::GetFxEnvScaleX(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvScaleX();
}

float CCustomCarEnvMapPipeline::GetFxEnvScaleY(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvScaleY();
}

void CCustomCarEnvMapPipeline::SetFxEnvTransScl(RpMaterial *pMaterial,
                                                float envTransX,
                                                float envTransY) {
  CustomEnvMapPipeMaterialData *pData =
      DuplicateCustomEnvMapPipeMaterialData(ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  pData->SetfEnvTransSclX(envTransX);
  pData->SetfEnvTransSclY(envTransY);
}

float CCustomCarEnvMapPipeline::GetFxEnvTransSclX(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvTransSclX();
}

float CCustomCarEnvMapPipeline::GetFxEnvTransSclY(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvTransSclY();
}

void CCustomCarEnvMapPipeline::SetFxEnvShininess(RpMaterial *pMaterial,
                                                 float envShininess) {
  CustomEnvMapPipeMaterialData *pData =
      DuplicateCustomEnvMapPipeMaterialData(ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (pData)
    pData->SetfShininess(envShininess);
}

// Materials with the default settings share fakeEnvMapPipeMatData: one about to
// change gets its own copy from the pool first (and keeps the shared one if the
// pool is full)
CustomEnvMapPipeMaterialData *
CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
    CustomEnvMapPipeMaterialData **ppData) {
  CustomEnvMapPipeMaterialData *pData = *ppData;

  if (pData == &fakeEnvMapPipeMatData) {
    // stored and tested through ppData: the callers that inline this test New's
    // result in eax, then copy it
    *ppData = m_gEnvMapPipeMatDataPool->New();
    // PC returns early here, where Android's copies only if (pData)
    if (!*ppData)
      return NULL;
    pData = *ppData;
    *pData = fakeEnvMapPipeMatData;
  }

  return pData;
}

float CCustomCarEnvMapPipeline::GetFxEnvShininess(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfShininess();
}

void CCustomCarEnvMapPipeline::SetFxSpecTexture(RpMaterial *pMaterial,
                                                RwTexture *customTexture) {
  CustomSpecMapPipeMaterialData *pData = SPECMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return;

  if (customTexture) {
    if (pData->pSpecularTexture) {
      RwTextureDestroy(pData->pSpecularTexture);
      pData->pSpecularTexture = NULL;
    }

    pData->pSpecularTexture = customTexture;
    RwTextureAddRef(customTexture);
  }

  RwTexture *pSpecTexture = pData->pSpecularTexture;
  if (pSpecTexture) {
    RwTextureSetAddressing(pSpecTexture, rwTEXTUREADDRESSWRAP);
    RwTextureSetFilterMode(pSpecTexture, rwFILTERLINEAR);
  }
}

RwTexture *CCustomCarEnvMapPipeline::GetFxSpecTexture(RpMaterial *pMaterial) {
  CustomSpecMapPipeMaterialData *pData = SPECMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return NULL;

  return pData->pSpecularTexture;
}

void CCustomCarEnvMapPipeline::SetFxSpecSpecularity(RpMaterial *pMaterial,
                                                    float specularity) {
  CustomSpecMapPipeMaterialData *pData = SPECMAPPIPEDATAPTR(pMaterial);
  if (pData)
    pData->fSpecularity = specularity;
}

float CCustomCarEnvMapPipeline::GetFxSpecSpecularity(RpMaterial *pMaterial) {
  CustomSpecMapPipeMaterialData *pData = SPECMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->fSpecularity;
}

RwBool CCustomCarEnvMapPipeline::RegisterPlugin() {
  ms_envMapPluginOffset = RpMaterialRegisterPlugin(
      sizeof(CustomEnvMapPipeMaterialData *), rwID_CUSTOMENVMAPMATPLUGIN,
      pluginEnvMatConstructorCB, pluginEnvMatDestructorCB,
      pluginEnvMatCopyConstructorCB);
  if (ms_envMapPluginOffset < 0)
    return FALSE;

  if (RpMaterialRegisterPluginStream(
          rwID_CUSTOMENVMAPMATPLUGIN, pluginEnvMatStreamReadCB,
          pluginEnvMatStreamWriteCB, pluginEnvMatStreamGetSizeCB) < 0) {
    ms_envMapPluginOffset = -1;
    return FALSE;
  }

  SetCustomEnvMapPipeMaterialDataDefaults(&fakeEnvMapPipeMatData);

  ms_envMapAtmPluginOffset = RpAtomicRegisterPlugin(
      sizeof(CustomEnvMapPipeAtomicData *), rwID_CUSTOMENVMAPATMPLUGIN,
      pluginEnvAtmConstructorCB, pluginEnvAtmDestructorCB,
      pluginEnvAtmCopyConstructorCB);
  if (ms_envMapAtmPluginOffset < 0)
    return FALSE;

  ms_specularMapPluginOffset = RpMaterialRegisterPlugin(
      sizeof(CustomSpecMapPipeMaterialData *), rwID_CUSTOMSPECMAPMATPLUGIN,
      pluginSpecMatConstructorCB, pluginSpecMatDestructorCB,
      pluginSpecMatCopyConstructorCB);
  if (ms_specularMapPluginOffset < 0)
    return FALSE;

  if (RpMaterialRegisterPluginStream(
          rwID_CUSTOMSPECMAPMATPLUGIN, pluginSpecMatStreamReadCB,
          pluginSpecMatStreamWriteCB, pluginSpecMatStreamGetSizeCB) < 0) {
    ms_specularMapPluginOffset = -1;
    return FALSE;
  }

  return TRUE;
}

void CCustomCarEnvMapPipeline::SetCustomEnvMapPipeMaterialDataDefaults(
    CustomEnvMapPipeMaterialData *pData) {
  pData->SetfEnvScaleX(1.0f);
  pData->SetfEnvScaleY(1.0f);
  pData->SetfEnvTransSclX(1.0f);
  pData->SetfEnvTransSclY(1.0f);
  pData->SetfShininess(1.0f);
  pData->pEnvTexture = NULL;
  pData->nCurrentRenderFrame = 0;
}

void *CCustomCarEnvMapPipeline::pluginEnvMatConstructorCB(
    void *object, RwInt32 offsetInObject, RwInt32 sizeInObject) {
  CustomEnvMapPipeMaterialData **ppData =
      (CustomEnvMapPipeMaterialData **)((uint8 *)object + offsetInObject);
  *ppData = &fakeEnvMapPipeMatData;
  return object;
}

void *CCustomCarEnvMapPipeline::pluginEnvMatDestructorCB(void *object,
                                                         RwInt32 offsetInObject,
                                                         RwInt32 sizeInObject) {
  CustomEnvMapPipeMaterialData **ppData =
      (CustomEnvMapPipeMaterialData **)((uint8 *)object + offsetInObject);
  CustomEnvMapPipeMaterialData *pData = *ppData;

  if (pData != &fakeEnvMapPipeMatData && pData) {
    m_gEnvMapPipeMatDataPool->Delete(pData);
    *ppData = NULL;
    return object;
  }

  return object;
}

// Android's pointer locals, with an early return on a NULL source and New()'s
// result in a local of its own (colour, 2026-11-13). The local keeps pDstData's
// priority down (22-24 against 42 with New() assigned to pDstData), so pDstData
// is coloured after the parameters and its edi preference keeps them out of edi
// (the original pushes edi only round the memcpy); the early return's dstObject
// reference raises dstObject to offsetInObject's 30, and with the pointer
// locals dstObject's order wins the tie, so it takes ebx and offsetInObject
// ebp.
void *CCustomCarEnvMapPipeline::pluginEnvMatCopyConstructorCB(
    void *dstObject, const void *srcObject, RwInt32 offsetInObject,
    RwInt32 sizeInObject) {
  CustomEnvMapPipeMaterialData **ppSrcData =
      (CustomEnvMapPipeMaterialData **)((uint8 *)srcObject + offsetInObject);
  CustomEnvMapPipeMaterialData **ppDstData =
      (CustomEnvMapPipeMaterialData **)((uint8 *)dstObject + offsetInObject);

  CustomEnvMapPipeMaterialData *pSrcData = *ppSrcData;
  CustomEnvMapPipeMaterialData *pDstData = *ppDstData;

  if (!pSrcData)
    return dstObject;

  if (!pDstData) {
    pDstData = m_gEnvMapPipeMatDataPool->New();
    *ppDstData = pDstData;
    if (!pDstData) {
      *ppDstData = &fakeEnvMapPipeMatData;
      return dstObject;
    }
  }

  // original bug: sizeInObject is the plugin's slot, a pointer, so only the
  // data's first 4 bytes are copied
  memcpy(pDstData, pSrcData, sizeInObject);
  return dstObject;
}

void CopyCustomEnvMapPipeMaterialDataDiskToMem(
    CustomEnvMapPipeMaterialDiskData *pDiskData,
    CustomEnvMapPipeMaterialData *pMemData) {
  pMemData->SetfEnvScaleX(pDiskData->fEnvScaleX);
  pMemData->SetfEnvScaleY(pDiskData->fEnvScaleY);
  pMemData->SetfEnvTransSclX(pDiskData->fEnvTransSclX);
  pMemData->SetfEnvTransSclY(pDiskData->fEnvTransSclY);
  pMemData->SetfShininess(pDiskData->fShininess);
  pMemData->pEnvTexture = pDiskData->pEnvTexture;
  pMemData->nCurrentRenderFrame = 0;
}

void CopyCustomEnvMapPipeMaterialDataMemToDisk(
    CustomEnvMapPipeMaterialData *pMemData,
    CustomEnvMapPipeMaterialDiskData *pDiskData) {
  pDiskData->fEnvScaleX = pMemData->GetfEnvScaleX();
  pDiskData->fEnvScaleY = pMemData->GetfEnvScaleY();
  pDiskData->fEnvTransSclX = pMemData->GetfEnvTransSclX();
  pDiskData->fEnvTransSclY = pMemData->GetfEnvTransSclY();
  pDiskData->fShininess = pMemData->GetfShininess();
  pDiskData->pEnvTexture = pMemData->pEnvTexture;
}

#if defined(_WIN64)
// The material plugin's DFF data is PC's 24 bytes: five floats and a 32-bit
// texture pointer, a value of the writing process that a read never uses as
// one. With 64-bit pointers CustomEnvMapPipeMaterialDiskData is 32 bytes, its
// pointer at offset 24, after the 24 the stream holds. So 64-bit Windows
// (#4835) writes PC's size, with the pointer's low dword where PC's was, and a
// read leaves the pointer NULL, as the Linux port's x86-64 build does (#4668,
// port/linux/renderer/pipes/CustomCarEnvMapPipeline.cpp)
#define ENVMAP_DISK_DATA_SIZE 24
#ifdef __clang__
// VC7's offsetof (modern.py --x64's C++ headers) is a reinterpret_cast, which
// clang doesn't take as a constant: its builtin, which every modern CRT's
// offsetof is (#4835)
#define ENVMAP_OFFSETOF(type, member) __builtin_offsetof(type, member)
#else
#define ENVMAP_OFFSETOF(type, member) offsetof(type, member)
#endif
static_assert(ENVMAP_OFFSETOF(CustomEnvMapPipeMaterialDiskData, pEnvTexture) ==
                  ENVMAP_DISK_DATA_SIZE,
              "the 64-bit layout puts the pointer after PC's 24 bytes");

static void PutPcEnvTexture(CustomEnvMapPipeMaterialDiskData *pDiskData) {
  uint32 texture = (uint32)(uintptr_t)pDiskData->pEnvTexture;
  memcpy((uint8 *)pDiskData + ENVMAP_DISK_DATA_SIZE - sizeof(texture), &texture,
         sizeof(texture));
}
#endif

// Android's text, without its tempDiskData.pEnvTexture = NULL before the read
RwStream *CCustomCarEnvMapPipeline::pluginEnvMatStreamReadCB(
    RwStream *stream, RwInt32 binaryLength, void *object,
    RwInt32 offsetInObject, RwInt32 sizeInObject) {
  CustomEnvMapPipeMaterialDiskData tempDiskData;

#if defined(_WIN64)
  // the ports' (#4835): the 24 bytes end before the pointer (above), so it is
  // Android's NULL, not the rest of the stack
  tempDiskData.pEnvTexture = NULL;
#endif
  RwStreamRead(stream, &tempDiskData, binaryLength);

  CustomEnvMapPipeMaterialData **ppData =
      (CustomEnvMapPipeMaterialData **)((uint8 *)object + offsetInObject);

  CustomEnvMapPipeMaterialData tempData;
  CopyCustomEnvMapPipeMaterialDataDiskToMem(&tempDiskData, &tempData);

  if (IsCustomEnvMapPipeMaterialDataDefault(&tempData)) {
    *ppData = &fakeEnvMapPipeMatData;
  } else {
    CustomEnvMapPipeMaterialData *pData = m_gEnvMapPipeMatDataPool->New();
    *ppData = pData;
    if (pData == NULL) {
      *ppData = &fakeEnvMapPipeMatData;
      return stream;
    }
    *pData = tempData;
  }

  return stream;
}

RwStream *CCustomCarEnvMapPipeline::pluginEnvMatStreamWriteCB(
    RwStream *stream, RwInt32 binaryLength, const void *object,
    RwInt32 offsetInObject, RwInt32 sizeInObject) {
  CustomEnvMapPipeMaterialData **ppData =
      (CustomEnvMapPipeMaterialData **)((uint8 *)object + offsetInObject);
  CustomEnvMapPipeMaterialData *pData = *ppData;
  CustomEnvMapPipeMaterialDiskData diskData;

  CopyCustomEnvMapPipeMaterialDataMemToDisk(pData, &diskData);
#if defined(_WIN64)
  PutPcEnvTexture(&diskData);
#endif
  RwStreamWrite(stream, &diskData, binaryLength);
  return stream;
}

RwInt32 CCustomCarEnvMapPipeline::pluginEnvMatStreamGetSizeCB(
    const void *object, RwInt32 offsetInObject, RwInt32 sizeInObject) {
  if (!object)
    return 0;

#if defined(_WIN64)
  return ENVMAP_DISK_DATA_SIZE; // PC's 24 bytes (above)
#else
  return sizeof(CustomEnvMapPipeMaterialDiskData);
#endif
}

void CCustomCarEnvMapPipeline::SetCustomEnvMapPipeAtomicDataDefaults(
    CustomEnvMapPipeAtomicData *pData) {
  pData->fOffsetU = 0.0f;
  pData->fPrevMapPosY = 0.0f;
  pData->fPrevMapPosX = 0.0f;
}

CustomEnvMapPipeAtomicData *
CCustomCarEnvMapPipeline::AllocEnvMapPipeAtomicData(RpAtomic *pAtomic) {
  CustomEnvMapPipeAtomicData **ppData =
      (CustomEnvMapPipeAtomicData **)((uint8 *)pAtomic +
                                      ms_envMapAtmPluginOffset);
  CustomEnvMapPipeAtomicData *pData = *ppData;

  // libGTASA's rows put New() and the store into *ppData on one line inside a
  // block, then the test (1260-1261); the store going only into *ppData keeps
  // the inlined pData off New()'s eax, which CustomPipeRenderCB's ebx zero
  // needs
  if (pData == NULL) {
    *ppData = m_gEnvMapPipeAtmDataPool->New();
    // The early return and the copy into pData are libGTASA's (#2981). Every
    // return row is the closing brace's (1271:1), which r15c gives only for a
    // function with several returns: with one (`if (*ppData != NULL) { pData =
    // *ppData; ...}` or the copy after the test, then `return pData;`) the row
    // moves to the return's line. pData's location list is R1, then R2 from the
    // store into *ppData, then R1: r15c gives that for this text, and only R1
    // at the entry without the copy
    // (`SetCustomEnvMapPipeAtomicDataDefaults(*ppData); return *ppData;`). The
    // rows can't tell `return NULL;` from `return pData;` there. On PC, 5d96f0
    // needs this exit: the original's `jne; pop esi; ret` in New()'s NULL arm,
    // with the stores at the branch target. Every single-exit form puts the
    // stores in the fall-through with `je` over them to one epilogue (0x3b
    // bytes against 0x40)
    if (*ppData == NULL)
      return NULL;
    pData = *ppData;
    SetCustomEnvMapPipeAtomicDataDefaults(pData);
  }

  return pData;
}

void *CCustomCarEnvMapPipeline::pluginEnvAtmConstructorCB(
    void *object, RwInt32 offsetInObject, RwInt32 sizeInObject) {
  CustomEnvMapPipeAtomicData **ppData =
      (CustomEnvMapPipeAtomicData **)((uint8 *)object + offsetInObject);
  *ppData = NULL;
  return object;
}

void *CCustomCarEnvMapPipeline::pluginEnvAtmDestructorCB(void *object,
                                                         RwInt32 offsetInObject,
                                                         RwInt32 sizeInObject) {
  CustomEnvMapPipeAtomicData **ppData =
      (CustomEnvMapPipeAtomicData **)((uint8 *)object + offsetInObject);
  CustomEnvMapPipeAtomicData *pData = *ppData;

  if (pData) {
    m_gEnvMapPipeAtmDataPool->Delete(pData);
    *ppData = NULL;
  }

  return object;
}

// As pluginEnvMatCopyConstructorCB (colour, 2026-11-13): with New()'s result in
// a local of its own, pDstData (24) is coloured after offsetInObject (26),
// whose pick then scores edi 1 for pDstData's memcpy copy and takes ebx;
// dstObject gets ebp, and edi is left to the memcpy. The same body inside `if
// (pSrcData) { ... }` matches too.
void *CCustomCarEnvMapPipeline::pluginEnvAtmCopyConstructorCB(
    void *dstObject, const void *srcObject, RwInt32 offsetInObject,
    RwInt32 sizeInObject) {
  CustomEnvMapPipeAtomicData **ppSrcData =
      (CustomEnvMapPipeAtomicData **)((uint8 *)srcObject + offsetInObject);
  CustomEnvMapPipeAtomicData **ppDstData =
      (CustomEnvMapPipeAtomicData **)((uint8 *)dstObject + offsetInObject);

  CustomEnvMapPipeAtomicData *pSrcData = *ppSrcData;
  CustomEnvMapPipeAtomicData *pDstData = *ppDstData;

  if (!pSrcData)
    return dstObject;

  if (!pDstData) {
    pDstData = m_gEnvMapPipeAtmDataPool->New();
    *ppDstData = pDstData;
    if (!pDstData)
      return dstObject;
  }

  // original bug: sizeInObject is the plugin's slot, a pointer, so only the
  // data's first 4 bytes are copied
  memcpy(pDstData, pSrcData, sizeInObject);
  return dstObject;
}

void *CCustomCarEnvMapPipeline::pluginSpecMatConstructorCB(void *object,
                                                           int offsetInObject,
                                                           int sizeInObject) {
  CustomSpecMapPipeMaterialData **ppExtData = SPECMAPPIPEDATAPTRPTR(object);
  *ppExtData = NULL;
  return object;
}

void *CCustomCarEnvMapPipeline::pluginSpecMatDestructorCB(void *object,
                                                          int offsetInObject,
                                                          int sizeInObject) {
  CustomSpecMapPipeMaterialData **ppExtData = SPECMAPPIPEDATAPTRPTR(object);
  CustomSpecMapPipeMaterialData *pExtData = *ppExtData;

  if (pExtData) {
    if (pExtData->pSpecularTexture) {
      RwTextureDestroy(pExtData->pSpecularTexture);
      pExtData->pSpecularTexture = NULL;
    }

    m_gSpecMapPipeMatDataPool->Delete(pExtData);
    *ppExtData = NULL;
  }

  return object;
}

void *CCustomCarEnvMapPipeline::pluginSpecMatCopyConstructorCB(
    void *dstObject, const void *srcObject, int offsetInObject,
    int sizeInObject) {
  CustomSpecMapPipeMaterialData *pSrcData = SPECMAPPIPEDATAPTR(srcObject);
  CustomSpecMapPipeMaterialData **ppDstData = SPECMAPPIPEDATAPTRPTR(dstObject);
  CustomSpecMapPipeMaterialData *pDstData = *ppDstData;

  if (pSrcData) {
    if (!pDstData) {
      pDstData = m_gSpecMapPipeMatDataPool->New();
      *ppDstData = pDstData;
      if (!pDstData)
        return dstObject;
    }

    pDstData->fSpecularity = pSrcData->fSpecularity;
    pDstData->pSpecularTexture = pSrcData->pSpecularTexture;
    if (pDstData->pSpecularTexture)
      RwTextureAddRef(pDstData->pSpecularTexture);
  }

  return dstObject;
}

// a return after the texture's block and one after the specularity's: that
// keeps pStream in ebx and the slot in esi, as the original does
RwStream *CCustomCarEnvMapPipeline::pluginSpecMatStreamReadCB(
    RwStream *pStream, RwInt32 len, void *pData, RwInt32 offset, RwInt32 size) {
  CustomSpecMapPipeMaterialData **ppExtData = SPECMAPPIPEDATAPTRPTR(pData);
  CustomSpecMapPipeMaterialData *pExtData;

  CustomSpecMapPipeMaterialDiskData diskData;
  RwStreamRead(pStream, &diskData, len);

  if (diskData.fSpecularity != 0.0f) {
    RwTexture *specTex = RwTextureRead(diskData.cName, NULL);
    if (specTex) {
      pExtData = m_gSpecMapPipeMatDataPool->New();
      *ppExtData = pExtData;
      if (pExtData) {
        pExtData->pSpecularTexture = specTex;
        pExtData->fSpecularity = diskData.fSpecularity;
      }
      return pStream;
    }
    return pStream;
  }

  return pStream;
}

RwStream *CCustomCarEnvMapPipeline::pluginSpecMatStreamWriteCB(
    RwStream *pStream, RwInt32 len, const void *pData, RwInt32 offset,
    RwInt32 size) {
  CustomSpecMapPipeMaterialData *pExtData = SPECMAPPIPEDATAPTR(pData);
  CustomSpecMapPipeMaterialDiskData diskData = {0.0f};

  if (pExtData) {
    diskData.fSpecularity = pExtData->fSpecularity;
    if (pExtData->pSpecularTexture)
      strncpy(diskData.cName, pExtData->pSpecularTexture->name,
              sizeof(diskData.cName));
  }

  RwStreamWrite(pStream, &diskData, len);

  return pStream;
}

RwInt32 CCustomCarEnvMapPipeline::pluginSpecMatStreamGetSizeCB(
    const void *pData, RwInt32 offset, RwInt32 size) {
  if (ms_specularMapPluginOffset != -1)
    return sizeof(CustomSpecMapPipeMaterialDiskData);
  else
    return -1;
}
