#include "skygeomread.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* #5949: the PS2's native geometry in every renderer (skygeomread.h). */

/* The game's PS2 material pipelines (gtasa-ps2-matching's Game/Pipes), by the
   ID their materials' rights name */
#define SKYPIPE_BUILDING 0x53F20081         /* BuildingPipelines_overlay.cpp */
#define SKYPIPE_BUILDINGDN 0x53F20083       /* its day/night one */
#define SKYPIPE_BUILDINGENVMAP 0x53F2008D   /* BuildingEnvMapPipelinePS2.cpp */
#define SKYPIPE_BUILDINGDNENVMAP 0x53F2008F /* its day/night one */
#define SKYPIPE_BUILDINGUVA 0x53F20091      /* BuildingUVAPipelinePS2.cpp */
#define SKYPIPE_BUILDINGDNUVA 0x53F20093    /* its day/night one */
#define SKYPIPE_VEHICLE 0x53F20085          /* VehiclePipelinePS2_overlay.cpp */
#define SKYPIPE_VEHICLEENVMAP 0x53F20087    /* its env map one */
#define SKYPIPE_VEHICLESPECULAR 0x53F2008B  /* and specular one */
#define SKYPIPE_CARFXSKINNED 0x53F20089     /* CarFXRenderer.cpp (the peds) */

/* The fixed point of a cluster: the buildings' positions (PS2BuildingBridge.h's
   BuildingFixedPosition), the cars' and the peds' (CarFXRenderer.cpp's
   CarFxFixedPosition, checked against PC's same models), the texture
   coordinates (x 4096 in every instance callback) and the normals (x 127) */
#define SKYBUILDINGPOSITIONSCALE (1.0f / 128.0f) /* real name unknown */
#define SKYCARPOSITIONSCALE (1.0f / 1024.0f)     /* real name unknown */
#define SKYTEXCOORDSCALE (1.0f / 4096.0f)        /* real name unknown */
#define SKYNORMALSCALE (1.0f / 127.0f)           /* real name unknown */

/* a geometry's vertices are indexed in 16 bits (bageomet.c's limit) */
#define SKYMAXVERTICES 65536 /* real name unknown */

/* The ADC bit in a position's w: the strip's triangle ending at the vertex
   isn't drawn (PS2VertexADC.h) */
#define SKYADCBIT 0x8000 /* real name unknown */

/* skin weights' low bits hold (bone index + 1) * 4 (rpskinapi.c's
   SKINWEIGHTINDEXMASK) */
#define SKYSKINWEIGHTINDEXMASK 0x3FF /* real name unknown */

/* the clusters a batch can have (RxClPS2user1 to user4, then RenderWare's own
   slots the game's pipelines don't use) */
#define SKYMAXCLUSTERS 8 /* real name unknown */

/* DMA tag IDs (the EE's: native.c's skyDMAId*) */
enum {
  skyDMAIdRefe = 0,
  skyDMAIdCnt = 1,
  skyDMAIdNext = 2,
  skyDMAIdRef = 3,
  skyDMAIdRefs = 4,
  skyDMAIdCall = 5,
  skyDMAIdRet = 6,
  skyDMAIdEnd = 7
};

/* the material extension: the PS2 material pipeline its rights named */
static RwInt32 skyMaterialPipeOffset = -1;

/* what the geometry's later plugins take (skygeomread.h) */
static struct {
  const RpGeometry *geometry;
  RwRGBA *night;
  RwMatrixWeights *weights;
  RwUInt32 *indices;
} skyExtra;

static void SkyExtraClear(void) {
  if (skyExtra.night)
    RwFree(skyExtra.night);
  if (skyExtra.weights)
    RwFree(skyExtra.weights);
  if (skyExtra.indices)
    RwFree(skyExtra.indices);
  memset(&skyExtra, 0, sizeof(skyExtra));
}

static void *SkyMaterialPipeConstructor(void *object, RwInt32 offset,
                                        RwInt32 size) {
  *(RwUInt32 *)((RwUInt8 *)object + offset) = 0;
  return object;
}

static void *SkyMaterialPipeCopy(void *dst, const void *src, RwInt32 offset,
                                 RwInt32 size) {
  *(RwUInt32 *)((RwUInt8 *)dst + offset) =
      *(const RwUInt32 *)((const RwUInt8 *)src + offset);
  return dst;
}

static RwBool SkyMaterialPipeRights(void *object, RwInt32 offset, RwInt32 size,
                                    RwUInt32 extraData) {
  *(RwUInt32 *)((RwUInt8 *)object + offset) = extraData;
  return TRUE;
}

RwBool _rpSkyMaterialPipePluginAttach(void) {
  skyMaterialPipeOffset = RpMaterialRegisterPlugin(
      sizeof(RwUInt32), rwID_PDSPLUGIN, SkyMaterialPipeConstructor, NULL,
      SkyMaterialPipeCopy);
  if (skyMaterialPipeOffset < 0)
    return FALSE;

  return RpMaterialSetStreamRightsCallBack(rwID_PDSPLUGIN,
                                           SkyMaterialPipeRights) >= 0;
}

