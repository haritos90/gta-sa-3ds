#include "D3D9pipe.h"
#include "d3d9device.h"
#include "d3d9vertexshader.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] = "@@@@(#)$Id: "
                            "//RenderWare/RW36Active/rwsdk/world/pipe/p2/d3d9/"
                            "nodeD3D9WorldSectorAllInOne.c#1 $";

/* The D3D9 driver's world sector all-in-one pipeline node (the SDK's
   world/pipe/p2/d3d9/nodeD3D9WorldSectorAllInOne.c, rpworld.lib's
   nodeD3D9WorldSectorAllInOne.obj, which has the game's bytes). Android's
   driver is OpenGL, and its nodeOpenGLWorldSectorAllInOne.cpp has the same
   shape, so the names of functions and globals here are the SDK object's
   symbols, and the bodies come from the asm */

/* A world sector's object type, as the pipelines pass it */
#define D3D9WORLDSECTORTYPE ((RwUInt8) - 1)

/* the most elements of a vertex declaration built here; the shader constants
   kept back when lights and fog are dropped to fit
   _rwD3D9VertexShaderMaxConstants; and the dispatch's "no offset set yet" */
#define ALLINONEMAXDECLARATIONELEMENTS 20 /* real name unknown */
#define ALLINONERESERVEDCONSTANTS 10      /* real name unknown */
#define ALLINONENOOFFSET 0xff             /* real name unknown */

/* Static in the SDK's object; a draft below, so the asm's is linked and it's
 * declared here as an extern */
RwBool D3D9WorldSectorDefaultInstanceCallback(
    void *object, RxD3D9ResEntryHeader *resEntryHeader, RwBool reinstance);

static void D3D9WorldSectorDefaultLightingCallback(void *object);

static RwBool D3D9WorldSectorAllInOneNode(RxPipelineNode *self,
                                          const RxPipelineNodeParam *params) {
  _rxD3D9InstanceNodeData *privateData;
  RpWorldSector *sector;
  RpMeshHeader *meshHeader;
  RwResEntry *resEntry;
  RwUInt32 flags;

  sector = (RpWorldSector *)RxPipelineNodeParamGetData(params);
  privateData = (_rxD3D9InstanceNodeData *)self->privateData;

  /* If there aren't any vertices or meshes there's nothing to render */
  if (sector->numVertices > 0) {
    meshHeader = sector->mesh;
    if (meshHeader->numMeshes > 0) {
      resEntry = sector->repEntry;

      flags = RpWorldGetFlags((const RpWorld *)RWSRCGLOBAL(curWorld));

      if (!(flags & rpWORLDNATIVE)) {
        /* If the meshes have changed we should re-instance */
        if (resEntry) {
          RxD3D9ResEntryHeader *resEntryHeader =
              (RxD3D9ResEntryHeader *)(resEntry + 1);

          if (resEntryHeader->serialNumber != meshHeader->serialNum) {
            /* Destroy resources to force reinstance */
            RwResourcesFreeResEntry(resEntry);
            resEntry = NULL;
          }
        }

        if (resEntry) {
          /* We have a resEntry so use it */
          RwResourcesUseResEntry(resEntry);
        } else {
          /* Create vertex buffers and instance */
          resEntry = _rxD3D9Instance(sector, sector, D3D9WORLDSECTORTYPE,
                                     &sector->repEntry, meshHeader,
                                     privateData->instanceCallback,
                                     (flags & rpWORLDNATIVEINSTANCE) != 0);
          if (!resEntry) {
            return FALSE;
          }
        }
      }

      /* Native instancing only instances: there's nothing to render */
      if (!(flags & rpWORLDNATIVEINSTANCE)) {
        /* Do we need lighting? */
        if (privateData->lightingCallback) {
          privateData->lightingCallback(sector);
        }

        /* Set up world matrix */
        RwD3D9SetTransformWorld(NULL);

        RwD3D9SetRenderState(D3DRS_NORMALIZENORMALS, FALSE);

        /* Render */
        if (privateData->renderCallback) {
          privateData->renderCallback(resEntry, (void *)sector,
                                      D3D9WORLDSECTORTYPE, flags);
        }
      }
    }
  }

  return TRUE;
}

