#include "CustomBuildingPipeline.h"
#include "../../../RenderWare/plugin/matfx/effectPipes.h"
#include "../../RwStuff/PipelinePlugin.h"
#include "../BuildingLightingPS2.h"
#include "../VehicleShinePS2.h"
#include "CustomCarEnvMapPipeline.h"
#include "CustomPipelinesCommon.h"
#include <string.h>

// Direct3D 9's d3d9.h (the Windows SDK's), as CustomBuildingDNPipeline.cpp
// reads it; the original's file has none of its IIDs (no <initguid.h>)
#include <d3d9.h>

// RenderWare's D3D9 driver; not in the SDK's headers
#include "../../../RenderWare/driver/d3d9/d3d9rendst.h"

// The numbers left bare in this file (#4452) are Android's literals too: the
// vertex declaration's 5 elements (four and D3DDECL_END), the environment map's
// 4 x 4 matrix and its diagonal, the specular level's byte (255) and the
// texture factor's full alpha (0xFF000000).

RxPipeline *CCustomBuildingPipeline::ObjPipeline;

// 0x5D7360 and 0x5D7370, filed under CustomBuildingDNPipeline.cpp's chunk: cl
// emits a function that calls one defined further down after it, so CreatePipe,
// CustomPipeMaterialSetup and CustomPipeAtomicSetup come out last and these two
// first, right before DestroyPipe
CCustomBuildingPipeline::CCustomBuildingPipeline() {}

CCustomBuildingPipeline::~CCustomBuildingPipeline() {}

RwBool CCustomBuildingPipeline::CreatePipe() {
  ObjPipeline = CreateCustomObjPipe();
  if (!ObjPipeline)
    return FALSE;

  return TRUE;
}

void CCustomBuildingPipeline::DestroyPipe() {
  D3D9DestroyBuildingPS2();

  if (ObjPipeline) {
    RxPipelineDestroy(ObjPipeline);
    ObjPipeline = NULL;
  }
}

RpMaterial *
CCustomBuildingPipeline::CustomPipeMaterialSetup(RpMaterial *pMaterial,
                                                 void *__unused__) {
  CBMATFX_SET_PASS_CFG(pMaterial, 0);

  const RpMatFXMaterialFlags effects = RpMatFXMaterialGetEffects(pMaterial);
  if (effects == rpMATFXEFFECTENVMAP)
    SetFxEnvTexture(pMaterial, NULL);

  uint32 passMask = 0;

  if (GetFxEnvShininess(pMaterial) != 0.0f && GetFxEnvTexture(pMaterial))
    passMask |= CBMATFX_ENVMAP_PASS_BIT;

  uint32 matPassMask = CBMATFX_GET_PASS_CFG(pMaterial);
  matPassMask &= ~CBMATFX_PASS_BITS;
  matPassMask |= passMask;
  CBMATFX_SET_PASS_CFG(pMaterial, matPassMask);

  return pMaterial;
}

RpAtomic *CCustomBuildingPipeline::CustomPipeAtomicSetup(RpAtomic *pAtomic) {
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);

  RpGeometryForAllMaterials(pGeometry, CustomPipeMaterialSetup, NULL);
  pAtomic->pipeline = ObjPipeline;
  SetPipelineID(pAtomic, CUSTOM_BUILDING_PIPE_ID);

  return pAtomic;
}