RwUInt32 _rpSkyMaterialGetPipeId(const RpMaterial *material) {
  if (material == NULL || skyMaterialPipeOffset < 0)
    return 0;

  return *(const RwUInt32 *)((const RwUInt8 *)material + skyMaterialPipeOffset);
}

RwBool _rpSkyGeometryNativeIsNext(RwStream *stream) {
  const RwUInt8 *next;
  RwUInt32 type, platform;

  if (stream->type != rwSTREAMMEMORY || stream->Type.memory.nSize < 16 ||
      stream->Type.memory.position > stream->Type.memory.nSize - 16)
    return FALSE;

  next = stream->Type.memory.memBlock + stream->Type.memory.position;
  memcpy(&type, next, sizeof(type));
  memcpy(&platform, next + 12, sizeof(platform));

  return type == rwID_STRUCT && platform == rwPLATFORM_SKY2;
}

/* ---- the VIF unpacks of a mesh's DMA chain ---- */

/* one unpack: its slot (the cluster), format and vertices */
typedef struct SkyUnpack SkyUnpack;
struct SkyUnpack {
  RwUInt32 slot;
  RwUInt32 components; /* 1 to 4 */
  RwUInt32 bits;       /* 32, 16 or 8 (5 isn't read) */
  RwBool isUnsigned;
  RwUInt32 count;
  const RwUInt8 *data;
};

/* a batch: the unpacks before its VU program's start */
typedef struct SkyBatch SkyBatch;
struct SkyBatch {
  SkyUnpack unpacks[SKYMAXCLUSTERS];
  RwUInt32 numUnpacks;
  RwUInt32 numVertices; /* the batch's ITOP: its vertices (the unpacks may
                           have more, rounded up) */
};

/* a growing array of batches */
typedef struct SkyBatches SkyBatches;
struct SkyBatches {
  SkyBatch *batch;
  RwUInt32 count, capacity;
  SkyBatch current;
};

static RwUInt32 SkyUnpackSize(RwUInt32 cmd, RwUInt32 count) {
  RwUInt32 components = ((cmd >> 2) & 3) + 1;
  RwUInt32 bits = 32 >> (cmd & 3);

  if ((cmd & 3) == 3) /* V4_5: 16 bits each */
    return ((count * 16 + 31) / 32) * 4;
  return ((bits * components * count + 31) / 32) * 4;
}

static RwBool SkyBatchEnd(SkyBatches *batches) {
  if (batches->current.numUnpacks == 0)
    return TRUE;

  if (batches->count == batches->capacity) {
    RwUInt32 capacity = batches->capacity ? batches->capacity * 2 : 16;
    SkyBatch *grown;
    if (capacity <= batches->capacity ||
        capacity > (RwUInt32)(0xFFFFFFFFu / sizeof(SkyBatch)))
      return FALSE;
    grown = (SkyBatch *)realloc(batches->batch, capacity * sizeof(SkyBatch));
    if (grown == NULL)
      return FALSE;
    batches->batch = grown;
    batches->capacity = capacity;
  }

  batches->batch[batches->count++] = batches->current;
  batches->current.numUnpacks = 0;
  batches->current.numVertices = 0;
  return TRUE;
}

static void SkyAddUnpack(SkyBatches *batches, RwUInt32 code,
                         const RwUInt8 *data) {
  SkyUnpack *unpack;
  RwUInt32 cmd = (code >> 24) & 0x7F;

  if (batches->current.numUnpacks == SKYMAXCLUSTERS)
    return;

  unpack = &batches->current.unpacks[batches->current.numUnpacks++];
  /* with FLG the address counts from the batch's base: the cluster's slot */
  unpack->slot = code & 0x3FF;
  unpack->components = ((cmd >> 2) & 3) + 1;
  unpack->bits = (cmd & 3) == 3 ? 5 : 32 >> (cmd & 3);
  unpack->isUnsigned = (code >> 14) & 1;
  unpack->count = (code >> 16) & 0xFF;
  if (unpack->count == 0)
    unpack->count = 256;
  unpack->data = data;
}

/* The VIF codes from code to end: an unpack with its data in line, or a
   program start that ends the batch */