static RwBool D3D9WorldSectorAllInOnePipelineInit(RxPipelineNode *node) {
  _rxD3D9InstanceNodeData *instanceData =
      (_rxD3D9InstanceNodeData *)node->privateData;

  /* Default instance callback */
  instanceData->instanceCallback = D3D9WorldSectorDefaultInstanceCallback;

  /* Default reinstance callback */
  instanceData->reinstanceCallback = NULL;

  /* Default lighting callback */
  instanceData->lightingCallback = D3D9WorldSectorDefaultLightingCallback;

  /* Default render callback */
  instanceData->renderCallback = _rxD3D9DefaultRenderCallback;

  return TRUE;
}

static void D3D9WorldSectorDefaultLightingCallback(void *object) {
  const RpWorldSector *sector = (const RpWorldSector *)object;

  if (RpWorldGetFlags((const RpWorld *)RWSRCGLOBAL(curWorld)) & rpWORLDLIGHT) {
    RwBool lighting;
    const RwLLLink *cur, *end;

    lighting = _rwD3D9LightsGlobalEnable(rpLIGHTLIGHTWORLD);

    /* For all lights in the sector */
    RWSRCGLOBAL(lightFrame)++;

    cur = rwLinkListGetFirstLLLink(&sector->lightsInWorldSector);
    end = rwLinkListGetTerminator(&sector->lightsInWorldSector);
    while (cur != end) {
      RpLightTie *lightTie =
          rwLLLinkGetData(cur, RpLightTie, lightInWorldSector);

      /* NB lightTie may actually be a dummyTie from a enclosing ForAll */
      if (lightTie->light &&
          (rwObjectTestFlags(lightTie->light, rpLIGHTLIGHTWORLD))) {
        lighting |= _rwD3D9LightLocalEnable(lightTie->light);
      }

      /* Next */
      cur = rwLLLinkGetNext(cur);
    }

    _rwD3D9LightsEnable(lighting, (RwUInt32)-1);
  } else {
    _rwD3D9LightsEnable(FALSE, (RwUInt32)-1);
  }
}

/* (rw7, 2026-11-16) The SDK object reads each element's source pointer
   (vertices, normals, texture coordinates) into a local of its own ahead of the
   call, as it does the colours: VC6 then loads it before the call's other
   arguments, which is what put the instance offset in ebp and the sector in
   ebx, and the arguments' scratch registers one turn on. With the pointer
   written inside the call, the tangents' `?:` costs the offset three
   live-through blocks and the pre-light loop's instance pointer is coloured
   first. The positions' and tangents' pointer is one local at function scope,
   set before each of the two calls (the positions' call is in no block of its
   own). */