// 0x5D73A0: PC's D3D9 instancing of a building's vertices (positions, texture
// coordinates, normals and prelit colours in one stream). Not in Android's
// source, which has OpenGL's, so its name is invented. Nothing refers to it:
// CreateCustomObjPipe keeps the all-in-one node's own instance callback
// real name unknown: named from what it is: a D3D9 instance callback (not in
// Android, which has OpenGL's); nothing refers to it (was sub_5D73A0)
RwBool CustomBuildingPipeInstanceD3D9CB(void *object,
                                        RxD3D9ResEntryHeader *resEntryHeader,
                                        RwBool reinstance) {
  RpAtomic *atomic = (RpAtomic *)object;
  RpGeometry *geometry = RpAtomicGetGeometry(atomic);
  RwUInt32 geometryFlags = RpGeometryGetFlags(geometry);
  RpMorphTarget *morphTarget = &geometry->morphTarget[0];
  bool textured =
      (geometryFlags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2)) != 0;
  bool normals = (geometryFlags & rpGEOMETRYNORMALS) != 0;
  bool prelit = (geometryFlags & rpGEOMETRYPRELIT) != 0;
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

    if (prelit) {
      declaration[declarationIndex].Stream = 0;
      declaration[declarationIndex].Offset = (RwUInt16)offset;
      declaration[declarationIndex].Type = D3DDECLTYPE_D3DCOLOR;
      declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
      declaration[declarationIndex].Usage = D3DDECLUSAGE_COLOR;
      declaration[declarationIndex].UsageIndex = 0;
      declarationIndex++;
      // twelve bytes for a four-byte colour, as the original has it
      vertexStream->stride += sizeof(RwV3d);
      vertexStream->geometryFlags |= rpGEOMETRYLOCKPRELIGHT;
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

  if (prelit && (lockFlags & rpGEOMETRYLOCKPRELIGHT)) {
    const RwRGBA *color;
    RwUInt32 stride;
    RwInt32 numMeshes;
    RxD3D9InstanceData *instancedData;

    i = 0;
    while (declaration[i].Usage != D3DDECLUSAGE_COLOR ||
           declaration[i].UsageIndex != 0)
      i++;

    color = geometry->preLitLum;
    stride = resEntryHeader->vertexStream[0].stride;
    numMeshes = resEntryHeader->numMeshes;
    instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
    do {
      instancedData->vertexAlpha = _rpD3D9VertexDeclarationInstColor(
          lockedVertexBuffer + declaration[i].Offset +
              instancedData->minVert * stride,
          color + instancedData->minVert, instancedData->numVertices, stride);
      instancedData++;
    } while (--numMeshes);
  }

  if (lockedVertexBuffer != NULL) {
    vertexBuffer = (IDirect3DVertexBuffer9 *)vertexStream->vertexBuffer;
    vertexBuffer->Unlock();
  }

  return TRUE;
}

// 0x5D77A0: the all-in-one node's reinstance callback. Not in Android's source,
// so its name is invented real name unknown: named from what it is: the
// all-in-one node's reinstance callback (was sub_5d77a0)
static RwBool
CustomPipeReinstanceCB(void *object, RwResEntry *resEntry,
                       RxD3D9AllInOneInstanceCallBack instanceCallback) {
  if (instanceCallback &&
      !instanceCallback(object, (RxD3D9ResEntryHeader *)(resEntry + 1), TRUE))
    return FALSE;

  return TRUE;
}

// PS2 Visuals (#5791): a building mesh with the PS2's colour
// (BuildingLightingPS2.h), through a vertex shader: D3D9's fixed function
// can't keep the prelit colour under 230 nor add the ambient after the
// material colour. The pixels are fixed function: the texture times the
// vertex colour, doubled (D3DTOP_MODULATE2X: the PS2's colour goes to 2,
// halved in the shader for D3D9's colour, which stops at 1), or the colour
// alone untextured.