static RwBool SkyParseVIF(SkyBatches *batches, const RwUInt8 *code,
                          const RwUInt8 *end) {
  while (code + 4 <= end) {
    RwUInt32 word;
    RwUInt32 cmd, imm, num;

    memcpy(&word, code, sizeof(word));
    code += 4;
    cmd = (word >> 24) & 0x7F;
    imm = word & 0xFFFF;
    num = (word >> 16) & 0xFF;

    if ((cmd & 0x60) == 0x60) {
      RwUInt32 size = SkyUnpackSize(cmd, num ? num : 256);
      if ((size_t)size > (size_t)(end - code))
        return TRUE;
      SkyAddUnpack(batches, word, code);
      code += size;
      continue;
    }

    switch (cmd) {
    case 0x04: /* ITOP: the batch's vertex count */
      batches->current.numVertices = imm & 0x3FF;
      break;
    case 0x14: /* MSCAL */
    case 0x15: /* MSCALF */
    case 0x17: /* MSCNT */
      if (!SkyBatchEnd(batches))
        return FALSE;
      break;
    case 0x20: /* STMASK */ {
      size_t skip = 4;
      if (skip > (size_t)(end - code))
        return TRUE;
      code += skip;
      break;
    }
    case 0x30: /* STROW */
    case 0x31: /* STCOL */ {
      size_t skip = 16;
      if (skip > (size_t)(end - code))
        return TRUE;
      code += skip;
      break;
    }
    case 0x4A: /* MPG */ {
      size_t skip = (size_t)(num ? num : 256) * 8;
      if (skip > (size_t)(end - code))
        return TRUE;
      code += skip;
      break;
    }
    case 0x50: /* DIRECT */
    case 0x51: /* DIRECTHL */ {
      size_t skip = (size_t)(imm ? imm : 65536) * 16;
      if (skip > (size_t)(end - code))
        return TRUE;
      code += skip;
      break;
    }
    default:
      break;
    }
  }
  return TRUE;
}

/* The mesh's DMA chain (native.c's walk): each REF tag's VIF words with its
   data, each CNT's in line */
static RwBool SkyParseMesh(SkyBatches *batches, const RwUInt8 *data,
                           RwUInt32 size) {
  RwUInt32 offset = 0;

  while (size >= 16 && offset <= size - 16) {
    RwUInt32 tag[4];
    RwUInt32 qwc, id;

    memcpy(tag, data + offset, sizeof(tag));
    qwc = tag[0] & 0xFFFF;
    id = (tag[0] >> 28) & 7;

    switch (id) {
    case skyDMAIdCnt: {
      /* the tag's two VIF words, then its quadwords, are one VIF stream */
      RwUInt32 qwcBytes = qwc * 16;
      if (qwcBytes > size - offset - 16)
        return FALSE;
      if (!SkyParseVIF(batches, data + offset + 8, data + offset + 16 + qwcBytes))
        return FALSE;
      offset += 16 + qwcBytes;
      break;
    }
    case skyDMAIdRef:
    case skyDMAIdRefs: {
      RwUInt32 qwcBytes = qwc * 16;
      RwUInt32 address;
      RwUInt32 cmd = (tag[3] >> 24) & 0x7F;

      if (tag[1] > size / 16)
        return FALSE;
      address = tag[1] * 16;
      if (qwcBytes > size - address)
        return FALSE;
      /* the first word is a STCYCL or a NOP, the second the unpack */
      if ((cmd & 0x60) == 0x60) {
        RwUInt32 num = (tag[3] >> 16) & 0xFF;
        if (SkyUnpackSize(cmd, num ? num : 256) > qwcBytes)
          return FALSE;
        SkyAddUnpack(batches, tag[3], data + address);
      } else {
        if (!SkyParseVIF(batches, data + address, data + address + qwcBytes))
          return FALSE;
      }
      offset += 16;
      break;
    }
    case skyDMAIdRet:
    case skyDMAIdEnd: {
      /* the last batch's program start in line, as a CNT's */
      RwUInt32 qwcBytes = qwc * 16;
      if (!SkyParseVIF(batches, data + offset + 8,
                       data + offset + 16 +
                           (qwcBytes <= size - offset - 16 ? qwcBytes : 0)))
        return FALSE;
      return SkyBatchEnd(batches);
    }
    case skyDMAIdRefe:
      if (!SkyParseVIF(batches, data + offset + 8, data + offset + 16))
        return FALSE;
      return SkyBatchEnd(batches);
    default:
      return FALSE;
    }
  }

  return SkyBatchEnd(batches);
}

/* a component of an unpack's vertex, as an integer (or a float's bits) */
static RwInt32 SkyComponent(const SkyUnpack *unpack, RwUInt32 vertex,
                            RwUInt32 component) {
  RwUInt32 index = vertex * unpack->components + component;

  switch (unpack->bits) {
  case 32: {
    RwInt32 value;
    memcpy(&value, unpack->data + index * 4, sizeof(value));
    return value;
  }
  case 16: {
    RwUInt16 value;
    memcpy(&value, unpack->data + index * 2, sizeof(value));
    return unpack->isUnsigned ? (RwInt32)value : (RwInt32)(RwInt16)value;
  }
  case 8:
    return unpack->isUnsigned ? (RwInt32)unpack->data[index]
                              : (RwInt32)(RwInt8)unpack->data[index];
  default:
    return 0;
  }
}

static RwReal SkyFloat(const SkyUnpack *unpack, RwUInt32 vertex,
                       RwUInt32 component) {
  RwInt32 bits = SkyComponent(unpack, vertex, component);
  RwReal value;

  memcpy(&value, &bits, sizeof(value));
  return value;
}

static RwBool SkySamePosition(const RwV3d *a, const RwV3d *b) {
  return a->x == b->x && a->y == b->y && a->z == b->z;
}

static const SkyUnpack *SkyFindSlot(const SkyBatch *batch, RwUInt32 slot) {
  RwUInt32 i;

  for (i = 0; i < batch->numUnpacks; i++) {
    if (batch->unpacks[i].slot == slot)
      return &batch->unpacks[i];
  }

  return NULL;
}