RwBool D3D9WorldSectorDefaultInstanceCallback(
    void *object, RxD3D9ResEntryHeader *resEntryHeader, RwBool reinstance) {
  const RpWorld *world = (const RpWorld *)RWSRCGLOBAL(curWorld);
  const RpWorldSector *sector = (const RpWorldSector *)object;
  const RwUInt32 flags = RpWorldGetFlags(world);
  const RwUInt32 usageFlags = RpD3D9WorldSectorGetUsageFlags(sector);
  RxD3D9VertexStream *vertexStream;
  RxD3D9InstanceData *instancedData;
  D3DVERTEXELEMENT9 declaration[ALLINONEMAXDECLARATIONELEMENTS];
  RwUInt32 declarationIndex, numMeshes, vbSize, offset;
  RwUInt8 *lockedVertexBuffer;
  const RwV3d *pos;
  RwBool hasNormals, hasPrelit, hasTextures, hasTextures2, hasTangents;

  resEntryHeader->totalNumVertex = sector->numVertices;

  vertexStream = &(resEntryHeader->vertexStream[0]);

  /* Positions */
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

  /* Normals */
  hasNormals = (flags & rpWORLDNORMALS);
  if (hasNormals) {
    declaration[declarationIndex].Stream = 0;
    declaration[declarationIndex].Offset = offset;
    if (_RwD3D9DeviceCaps.DeclTypes & D3DDTCAPS_DEC3N) {
      declaration[declarationIndex].Type = D3DDECLTYPE_DEC3N;
      offset += sizeof(RwUInt32);
      vertexStream->stride += sizeof(RwUInt32);
    } else {
      declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT3;
      offset += sizeof(RwV3d);
      vertexStream->stride += sizeof(RwV3d);
    }
    declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
    declaration[declarationIndex].Usage = D3DDECLUSAGE_NORMAL;
    declaration[declarationIndex].UsageIndex = 0;
    declarationIndex++;
    vertexStream->geometryFlags |= rpGEOMETRYLOCKNORMALS;
  }

  /* Pre-lighting */
  hasPrelit = (flags & rpWORLDPRELIT);
  if (hasPrelit) {
    declaration[declarationIndex].Stream = 0;
    declaration[declarationIndex].Offset = offset;
    declaration[declarationIndex].Type = D3DDECLTYPE_D3DCOLOR;
    declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
    declaration[declarationIndex].Usage = D3DDECLUSAGE_COLOR;
    declaration[declarationIndex].UsageIndex = 0;
    declarationIndex++;
    offset += sizeof(RwRGBA);
    vertexStream->stride += sizeof(RwRGBA);
    vertexStream->geometryFlags |= rpGEOMETRYLOCKPRELIGHT;
  }

  /* Texture coordinates */
  hasTextures = (flags & (rpWORLDTEXTURED | rpWORLDTEXTURED2));
  if (hasTextures) {
    declaration[declarationIndex].Stream = 0;
    declaration[declarationIndex].Offset = offset;
    declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT2;
    declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
    declaration[declarationIndex].Usage = D3DDECLUSAGE_TEXCOORD;
    declaration[declarationIndex].UsageIndex = 0;
    declarationIndex++;
    offset += sizeof(RwTexCoords);
    vertexStream->stride += sizeof(RwTexCoords);
    vertexStream->geometryFlags |= rpGEOMETRYLOCKTEXCOORDS1;
  }

  hasTextures2 = (flags & rpWORLDTEXTURED2);
  if (hasTextures2) {
    declaration[declarationIndex].Stream = 0;
    declaration[declarationIndex].Offset = offset;
    declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT2;
    declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
    declaration[declarationIndex].Usage = D3DDECLUSAGE_TEXCOORD;
    declaration[declarationIndex].UsageIndex = 1;
    declarationIndex++;
    offset += sizeof(RwTexCoords);
    vertexStream->stride += sizeof(RwTexCoords);
    vertexStream->geometryFlags |= rpGEOMETRYLOCKTEXCOORDS2;
  }

  /* Tangents */
  hasTangents = (usageFlags & rpD3D9WORLDSECTORUSAGE_CREATETANGENTS);
  if (hasTangents) {
    declaration[declarationIndex].Stream = 0;
    declaration[declarationIndex].Offset = offset;
    if (_RwD3D9DeviceCaps.DeclTypes & D3DDTCAPS_DEC3N) {
      declaration[declarationIndex].Type = D3DDECLTYPE_DEC3N;
      offset += sizeof(RwUInt32);
      vertexStream->stride += sizeof(RwUInt32);
    } else {
      declaration[declarationIndex].Type = D3DDECLTYPE_FLOAT3;
      offset += sizeof(RwV3d);
      vertexStream->stride += sizeof(RwV3d);
    }
    declaration[declarationIndex].Method = D3DDECLMETHOD_DEFAULT;
    declaration[declarationIndex].Usage = D3DDECLUSAGE_TANGENT;
    declaration[declarationIndex].UsageIndex = 0;
    declarationIndex++;
  }

  declaration[declarationIndex].Stream = 0xff;
  declaration[declarationIndex].Offset = 0;
  declaration[declarationIndex].Type = D3DDECLTYPE_UNUSED;
  declaration[declarationIndex].Method = 0;
  declaration[declarationIndex].Usage = 0;
  declaration[declarationIndex].UsageIndex = 0;

  RwD3D9CreateVertexDeclaration(declaration,
                                &(resEntryHeader->vertexDeclaration));

  /* Create the vertex buffer */
  vbSize = vertexStream->stride * resEntryHeader->totalNumVertex;

  vertexStream->managed = TRUE;

  if (!RwD3D9CreateVertexBuffer(vertexStream->stride, vbSize,
                                &vertexStream->vertexBuffer,
                                &vertexStream->offset)) {
    return FALSE;
  }

  /* Fix the base index */
  resEntryHeader->useOffsets = FALSE;

  numMeshes = resEntryHeader->numMeshes;
  instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
  do {
    instancedData->baseIndex =
        instancedData->minVert + (vertexStream->offset / vertexStream->stride);

    instancedData++;
  } while (--numMeshes);

  IDirect3DVertexBuffer9_Lock(
      (LPDIRECT3DVERTEXBUFFER9)vertexStream->vertexBuffer, vertexStream->offset,
      vbSize, (void **)&lockedVertexBuffer, 0);

  /* Positions */
  pos = sector->vertices;
  offset = _rpD3D9VertexDeclarationInstV3d(
      declaration[0].Type, lockedVertexBuffer, pos,
      resEntryHeader->totalNumVertex, vertexStream->stride);
  declarationIndex = 1;

  /* Normals */
  if (hasNormals) {
    const RpVertexNormal *normals = sector->normals;

    offset += _rpD3D9VertexDeclarationInstV3dComp(
        declaration[1].Type, lockedVertexBuffer + offset, normals,
        resEntryHeader->totalNumVertex, vertexStream->stride);
    declarationIndex = 2;
  }

  /* Pre-lighting */
  if (hasPrelit) {
    const RwRGBA *color = sector->preLitLum;
    const RwUInt32 stride = vertexStream->stride;

    numMeshes = resEntryHeader->numMeshes;
    instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
    do {
      instancedData->vertexAlpha = _rpD3D9VertexDeclarationInstColor(
          lockedVertexBuffer + offset + instancedData->minVert * stride,
          color + instancedData->minVert, instancedData->numVertices, stride);

      instancedData++;
    } while (--numMeshes);

    declarationIndex++;
    offset += sizeof(RwRGBA);
  } else {
    numMeshes = resEntryHeader->numMeshes;
    instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);
    do {
      instancedData->vertexAlpha = FALSE;

      instancedData++;
    } while (--numMeshes);
  }

  /* Texture coordinates */
  if (hasTextures) {
    const RwV2d *texCoords = (const RwV2d *)sector->texCoords[0];

    offset += _rpD3D9VertexDeclarationInstV2d(
        declaration[declarationIndex].Type, lockedVertexBuffer + offset,
        texCoords, resEntryHeader->totalNumVertex, vertexStream->stride);
    declarationIndex++;
  }

  if (hasTextures2) {
    const RwV2d *texCoords = (const RwV2d *)sector->texCoords[1];

    offset += _rpD3D9VertexDeclarationInstV2d(
        declaration[declarationIndex].Type, lockedVertexBuffer + offset,
        texCoords, resEntryHeader->totalNumVertex, vertexStream->stride);
    declarationIndex++;
  }

  /* Tangents */
  if (hasTangents) {
    pos = sector->vertices;

    _rpD3D9VertexDeclarationInstTangent(
        declaration[declarationIndex].Type, lockedVertexBuffer + offset, pos,
        hasTextures2 ? sector->texCoords[1] : sector->texCoords[0],
        resEntryHeader, vertexStream->stride);
  }

  IDirect3DVertexBuffer9_Unlock(
      (LPDIRECT3DVERTEXBUFFER9)vertexStream->vertexBuffer);

  return TRUE;
}