/* fxc 10.1 (the Windows 10 SDK's) /T vs_2_0 /O3, /DTEXTURED=1 and
   /DTEXTURED=0, of:
   float4x4 transform : register(c0);
   float4 ambient : register(c4);
   float4 matColour : register(c5);
   float4 params : register(c6);
   float4 uvU : register(c7);
   float4 uvV : register(c8);
   float4 fog : register(c9);
   struct Out {
     float4 position : POSITION;
     float4 colour : COLOR0;
   #if TEXTURED
     float2 st : TEXCOORD0;
   #endif
     float fog : FOG;
   };
   #if TEXTURED
   Out main(float4 position : POSITION, float2 uv : TEXCOORD0, float4 prelit :
   COLOR0) { #else Out main(float4 position : POSITION, float4 prelit : COLOR0)
   { #endif Out o; o.position = mul(position, transform); float3 c =
   min(prelit.rgb, params.y) * matColour.rgb + ambient.rgb; o.colour =
   float4(min(c, params.x) * params.z, prelit.a * matColour.a); #if TEXTURED
     float3 t = float3(uv, 1.0);
     o.st = float2(dot(t, uvU.xyz), dot(t, uvV.xyz));
   #endif
     o.fog = saturate((fog.x - o.position.w) * fog.y);
     return o;
   }
   c0-c3 the world, view and projection matrix's columns, c4 the ambient term
   (BuildingPS2Mesh's), c5 the material's colour, c6 x the colour's largest
   value, y the prelit colour's (230/255), z 0.5 textured (MODULATE2X) and 1
   not, c7 and c8 the texture coordinates' rows (the UV transform's right,
   up and pos, x then y), c9 the fog's end and 1 / (end - start), for D3D9's
   vertex fog (table fog takes the depth itself) */
static const RwUInt32 BuildingTexturedVertexShaderCode[] = {
    0xfffe0200, 0x004bfffe, 0x42415443, 0x0000001c, 0x000000ff, 0xfffe0200,
    0x00000007, 0x0000001c, 0x00008100, 0x000000f8, 0x000000a8, 0x00040002,
    0x00120001, 0x000000b0, 0x00000000, 0x000000c0, 0x00090002, 0x00260001,
    0x000000b0, 0x00000000, 0x000000c4, 0x00050002, 0x00160001, 0x000000b0,
    0x00000000, 0x000000ce, 0x00060002, 0x001a0001, 0x000000b0, 0x00000000,
    0x000000d5, 0x00000002, 0x00020004, 0x000000e0, 0x00000000, 0x000000f0,
    0x00070002, 0x001e0001, 0x000000b0, 0x00000000, 0x000000f4, 0x00080002,
    0x00220001, 0x000000b0, 0x00000000, 0x69626d61, 0x00746e65, 0x00030001,
    0x00040001, 0x00000001, 0x00000000, 0x00676f66, 0x4374616d, 0x756f6c6f,
    0x61700072, 0x736d6172, 0x61727400, 0x6f66736e, 0xab006d72, 0x00030003,
    0x00040004, 0x00000001, 0x00000000, 0x00557675, 0x00567675, 0x325f7376,
    0x4d00305f, 0x6f726369, 0x74666f73, 0x29522820, 0x534c4820, 0x6853204c,
    0x72656461, 0x6d6f4320, 0x656c6970, 0x30312072, 0xab00312e, 0x05000051,
    0xa00f000a, 0x3f800000, 0x00000000, 0x00000000, 0x00000000, 0x0200001f,
    0x80000000, 0x900f0000, 0x0200001f, 0x80000005, 0x900f0001, 0x0200001f,
    0x8000000a, 0x900f0002, 0x03000009, 0xc0010000, 0x90e40000, 0xa0e40000,
    0x03000009, 0xc0020000, 0x90e40000, 0xa0e40001, 0x03000009, 0xc0040000,
    0x90e40000, 0xa0e40002, 0x0300000a, 0x80070000, 0x90e40002, 0xa0550006,
    0x02000001, 0x80070001, 0xa0e40005, 0x04000004, 0x80070000, 0x80e40000,
    0x80e40001, 0xa0e40004, 0x0300000a, 0x80070000, 0x80e40000, 0xa0000006,
    0x03000005, 0xd0070000, 0x80e40000, 0xa0aa0006, 0x03000005, 0xd0080000,
    0x90ff0002, 0xa0ff0005, 0x04000004, 0x80070000, 0x90c40001, 0xa0d0000a,
    0xa0c5000a, 0x03000008, 0xe0010000, 0x80e40000, 0xa0e40007, 0x03000008,
    0xe0020000, 0x80e40000, 0xa0e40008, 0x03000009, 0x80010000, 0x90e40000,
    0xa0e40003, 0x03000002, 0x80020000, 0x81000000, 0xa0000009, 0x02000001,
    0xc0080000, 0x80000000, 0x03000005, 0x80010000, 0x80550000, 0xa0550009,
    0x0300000b, 0x80010000, 0x80000000, 0xa055000a, 0x0300000a, 0xc00f0001,
    0x80000000, 0xa000000a, 0x0000ffff,
};