/* what a material pipeline's clusters hold */
typedef struct SkyLayout SkyLayout;
struct SkyLayout {
  RwReal positionScale;
  RwInt32 colourSlot; /* -1 for none */
  RwInt32 normalSlot;
  RwInt32 weightSlot;
  RwBool dayNight; /* the colours are day and night, a byte each */
};

static RwBool SkyLayoutFor(RwUInt32 pipe, SkyLayout *layout) {
  layout->positionScale = SKYBUILDINGPOSITIONSCALE;
  layout->colourSlot = -1;
  layout->normalSlot = -1;
  layout->weightSlot = -1;
  layout->dayNight = FALSE;

  switch (pipe) {
  case SKYPIPE_BUILDING:
  case SKYPIPE_BUILDINGUVA:
    layout->colourSlot = 2;
    return TRUE;
  case SKYPIPE_BUILDINGDN:
  case SKYPIPE_BUILDINGDNUVA:
    layout->colourSlot = 2;
    layout->dayNight = TRUE;
    return TRUE;
  case SKYPIPE_BUILDINGENVMAP:
    layout->colourSlot = 2;
    layout->normalSlot = 3;
    return TRUE;
  case SKYPIPE_BUILDINGDNENVMAP:
    layout->colourSlot = 2;
    layout->normalSlot = 3;
    layout->dayNight = TRUE;
    return TRUE;
  case SKYPIPE_VEHICLE:
  case SKYPIPE_VEHICLEENVMAP:
  case SKYPIPE_VEHICLESPECULAR:
    /* the car pipelines' colour cluster isn't a prelit colour (PC's cars have
       none): only the normals are taken */
    layout->positionScale = SKYCARPOSITIONSCALE;
    layout->normalSlot = 3;
    return TRUE;
  case SKYPIPE_CARFXSKINNED:
    layout->positionScale = SKYCARPOSITIONSCALE;
    layout->normalSlot = 2;
    layout->weightSlot = 3;
    return TRUE;
  default:
    /* RenderWare's own PS2All material pipeline (a material with no rights:
       the pool balls, the shooting range's targets, bones.dff...): float
       positions and texture coordinates, the colours, the normals, the skin's
       weights after them */
    layout->positionScale = 1.0f;
    layout->colourSlot = 2;
    layout->normalSlot = 3;
    layout->weightSlot = 4;
    return TRUE;
  }
}

/* the vertices and triangles decoded */
typedef struct SkyDecoded SkyDecoded;
struct SkyDecoded {
  RwUInt32 numVertices, numTriangles;
  RwUInt32 capVertices, capTriangles;
  RwV3d *positions;
  RwV3d *normals;
  RwTexCoords *uv[2];
  RwRGBA *day;
  RwRGBA *night;
  RwMatrixWeights *weights;
  RwUInt32 *indices;
  RpTriangle *triangles;
  RwBool hasNormals, hasColours, hasNight, hasWeights;
  RwBool prelit; /* the geometry's flags say it has colours */
  RwUInt32 numTexCoordSets;
};

static RwBool SkyGrow(void **array, RwUInt32 count, RwUInt32 size) {
  void *grown;

  if (size != 0 && (size_t)count > (~(size_t)0) / size)
    return FALSE;
  grown = realloc(*array, (size_t)count * size);

  if (grown == NULL)
    return FALSE;
  *array = grown;
  return TRUE;
}

static RwBool SkyReserve(SkyDecoded *decoded, RwUInt32 vertices,
                         RwUInt32 triangles) {
  const RwUInt32 maxU32 = ~(RwUInt32)0;

  if (vertices > maxU32 - decoded->numVertices)
    return FALSE;
  if (decoded->numVertices + vertices > decoded->capVertices) {
    RwUInt32 needed = decoded->numVertices + vertices;
    RwUInt32 cap = decoded->capVertices;

    if (cap <= maxU32 / 2 && vertices <= maxU32 - cap * 2 &&
        64 <= maxU32 - (cap * 2 + vertices))
      cap = cap * 2 + vertices + 64;
    else
      cap = needed;

    if (!SkyGrow((void **)&decoded->positions, cap, sizeof(RwV3d)) ||
        !SkyGrow((void **)&decoded->normals, cap, sizeof(RwV3d)) ||
        !SkyGrow((void **)&decoded->uv[0], cap, sizeof(RwTexCoords)) ||
        !SkyGrow((void **)&decoded->uv[1], cap, sizeof(RwTexCoords)) ||
        !SkyGrow((void **)&decoded->day, cap, sizeof(RwRGBA)) ||
        !SkyGrow((void **)&decoded->night, cap, sizeof(RwRGBA)) ||
        !SkyGrow((void **)&decoded->weights, cap, sizeof(RwMatrixWeights)) ||
        !SkyGrow((void **)&decoded->indices, cap, sizeof(RwUInt32)))
      return FALSE;
    decoded->capVertices = cap;
  }

  if (triangles > maxU32 - decoded->numTriangles)
    return FALSE;
  if (decoded->numTriangles + triangles > decoded->capTriangles) {
    RwUInt32 needed = decoded->numTriangles + triangles;
    RwUInt32 cap = decoded->capTriangles;

    if (cap <= maxU32 / 2 && triangles <= maxU32 - cap * 2 &&
        64 <= maxU32 - (cap * 2 + triangles))
      cap = cap * 2 + triangles + 64;
    else
      cap = needed;

    if (!SkyGrow((void **)&decoded->triangles, cap, sizeof(RpTriangle)))
      return FALSE;
    decoded->capTriangles = cap;
  }

  return TRUE;
}