RxNodeDefinition *RxNodeDefinitionGetD3D9WorldSectorAllInOne(void) {
  static RwChar _D3D9ObjWorldSectorAllInOne_csl[] =
      "nodeD3D9WorldSectorAllInOne.csl";

  static RxNodeDefinition nodeD3D9WorldSectorAllInOneCSL = {
      _D3D9ObjWorldSectorAllInOne_csl,      /* Name */
      {                                     /* Nodemethods */
       D3D9WorldSectorAllInOneNode,         /* +-- nodebody */
       NULL,                                /* +-- nodeinit */
       NULL,                                /* +-- nodeterm */
       D3D9WorldSectorAllInOnePipelineInit, /* +-- pipelinenodeinit */
       NULL,                                /* +-- pipelineNodeTerm */
       NULL,                                /* +-- pipelineNodeConfig */
       NULL},                               /* +-- configMsgHandler */
      {                                     /* Io */
       0,                                   /* +-- NumClustersOfInterest */
       NULL,                                /* +-- ClustersOfInterest */
       NULL,                                /* +-- InputRequirements */
       0,                                   /* +-- NumOutputs */
       NULL},                               /* +-- Outputs */
      sizeof(_rxD3D9InstanceNodeData),      /* PipelineNodePrivateDataSize */
      rxNODEDEFCONST,                       /* editable */
      0                                     /* inPipes */
  };

  return &nodeD3D9WorldSectorAllInOneCSL;
}