static const RwUInt32 BuildingUntexturedVertexShaderCode[] = {
    0xfffe0200, 0x003ffffe, 0x42415443, 0x0000001c, 0x000000cf, 0xfffe0200,
    0x00000005, 0x0000001c, 0x00008100, 0x000000c8, 0x00000080, 0x00040002,
    0x00120001, 0x00000088, 0x00000000, 0x00000098, 0x00090002, 0x00260001,
    0x00000088, 0x00000000, 0x0000009c, 0x00050002, 0x00160001, 0x00000088,
    0x00000000, 0x000000a6, 0x00060002, 0x001a0001, 0x00000088, 0x00000000,
    0x000000ad, 0x00000002, 0x00020004, 0x000000b8, 0x00000000, 0x69626d61,
    0x00746e65, 0x00030001, 0x00040001, 0x00000001, 0x00000000, 0x00676f66,
    0x4374616d, 0x756f6c6f, 0x61700072, 0x736d6172, 0x61727400, 0x6f66736e,
    0xab006d72, 0x00030003, 0x00040004, 0x00000001, 0x00000000, 0x325f7376,
    0x4d00305f, 0x6f726369, 0x74666f73, 0x29522820, 0x534c4820, 0x6853204c,
    0x72656461, 0x6d6f4320, 0x656c6970, 0x30312072, 0xab00312e, 0x05000051,
    0xa00f0007, 0x00000000, 0x3f800000, 0x00000000, 0x00000000, 0x0200001f,
    0x80000000, 0x900f0000, 0x0200001f, 0x8000000a, 0x900f0001, 0x03000009,
    0xc0010000, 0x90e40000, 0xa0e40000, 0x03000009, 0xc0020000, 0x90e40000,
    0xa0e40001, 0x03000009, 0xc0040000, 0x90e40000, 0xa0e40002, 0x0300000a,
    0x80070000, 0x90e40001, 0xa0550006, 0x02000001, 0x80070001, 0xa0e40005,
    0x04000004, 0x80070000, 0x80e40000, 0x80e40001, 0xa0e40004, 0x0300000a,
    0x80070000, 0x80e40000, 0xa0000006, 0x03000005, 0xd0070000, 0x80e40000,
    0xa0aa0006, 0x03000005, 0xd0080000, 0x90ff0001, 0xa0ff0005, 0x03000009,
    0x80010000, 0x90e40000, 0xa0e40003, 0x03000002, 0x80020000, 0x81000000,
    0xa0000009, 0x02000001, 0xc0080000, 0x80000000, 0x03000005, 0x80010000,
    0x80550000, 0xa0550009, 0x0300000b, 0x80010000, 0x80000000, 0xa0000007,
    0x0300000a, 0xc00f0001, 0x80000000, 0xa0550007, 0x0000ffff,
};

static void *BuildingVertexShaders[2];             /* untextured, textured */
static RwBool BuildingVertexShadersFailed = FALSE; /* no vs_2_0 */

void D3D9DestroyBuildingPS2() {
  for (RwInt32 i = 0; i < 2; i++) {
    if (BuildingVertexShaders[i])
      RwD3D9DeleteVertexShader(BuildingVertexShaders[i]);
    BuildingVertexShaders[i] = NULL;
  }
  BuildingVertexShadersFailed = FALSE;
}