static void SkyDecodedFree(SkyDecoded *decoded) {
  free(decoded->positions);
  free(decoded->normals);
  free(decoded->uv[0]);
  free(decoded->uv[1]);
  free(decoded->day);
  free(decoded->night);
  free(decoded->weights);
  free(decoded->indices);
  free(decoded->triangles);
}

/* a skin weight's bone and weight (rpskinapi.c's _rpSkinInitialize's packing
   undone) */
static void SkyWeight(RwUInt32 bits, RwReal *weight, RwInt32 *bone) {
  RwUInt32 index = bits & SKYSKINWEIGHTINDEXMASK;
  RwUInt32 cleared = bits & ~(RwUInt32)SKYSKINWEIGHTINDEXMASK;

  if (index == 0) {
    *weight = 0.0f;
    *bone = 0;
    return;
  }
  memcpy(weight, &cleared, sizeof(*weight));
  *bone = (RwInt32)(index >> 2) - 1;
  if (*bone < 0)
    *bone = 0;
}

/* One batch of a mesh: its vertices, and the triangles of its strip */
static RwBool SkyDecodeBatch(SkyDecoded *decoded, const SkyBatch *batch,
                             const SkyLayout *layout, RwUInt16 matIndex) {
  const SkyUnpack *position = SkyFindSlot(batch, 0);
  const SkyUnpack *texCoords = SkyFindSlot(batch, 1);
  const SkyUnpack *colour =
      layout->colourSlot >= 0 ? SkyFindSlot(batch, layout->colourSlot) : NULL;
  const SkyUnpack *normal =
      layout->normalSlot >= 0 ? SkyFindSlot(batch, layout->normalSlot) : NULL;
  const SkyUnpack *weight =
      layout->weightSlot >= 0 ? SkyFindSlot(batch, layout->weightSlot) : NULL;
  RwUInt32 first = decoded->numVertices;
  RwUInt32 count, k;

  if (position == NULL || position->components < 3 ||
      (position->bits != 16 && position->bits != 32))
    return TRUE; /* nothing drawable in it */

  count = position->count;
  if (batch->numVertices && batch->numVertices < count)
    count = batch->numVertices;
  if (decoded->numVertices >= SKYMAXVERTICES ||
      count >= SKYMAXVERTICES - decoded->numVertices)
    return FALSE;
  if (!SkyReserve(decoded, count, count))
    return FALSE;

  for (k = 0; k < count; k++) {
    RwUInt32 v = first + k;

    if (position->bits == 32) {
      decoded->positions[v].x = SkyFloat(position, k, 0);
      decoded->positions[v].y = SkyFloat(position, k, 1);
      decoded->positions[v].z = SkyFloat(position, k, 2);
    } else {
      decoded->positions[v].x =
          (RwReal)SkyComponent(position, k, 0) * layout->positionScale;
      decoded->positions[v].y =
          (RwReal)SkyComponent(position, k, 1) * layout->positionScale;
      decoded->positions[v].z =
          (RwReal)SkyComponent(position, k, 2) * layout->positionScale;
    }

    memset(&decoded->uv[0][v], 0, sizeof(RwTexCoords));
    memset(&decoded->uv[1][v], 0, sizeof(RwTexCoords));
    if (texCoords && texCoords->bits == 32 && texCoords->components >= 2 &&
        k < texCoords->count) {
      decoded->uv[0][v].u = SkyFloat(texCoords, k, 0);
      decoded->uv[0][v].v = SkyFloat(texCoords, k, 1);
    } else if (texCoords && texCoords->bits == 16 &&
               texCoords->components >= 2 && k < texCoords->count) {
      decoded->uv[0][v].u =
          (RwReal)SkyComponent(texCoords, k, 0) * SKYTEXCOORDSCALE;
      decoded->uv[0][v].v =
          (RwReal)SkyComponent(texCoords, k, 1) * SKYTEXCOORDSCALE;
      if (texCoords->components == 4) {
        decoded->uv[1][v].u =
            (RwReal)SkyComponent(texCoords, k, 2) * SKYTEXCOORDSCALE;
        decoded->uv[1][v].v =
            (RwReal)SkyComponent(texCoords, k, 3) * SKYTEXCOORDSCALE;
      }
    }

    decoded->day[v].red = decoded->day[v].green = decoded->day[v].blue =
        decoded->day[v].alpha = 255;
    decoded->night[v] = decoded->day[v];
    if (colour && decoded->prelit && colour->components == 4 &&
        k < colour->count) {
      if (layout->dayNight && colour->bits == 16) {
        RwUInt32 r = (RwUInt32)SkyComponent(colour, k, 0);
        RwUInt32 g = (RwUInt32)SkyComponent(colour, k, 1);
        RwUInt32 b = (RwUInt32)SkyComponent(colour, k, 2);
        RwUInt32 a = (RwUInt32)SkyComponent(colour, k, 3);

        decoded->day[v].red = (RwUInt8)r;
        decoded->day[v].green = (RwUInt8)g;
        decoded->day[v].blue = (RwUInt8)b;
        decoded->day[v].alpha = (RwUInt8)a;
        decoded->night[v].red = (RwUInt8)(r >> 8);
        decoded->night[v].green = (RwUInt8)(g >> 8);
        decoded->night[v].blue = (RwUInt8)(b >> 8);
        decoded->night[v].alpha = (RwUInt8)(a >> 8);
        decoded->hasNight = TRUE;
      } else if (colour->bits == 8) {
        decoded->day[v].red = (RwUInt8)SkyComponent(colour, k, 0);
        decoded->day[v].green = (RwUInt8)SkyComponent(colour, k, 1);
        decoded->day[v].blue = (RwUInt8)SkyComponent(colour, k, 2);
        decoded->day[v].alpha = (RwUInt8)SkyComponent(colour, k, 3);
        decoded->night[v] = decoded->day[v];
      }
      decoded->hasColours = TRUE;
    }

    decoded->normals[v].x = decoded->normals[v].y = 0.0f;
    decoded->normals[v].z = 1.0f;
    if (normal && normal->bits == 8 && normal->components >= 3 &&
        k < normal->count) {
      decoded->normals[v].x =
          (RwReal)SkyComponent(normal, k, 0) * SKYNORMALSCALE;
      decoded->normals[v].y =
          (RwReal)SkyComponent(normal, k, 1) * SKYNORMALSCALE;
      decoded->normals[v].z =
          (RwReal)SkyComponent(normal, k, 2) * SKYNORMALSCALE;
      decoded->hasNormals = TRUE;
    }

    memset(&decoded->weights[v], 0, sizeof(RwMatrixWeights));
    decoded->indices[v] = 0;
    if (weight && weight->bits == 32 && weight->components == 4 &&
        k < weight->count) {
      RwReal w[4];
      RwInt32 bone[4];
      RwUInt32 j;

      for (j = 0; j < 4; j++)
        SkyWeight((RwUInt32)SkyComponent(weight, k, j), &w[j], &bone[j]);
      decoded->weights[v].w0 = w[0];
      decoded->weights[v].w1 = w[1];
      decoded->weights[v].w2 = w[2];
      decoded->weights[v].w3 = w[3];
      decoded->indices[v] = (RwUInt32)(bone[0] & 0xFF) |
                            ((RwUInt32)(bone[1] & 0xFF) << 8) |
                            ((RwUInt32)(bone[2] & 0xFF) << 16) |
                            ((RwUInt32)(bone[3] & 0xFF) << 24);
      decoded->hasWeights = TRUE;
    }
  }

  /* the batch's strip: a triangle ends at each vertex from the third on, but
     where its ADC bit is set; every other one is wound the other way, by the
     vertex's place in the batch (checked against PC's triangles of the same
     models) */
  for (k = 2; k < count; k++) {
    RpTriangle *triangle;
    RwUInt32 a = first + k - 2, b = first + k - 1, c = first + k;

    if (position->bits == 16 && position->components == 4 &&
        ((RwUInt32)SkyComponent(position, k, 3) & SKYADCBIT))
      continue;
    /* a strip's join, where it has no ADC bits (RenderWare's own pipeline) */
    if (SkySamePosition(&decoded->positions[a], &decoded->positions[b]) ||
        SkySamePosition(&decoded->positions[b], &decoded->positions[c]) ||
        SkySamePosition(&decoded->positions[a], &decoded->positions[c]))
      continue;

    if (k & 1) {
      RwUInt32 swap = a;
      a = b;
      b = swap;
    }
    triangle = &decoded->triangles[decoded->numTriangles++];
    triangle->vertIndex[0] = (RwUInt16)a;
    triangle->vertIndex[1] = (RwUInt16)b;
    triangle->vertIndex[2] = (RwUInt16)c;
    triangle->matIndex = matIndex;
  }

  decoded->numVertices += count;
  return TRUE;
}