/* The original compares the surface properties as integers, so they're compared
 * through their bits here */
RwBool
_rxD3D9VertexShaderWorldSectorAllInOneNode(RxPipelineNode *self,
                                           const RxPipelineNodeParam *params) {
  _rxD3D9VertexShaderInstanceNodeData *privateData;
  RpWorldSector *sector;
  RpMeshHeader *meshHeader;
  RwResEntry *resEntry;
  RwUInt32 flags;
  _rpD3D9VertexShaderDescriptor desc;
  _rpD3D9VertexShaderDispatchDescriptor dispatch;
  RwReal lastAmbient = 1.0f;
  RwReal lastDiffuse = 1.0f;
  RwUInt8 lastOffsetMaterialColor = ALLINONENOOFFSET;
  RwUInt8 lastOffsetFogRange = ALLINONENOOFFSET;

  privateData = (_rxD3D9VertexShaderInstanceNodeData *)self->privateData;
  sector = (RpWorldSector *)RxPipelineNodeParamGetData(params);

  /* If there aren't any vertices or meshes there's nothing to render */
  if (sector->numVertices > 0) {
    meshHeader = sector->mesh;
    if (meshHeader->numMeshes > 0) {
      resEntry = sector->repEntry;

      flags = RpWorldGetFlags((const RpWorld *)RWSRCGLOBAL(curWorld));

      if (!(flags & rpWORLDNATIVE)) {
        /* If the meshes have changed we should re-instance */
        if (resEntry) {
          RxD3D9ResEntryHeader *resEntryHeader =
              (RxD3D9ResEntryHeader *)(resEntry + 1);

          if (resEntryHeader->serialNumber != meshHeader->serialNum) {
            /* Destroy resources to force reinstance */
            RwResourcesFreeResEntry(resEntry);
            resEntry = NULL;
          }
        }

        if (resEntry) {
          /* We have a resEntry so use it */
          RwResourcesUseResEntry(resEntry);
        } else {
          /* Create vertex buffers and instance */
          resEntry = _rxD3D9Instance(sector, sector, D3D9WORLDSECTORTYPE,
                                     &sector->repEntry, meshHeader,
                                     privateData->instanceCallback,
                                     (flags & rpWORLDNATIVEINSTANCE) != 0);
          if (!resEntry) {
            return FALSE;
          }
        }
      }

      /* Native instancing only instances: there's nothing to render */
      if (!(flags & rpWORLDNATIVEINSTANCE)) {
        RxD3D9ResEntryHeader *resEntryHeader;
        RxD3D9InstanceData *instancedData;
        RwV4d *shaderConstantPtr;
        RwUInt32 numMeshes;
        RwUInt32 lastMaterialColor;

        privateData->beginCallback(sector, D3D9WORLDSECTORTYPE, &desc);

        RwD3D9SetRenderState(D3DRS_CLIPPING, TRUE);

        _rwD3D9VSSetActiveWorldMatrix(NULL);

        _rwD3D9VSGetComposedTransformMatrix(_rxD3D9VertexShaderConstants);

        shaderConstantPtr = privateData->lightingCallback(
            sector, D3D9WORLDSECTORTYPE,
            _rxD3D9VertexShaderConstants + RWD3D9VSCONST_AMBIENT_OFFSET, &desc);

        /* Too many constants: drop lights, then the fog, until they fit */
        while (_rpD3D9GetNumConstantsUsed(&desc) >
               _rwD3D9VertexShaderMaxConstants - ALLINONERESERVEDCONSTANTS) {
          if (desc.numSpotLights) {
            desc.numSpotLights--;
          } else if (desc.numPointLights) {
            desc.numPointLights--;
          } else if (desc.numDirectionalLights) {
            desc.numDirectionalLights--;
          } else if (desc.fogMode) {
            desc.fogMode = rwD3D9VERTEXSHADERFOG_NONE;
          } else {
            break;
          }
        }

        RwD3D9SetVertexShaderConstant(
            0, _rxD3D9VertexShaderConstants,
            (RwUInt32)(shaderConstantPtr - _rxD3D9VertexShaderConstants));

        resEntryHeader = (RxD3D9ResEntryHeader *)(resEntry + 1);

        /* Set the index buffer */
        if (resEntryHeader->indexBuffer != NULL) {
          RwD3D9SetIndices(resEntryHeader->indexBuffer);
        }

        /* Set the streams */
        _rwD3D9SetStreams(resEntryHeader->vertexStream,
                          resEntryHeader->useOffsets);

        /* Vertex Declaration */
        RwD3D9SetVertexDeclaration(resEntryHeader->vertexDeclaration);

        /* Get the instanced data */
        instancedData = (RxD3D9InstanceData *)(resEntryHeader + 1);

        lastMaterialColor =
            *((const RwUInt32 *)&instancedData->material->color);

        numMeshes = resEntryHeader->numMeshes;
        while (numMeshes--) {
          const RpMaterial *material = instancedData->material;
          const RwRGBA *color = &material->color;

          if (color->alpha != 0xff || instancedData->vertexAlpha) {
            _rwD3D9RenderStateVertexAlphaEnable(TRUE);
          } else {
            _rwD3D9RenderStateVertexAlphaEnable(FALSE);
          }

          instancedData->vertexShader = privateData->getMaterialShaderCallback(
              material, &desc, &dispatch);

          if (*(const RwUInt32 *)&lastAmbient !=
                  *(const RwUInt32 *)&material->surfaceProps.ambient ||
              *(const RwUInt32 *)&lastDiffuse !=
                  *(const RwUInt32 *)&material->surfaceProps.diffuse) {
            _rpD3D9VertexShaderUpdateLightsColors(
                _rxD3D9VertexShaderConstants + RWD3D9VSCONST_AMBIENT_OFFSET,
                &desc, material->surfaceProps.ambient / lastAmbient,
                material->surfaceProps.diffuse / lastDiffuse);

            lastAmbient = material->surfaceProps.ambient;
            lastDiffuse = material->surfaceProps.diffuse;
          }

          if (lastOffsetMaterialColor != dispatch.offsetMaterialColor ||
              lastMaterialColor != *((const RwUInt32 *)color)) {
            lastOffsetMaterialColor = dispatch.offsetMaterialColor;
            lastMaterialColor = *((const RwUInt32 *)color);

            _rpD3D9VertexShaderUpdateMaterialColor(color, &dispatch);
          }

          if (lastOffsetFogRange != dispatch.offsetFogRange) {
            lastOffsetFogRange = dispatch.offsetFogRange;

            _rpD3D9VertexShaderUpdateFogData(&desc, &dispatch);
          }

          privateData->meshRenderCallback(resEntryHeader, instancedData, &desc,
                                          &dispatch);

          instancedData->vertexShader = NULL;

          instancedData++;
        }

        privateData->endCallback(sector, D3D9WORLDSECTORTYPE, &desc);
      }
    }
  }

  return TRUE;
}