RwBool D3D9RenderBuildingPS2(RxD3D9ResEntryHeader *resEntryHeader,
                             RxD3D9InstanceData *instancedData,
                             RpAtomic *atomic, RwUInt32 flags) {
  if (!CBuildingLightingPS2::IsOn() || !(flags & rxGEOMETRY_PRELIT))
    return FALSE;

  if (!BuildingVertexShaders[0] && !BuildingVertexShadersFailed) {
    if (!RwD3D9CreateVertexShader(BuildingUntexturedVertexShaderCode,
                                  &BuildingVertexShaders[0]) ||
        !RwD3D9CreateVertexShader(BuildingTexturedVertexShaderCode,
                                  &BuildingVertexShaders[1])) {
      D3D9DestroyBuildingPS2();
      BuildingVertexShadersFailed = TRUE;
    }
  }
  if (BuildingVertexShadersFailed)
    return FALSE;

  RpMaterial *material = instancedData->material;
  RwTexture *texture = (flags & (rxGEOMETRY_TEXTURED | rxGEOMETRY_TEXTURED2))
                           ? material->texture
                           : NULL;
  BuildingPS2Mesh mesh;
  CBuildingLightingPS2::GetMesh(material, texture != NULL, &mesh);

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
  float constants[10][4];
  memset(constants, 0, sizeof(constants));
  for (RwInt32 c = 0; c < 4; c++) {
    for (RwInt32 r = 0; r < 4; r++)
      constants[c][r] = transform.m[r][c];
  }
  for (RwInt32 i = 0; i < 3; i++)
    constants[4][i] = mesh.ambient[i];
  for (RwInt32 i = 0; i < 4; i++)
    constants[5][i] = mesh.matColour[i];
  constants[6][0] = mesh.limit;
  constants[6][1] = BUILDING_PS2_PRELIT_LIMIT;
  constants[6][2] = texture ? 0.5f : 1.0f;
  if (mesh.uvTransform) {
    constants[7][0] = mesh.uvTransform->right.x;
    constants[7][1] = mesh.uvTransform->up.x;
    constants[7][2] = mesh.uvTransform->pos.x;
    constants[8][0] = mesh.uvTransform->right.y;
    constants[8][1] = mesh.uvTransform->up.y;
    constants[8][2] = mesh.uvTransform->pos.y;
  } else {
    constants[7][0] = 1.0f;
    constants[8][1] = 1.0f;
  }
  RwUInt32 fogStart, fogEnd;
  RwD3D9GetRenderState(D3DRS_FOGSTART, &fogStart);
  RwD3D9GetRenderState(D3DRS_FOGEND, &fogEnd);
  float start, end;
  memcpy(&start, &fogStart, sizeof(start));
  memcpy(&end, &fogEnd, sizeof(end));
  constants[9][0] = end;
  constants[9][1] = end > start ? 1.0f / (end - start) : 0.0f;

  _rwD3D9RenderStateVertexAlphaEnable(mesh.vertexAlpha);
  if (texture) {
    RwD3D9SetTexture(texture, 0);
    RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
  } else {
    RwD3D9SetTexture(NULL, 0);
    RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
  }
  RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  _rwD3D9SetPixelShader(NULL);
  _rwD3D9SetVertexShader(BuildingVertexShaders[texture ? 1 : 0]);
  RwD3D9SetVertexShaderConstant(0, constants, 10);

  if (resEntryHeader->indexBuffer != NULL)
    _rwD3D9DrawIndexedPrimitive(
        resEntryHeader->primType, instancedData->baseIndex, 0,
        instancedData->numVertices, instancedData->startIndex,
        instancedData->numPrimitives);
  else
    _rwD3D9DrawPrimitive(resEntryHeader->primType, instancedData->baseIndex,
                         instancedData->numPrimitives);

  _rwD3D9SetVertexShader(NULL);
  RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);

  // the environment map's pass after it, as the PS2's VU1 program draws it
  VehicleShinePS2Pass pass;
  if (CBuildingLightingPS2::GetEnvPass(
          atomic, material,
          (RpGeometryGetFlags(RpAtomicGetGeometry(atomic)) & rpGEOMETRYNORMALS)
              ? TRUE
              : FALSE,
          &pass))
    D3D9DrawShinePassesPS2(resEntryHeader, instancedData, &pass, 1);
  return TRUE;
}