/* The decoded vertices and triangles into the geometry: its arrays all in one
   block with its morph target, which RenderWare frees with the geometry
   (RpGeometryDestroy's RwFree of morphTarget), and its mesh made again from
   the triangles */
static RpGeometry *SkyGeometryFill(RpGeometry *geometry, SkyDecoded *decoded) {
  RwUInt32 n = decoded->numVertices;
  RwUInt32 numSets = decoded->numTexCoordSets;
  RwUInt32 flags = (RwUInt32)RpGeometryGetFlags(geometry);
  RwSphere sphere = geometry->morphTarget[0].boundingSphere;
  RwUInt32 size;
  RwUInt8 *block;
  RpMorphTarget *morphTarget;
  RwUInt32 i;

  if (n >= SKYMAXVERTICES || geometry->numMorphTargets != 1)
    return NULL;

  /* nothing decoded (no mesh in a pipeline read here): an empty geometry, so
     the model still loads */
  if (n == 0 || decoded->positions == NULL) {
    geometry->numVertices = 0;
    geometry->numTriangles = 0;
    geometry->preLitLum = NULL;
    geometry->triangles = NULL;
    memset(geometry->texCoords, 0, sizeof(geometry->texCoords));
    geometry->morphTarget[0].verts = NULL;
    geometry->morphTarget[0].normals = NULL;
    RpGeometrySetFlags(geometry,
                       RpGeometryGetFlags(geometry) &
                           ~(rpGEOMETRYNATIVEFLAGSMASK | rpGEOMETRYTRISTRIP |
                             rpGEOMETRYPRELIT | rpGEOMETRYNORMALS));
    if (geometry->mesh) {
      _rpMeshHeaderDestroy(geometry->mesh);
      geometry->mesh = NULL;
    }
    return RpGeometryUnlock(geometry);
  }

  size = sizeof(RpMorphTarget) + n * sizeof(RwV3d);
  if (decoded->hasNormals)
    size += n * sizeof(RwV3d);
  if (decoded->hasColours)
    size += n * sizeof(RwRGBA);
  size += numSets * n * sizeof(RwTexCoords);
  size += decoded->numTriangles * sizeof(RpTriangle);

  block = (RwUInt8 *)RwRealloc(geometry->morphTarget, size,
                               rwMEMHINTDUR_EVENT | rwID_GEOMETRY);
  if (block == NULL)
    return NULL;
  morphTarget = (RpMorphTarget *)block;
  geometry->morphTarget = morphTarget;
  block += sizeof(RpMorphTarget);

  morphTarget->parentGeom = geometry;
  morphTarget->boundingSphere = sphere;
  morphTarget->verts = (RwV3d *)block;
  memcpy(block, decoded->positions, n * sizeof(RwV3d));
  block += n * sizeof(RwV3d);

  morphTarget->normals = NULL;
  if (decoded->hasNormals) {
    RwV3d *normals = (RwV3d *)block;

    memcpy(normals, decoded->normals, n * sizeof(RwV3d));
    for (i = 0; i < n; i++) {
      RwReal length = (RwReal)sqrt(normals[i].x * normals[i].x +
                                   normals[i].y * normals[i].y +
                                   normals[i].z * normals[i].z);
      if (length > 0.0f) {
        normals[i].x /= length;
        normals[i].y /= length;
        normals[i].z /= length;
      }
    }
    morphTarget->normals = normals;
    block += n * sizeof(RwV3d);
  }

  geometry->preLitLum = NULL;
  if (decoded->hasColours) {
    geometry->preLitLum = (RwRGBA *)block;
    memcpy(block, decoded->day, n * sizeof(RwRGBA));
    block += n * sizeof(RwRGBA);
  }

  memset(geometry->texCoords, 0, sizeof(geometry->texCoords));
  for (i = 0; i < numSets; i++) {
    geometry->texCoords[i] = (RwTexCoords *)block;
    memcpy(block, decoded->uv[i], n * sizeof(RwTexCoords));
    block += n * sizeof(RwTexCoords);
  }

  geometry->triangles = (RpTriangle *)block;
  if (decoded->numTriangles)
    memcpy(block, decoded->triangles,
           decoded->numTriangles * sizeof(RpTriangle));

  geometry->numVertices = (RwInt32)n;
  geometry->numTriangles = (RwInt32)decoded->numTriangles;

  /* no longer native, lists rather than strips, and what it now has */
  flags &= ~(RwUInt32)(rpGEOMETRYNATIVEFLAGSMASK | rpGEOMETRYTRISTRIP |
                       rpGEOMETRYPRELIT | rpGEOMETRYNORMALS);
  if (decoded->hasColours)
    flags |= rpGEOMETRYPRELIT;
  if (decoded->hasNormals)
    flags |= rpGEOMETRYNORMALS;
  RpGeometrySetFlags(geometry, (RwInt32)flags);
  geometry->numTexCoordSets = (RwInt32)numSets;

  /* the mesh again, from the triangles: RpGeometryUnlock makes one for a
     geometry that has none */
  if (geometry->mesh) {
    _rpMeshHeaderDestroy(geometry->mesh);
    geometry->mesh = NULL;
  }
  RpGeometryUnlock(geometry);
  if (geometry->mesh == NULL)
    return NULL;

  return geometry;
}