// PC's D3D9 render callback: Android's is OpenGL's, so only the name and
// signature carry over and the body is the asm's
void CCustomBuildingPipeline::CustomPipeRenderCB(RwResEntry *repEntry,
                                                 void *object, RwUInt8 type,
                                                 RwUInt32 flags) {
  RxD3D9ResEntryHeader *resEntryHeader;
  RxD3D9InstanceData *instancedData;
  RwInt32 numMeshes;
  RwBool noLighting;
  RwUInt32 lighting = FALSE;

  // The SDK's own render callbacks start with this copy
  // (nodeD3D9AtomicAllInOne.c), and the original's frame shows it
  // (#687): passing object straight on gives C2 the same frame list and
  // lifetimes (frame log) but leaves object's argument slot to itself, so the
  // mesh loop's temporaries need a slot of their own (sub esp, 8 for push ecx)
  RpAtomic *atomic = (RpAtomic *)object;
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
    RpMaterial *material = instancedData->material;
    CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(material);
    // Android's pass mask and bool (#687, as CustomBuildingDNPipeline.cpp's
    // #800): the bool's test of bit 0 is cl's byte load and `and bl, 1`
    const uint32 matPassMask = CBMATFX_GET_PASS_CFG(material);
    const bool envMap = matPassMask & CBMATFX_ENVMAP_PASS_BIT;

    RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);

    if (envMap) {
      // 0xC02C70: a texture transform for the environment map's stage, which
      // nothing else reads. A function static, as the car pipeline's matrices
      // and the DN pipeline's envMatrixDN are, but here only by their analogy:
      // libGTASA's MBR pipeline and Android's text have no such matrix, and a
      // file-scope definition ahead of ObjPipeline gives the same layout (cl
      // 8-aligns the 64-byte array in the file's .bss, c02c70) real name
      // unknown: named from its use in
      // CCustomBuildingPipeline::CustomPipeRenderCB, after the car pipeline's
      // matrix (was unk_c02c70)
      static RwReal envMatrixBuilding[4][4];

      RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,
                       (void *)rwTEXTUREADDRESSWRAP);

      envMatrixBuilding[0][0] = pData->GetfEnvScaleX();
      envMatrixBuilding[1][1] = pData->GetfEnvScaleY();
      envMatrixBuilding[2][2] = envMatrixBuilding[3][3] = 1.0f;

      RwD3D9SetTexture(pData->pEnvTexture, 1);

      // a literal (through the #define): the exe's one 254.0f is
      // __real@437e0000 (86be90), which CustomCarEnvMapPipeline.cpp's and
      // CustomRoadsignMgr.cpp's literals read too, so it isn't a constant of
      // this file (was the invented SHININESS_SCALE)
      int32 shininess = pData->GetfShininess() * ENVMAP_SHININESS_SCALE;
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
                                 D3DTTFF_DISABLE);
      RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
    }

    if (instancedData->vertexAlpha ||
        instancedData->material->color.alpha != 0xFF)
      _rwD3D9RenderStateVertexAlphaEnable(TRUE);
    else
      _rwD3D9RenderStateVertexAlphaEnable(FALSE);

    // PS2 Visuals (#5791): the PS2's colour, UV transform and environment
    // map pass, in place of PC's draw and env map stage
    if (!noLighting &&
        D3D9RenderBuildingPS2(resEntryHeader, instancedData, atomic, flags)) {
      instancedData++;
      continue;
    }

    if (!noLighting) {
      if (lighting)
        RwD3D9SetSurfaceProperties(&instancedData->material->surfaceProps,
                                   &instancedData->material->color, flags);

      D3D9RenderPreLit(resEntryHeader, instancedData, flags,
                       instancedData->material->texture);
    } else {
      D3D9RenderNotLit(resEntryHeader, instancedData);
    }

    instancedData++;
  }

  RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
  RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
}