RpGeometry *_rpSkyGeometryNativeRead(RwStream *stream, RpGeometry *geometry) {
  RwUInt32 length, version, platform, remaining;
  const RpMeshHeader *meshHeader = geometry->mesh;
  const RpMesh *mesh;
  SkyDecoded decoded;
  RwUInt32 numMeshes, i;
  RwBool ok = TRUE;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &length, &version) ||
      length < sizeof(platform) ||
      RwStreamRead(stream, &platform, sizeof(platform)) != sizeof(platform) ||
      platform != rwPLATFORM_SKY2 || meshHeader == NULL)
    return NULL;
  remaining = length - sizeof(platform);

  SkyExtraClear();
  memset(&decoded, 0, sizeof(decoded));
  decoded.numTexCoordSets = (RwUInt32)geometry->numTexCoordSets;
  decoded.prelit = (RpGeometryGetFlags(geometry) & rpGEOMETRYPRELIT) != 0;
  if (decoded.numTexCoordSets > 2)
    decoded.numTexCoordSets = 2;

  numMeshes = meshHeader->numMeshes;
  mesh = (const RpMesh *)(meshHeader + 1);
  for (i = 0; i < numMeshes; i++, mesh++) {
    RwUInt32 size, aligned;
    RwUInt8 *data;
    SkyBatches batches;
    SkyLayout layout;
    RwInt32 matIndex =
        _rpMaterialListFindMaterialIndex(&geometry->matList, mesh->material);
    RwUInt32 b;

    if (remaining < sizeof(size) + sizeof(aligned) ||
        RwStreamRead(stream, &size, sizeof(size)) != sizeof(size) ||
        RwStreamRead(stream, &aligned, sizeof(aligned)) != sizeof(aligned)) {
      ok = FALSE;
      break;
    }
    remaining -= sizeof(size) + sizeof(aligned);
    if (size > remaining ||
        (stream->type == rwSTREAMMEMORY &&
         (stream->Type.memory.position > stream->Type.memory.nSize ||
          size > stream->Type.memory.nSize - stream->Type.memory.position))) {
      ok = FALSE;
      break;
    }
    remaining -= size;
    data = (RwUInt8 *)malloc(size ? size : 1);
    if (data == NULL || RwStreamRead(stream, data, size) != size) {
      free(data);
      ok = FALSE;
      break;
    }

    /* a material pipeline the game doesn't use for streamed models (or none)
       leaves the mesh out */
    if (!SkyLayoutFor(_rpSkyMaterialGetPipeId(mesh->material), &layout)) {
      free(data);
      continue;
    }

    memset(&batches, 0, sizeof(batches));
    if (!SkyParseMesh(&batches, data, size)) {
      ok = FALSE;
    } else {
      for (b = 0; b < batches.count && ok; b++)
        ok = SkyDecodeBatch(&decoded, &batches.batch[b], &layout,
                            (RwUInt16)(matIndex < 0 ? 0 : matIndex));
    }
    free(batches.batch);
    free(data);
    if (!ok)
      break;
  }

  if (ok)
    ok = SkyGeometryFill(geometry, &decoded) != NULL;

  if (ok) {
    RwUInt32 n = decoded.numVertices;

    skyExtra.geometry = geometry;
    if (decoded.hasNight) {
      skyExtra.night = (RwRGBA *)RwMalloc(n * sizeof(RwRGBA),
                                          rwMEMHINTDUR_EVENT | rwID_GEOMETRY);
      if (skyExtra.night)
        memcpy(skyExtra.night, decoded.night, n * sizeof(RwRGBA));
    }
    if (decoded.hasWeights) {
      skyExtra.weights = (RwMatrixWeights *)RwMalloc(
          n * sizeof(RwMatrixWeights), rwMEMHINTDUR_EVENT | rwID_GEOMETRY);
      skyExtra.indices = (RwUInt32 *)RwMalloc(
          n * sizeof(RwUInt32), rwMEMHINTDUR_EVENT | rwID_GEOMETRY);
      if (skyExtra.weights && skyExtra.indices) {
        memcpy(skyExtra.weights, decoded.weights, n * sizeof(RwMatrixWeights));
        memcpy(skyExtra.indices, decoded.indices, n * sizeof(RwUInt32));
      }
    }
  }

  SkyDecodedFree(&decoded);
  return ok ? geometry : NULL;
}

void _rpSkyGeometryReadDone(const RpGeometry *geometry) {
  if (geometry == skyExtra.geometry)
    SkyExtraClear();
}

RwBool _rpSkyGeometryIsDecoded(const RpGeometry *geometry) {
  return geometry != NULL && geometry == skyExtra.geometry;
}

RwRGBA *_rpSkyGeometryTakeNightColours(const RpGeometry *geometry) {
  RwRGBA *night;

  if (!_rpSkyGeometryIsDecoded(geometry))
    return NULL;
  night = skyExtra.night;
  skyExtra.night = NULL;
  return night;
}

RwBool _rpSkyGeometryTakeSkinWeights(const RpGeometry *geometry,
                                     RwMatrixWeights **weights,
                                     RwUInt32 **indices) {
  *weights = NULL;
  *indices = NULL;
  if (!_rpSkyGeometryIsDecoded(geometry) || skyExtra.weights == NULL ||
      skyExtra.indices == NULL)
    return FALSE;
  *weights = skyExtra.weights;
  *indices = skyExtra.indices;
  skyExtra.weights = NULL;
  skyExtra.indices = NULL;
  return TRUE;
}