RxPipeline *CCustomBuildingPipeline::CreateCustomObjPipe() {
  RxPipeline *pipe = RxPipelineCreate();
  RxNodeDefinition *nodedef = RxNodeDefinitionGetD3D9AtomicAllInOne();

  if (pipe) {
    RxLockedPipe *lpipe = RxPipelineLock(pipe);
    if (lpipe && RxLockedPipeAddFragment(lpipe, NULL, nodedef, NULL) &&
        RxLockedPipeUnlock(lpipe)) {
      RxPipelineNode *allinone =
          RxPipelineFindNodeByName(pipe, nodedef->name, NULL, NULL);

      RxD3D9AllInOneSetInstanceCallBack(
          allinone, RxD3D9AllInOneGetInstanceCallBack(allinone));
      RxD3D9AllInOneSetReinstanceCallBack(allinone, CustomPipeReinstanceCB);
      RxD3D9AllInOneSetRenderCallBack(allinone, CustomPipeRenderCB);

      pipe->pluginId = CUSTOM_BUILDING_PIPE_ID;
      pipe->pluginData = CUSTOM_BUILDING_PIPE_ID;

      return pipe;
    }

    RxPipelineDestroy(pipe);
  }

  return NULL;
}

// the material's MatFX environment map texture (its second pass's). cl gives
// the out-of-line copy (0x5D7B40) its argument in eax
static RwTexture *GetFXMatEnvTexture(RpMaterial *pMaterial) {
  if (!pMaterial)
    return NULL;

  rpMatFXMaterialData *pMaterialData = *MATFXMATERIALGETDATA(pMaterial);

  RwTexture *envTexture = pMaterialData->data[rpSECONDPASS].data.envMap.texture;
  return envTexture;
}

void CCustomBuildingPipeline::SetFxEnvTexture(RpMaterial *pMaterial,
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

RwTexture *CCustomBuildingPipeline::GetFxEnvTexture(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return NULL;

  return pData->pEnvTexture;
}

void CCustomBuildingPipeline::SetFxEnvScale(RpMaterial *pMaterial,
                                            float envScaleX, float envScaleY) {
  CustomEnvMapPipeMaterialData *pData =
      CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
          ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (!pData)
    return;

  pData->SetfEnvScaleX(envScaleX);
  pData->SetfEnvScaleY(envScaleY);
}

float CCustomBuildingPipeline::GetFxEnvScaleX(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvScaleX();
}

float CCustomBuildingPipeline::GetFxEnvScaleY(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvScaleY();
}

void CCustomBuildingPipeline::SetFxEnvTransScl(RpMaterial *pMaterial,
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

float CCustomBuildingPipeline::GetFxEnvTransSclX(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvTransSclX();
}

float CCustomBuildingPipeline::GetFxEnvTransSclY(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfEnvTransSclY();
}

void CCustomBuildingPipeline::SetFxEnvShininess(RpMaterial *pMaterial,
                                                float envShininess) {
  CustomEnvMapPipeMaterialData *pData =
      CCustomCarEnvMapPipeline::DuplicateCustomEnvMapPipeMaterialData(
          ENVMAPPIPEDATAPTRPTR(pMaterial));
  if (pData)
    pData->SetfShininess(envShininess);
}

float CCustomBuildingPipeline::GetFxEnvShininess(RpMaterial *pMaterial) {
  CustomEnvMapPipeMaterialData *pData = ENVMAPPIPEDATAPTR(pMaterial);
  if (!pData)
    return 0.0f;

  return pData->GetfShininess();
}
