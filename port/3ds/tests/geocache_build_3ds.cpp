// Host test of a model built from its cache entry and captured for it:
// - a lack of memory is told from a damaged entry
// - a model drawn with stand-ins or without its night colours is not captured
#include "ModelInfo/AtomicModelInfo.h"
#include "ModelInfo/ModelInfo.h"
#include "Renderer/2DEffect.h"
#include "RwStuff/MemoryMgr.h"
#include "RwStuff/TxdStore.h"
#include "RwStuff/VisibilityPlugins.h"

#define private public
#include "Pipes/MBR/CustomBuildingDNPipeline.h"
#undef private

#include "geocache.h"
#include "geocache_3ds.h"
#include "memory_3ds.h"
#include "pipeline_internal_3ds.h"
#include "rw_resources_3ds.h"
#include "texcache.h"

#include <3ds.h>
#include <rpmatfx.h>
#include <rpworld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int32 CCustomBuildingDNPipeline::ms_extraVertColourPluginOffset;

// The game's own code, cut out of its files
#include "missing_assets_source.inc"
#include "night_colours_source.inc"

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const int MODEL = 1000;
// More groups than the build keeps on the stack
const int GROUPS = 40;
const int VERTICES = 3 * GROUPS;
const int EFFECTS = 3;

// Allocations of one build, and the first one that fails; 0 fails none
int allocations;
int failFrom;
bool failOnce;
int liveBlocks;
// Requests that the rescue may not answer with freed files
int optionalRequests;

bool Refused()
{
    allocations++;
    return failFrom && (failOnce ? allocations == failFrom : allocations >= failFrom);
}

void *Take(size_t bytes)
{
    if (Refused())
        return NULL;
    liveBlocks++;
    return calloc(1, bytes);
}

void Give(void *memory)
{
    if (memory)
        liveBlocks--;
    free(memory);
}

uint32_t entryBytes;
uint32_t entryCrc;
RpAtomic *builtAtomic;

struct GeometryWithEffects {
    RpGeometry geometry;
    void *effects;
    int references;
    PortDNGeomExtension night;
};

// The capture of one model
bool wanted;
int excluded;
TexCache::Buffer *captured;

// A stream of colours that ends with its last table
const uint8_t *streamData;
size_t streamLeft;

}  // namespace

int g2dEffectPluginOffset = sizeof(RpGeometry);
int g_BreakablePlugin;

void *PortMemoryMalloc(size_t size, uint32_t need)
{
    optionalRequests += need == PORT_MEMORY_OPTIONAL;
    // The build gives this block back with free
    return Refused() ? NULL : malloc(size);
}
void *CMemoryMgr::Malloc(size_t size, uint32 need)
{
    optionalRequests += need == PORT_MEMORY_OPTIONAL;
    return Take(size);
}
void CMemoryMgr::Free(void *memory) { Give(memory); }

extern "C" {
void *linearAlloc(size_t size) { return Take(size); }
void linearFree(void *memory) { Give(memory); }
u32 osConvertVirtToPhys(const void *) { return 1; }
u64 svcGetSystemTick() { return 0; }
void PortMemoryLinearShortfall(size_t) {}

RpGeometry *RpGeometryCreate(RwInt32, RwInt32, RwUInt32)
{
    // The morph target follows the geometry, as RenderWare lays it out
    char *memory = (char *)Take(sizeof(GeometryWithEffects) + sizeof(RpMorphTarget));
    if (!memory)
        return NULL;
    GeometryWithEffects *created = (GeometryWithEffects *)memory;
    created->references = 1;
    created->geometry.morphTarget = (RpMorphTarget *)(memory + sizeof(GeometryWithEffects));
    return &created->geometry;
}
RwBool RpGeometryDestroy(RpGeometry *geometry)
{
    GeometryWithEffects *created = (GeometryWithEffects *)geometry;
    if (--created->references)
        return TRUE;
    for (int i = 0; i < geometry->matList.numMaterials; i++)
        Give(geometry->matList.materials[i]);
    Give(geometry->matList.materials);
    Give(geometry->mesh);
    if (created->effects) {
        uint32 count = *(uint32 *)created->effects;
        C2dEffect *effects = (C2dEffect *)((uint32 *)created->effects + 1);
        for (uint32 i = 0; i < count; i++)
            effects[i].Shutdown();
        CMemoryMgr::Free(created->effects);
    }
    Give(geometry->repEntry);
    Give(created);
    return TRUE;
}
RpMaterial *RpMaterialCreate(void)
{
    RpMaterial *material = (RpMaterial *)Take(sizeof(RpMaterial));
    if (material)
        material->refCount = 1;
    return material;
}
RwBool RpMaterialDestroy(RpMaterial *material)
{
    if (!--material->refCount)
        Give(material);
    return TRUE;
}
RwInt32 _rpMaterialListAppendMaterial(RpMaterialList *list, RpMaterial *material)
{
    if (list->numMaterials == list->space) {
        RpMaterial **materials = (RpMaterial **)Take((list->space + 20) * sizeof(RpMaterial *));
        if (!materials)
            return -1;
        for (int i = 0; i < list->numMaterials; i++)
            materials[i] = list->materials[i];
        Give(list->materials);
        list->materials = materials;
        list->space += 20;
    }
    material->refCount++;
    list->materials[list->numMaterials] = material;
    return list->numMaterials++;
}
RpMeshHeader *_rpMeshHeaderCreate(RwUInt32 size) { return (RpMeshHeader *)Take(size); }
RwInt16 _rpMeshGetNextSerialNumber(void) { return 1; }
RwUInt32 RwStreamRead(RwStream *, void *buffer, RwUInt32 length)
{
    if (length > streamLeft)
        return 0;
    memcpy(buffer, streamData, length);
    streamData += length;
    streamLeft -= length;
    return length;
}
RwStream *RwStreamSkip(RwStream *stream, RwUInt32 length)
{
    streamData += length;
    streamLeft -= length;
    return stream;
}
RpAtomic *RpAtomicCreate(void) { return (RpAtomic *)Take(sizeof(RpAtomic)); }
RwBool RpAtomicDestroy(RpAtomic *atomic)
{
    if (atomic->geometry)
        RpGeometryDestroy(atomic->geometry);
    Give(atomic);
    return TRUE;
}
RpAtomic *RpAtomicSetGeometry(RpAtomic *atomic, RpGeometry *geometry, RwUInt32)
{
    ((GeometryWithEffects *)geometry)->references++;
    atomic->geometry = geometry;
    return atomic;
}
RpAtomic *RpAtomicSetFrame(RpAtomic *atomic, RwFrame *frame)
{
    atomic->object.object.parent = frame;
    return atomic;
}
RwFrame *RwFrameCreate(void) { return (RwFrame *)Take(sizeof(RwFrame)); }
RwBool RwFrameDestroy(RwFrame *frame)
{
    Give(frame);
    return TRUE;
}
RwTexture *RwTextureRead(const RwChar *, const RwChar *) { return NULL; }
RwBool RwTextureDestroy(RwTexture *) { return TRUE; }
RwResEntry *PortRwResourcesAllocatePinnedResEntry(void *, RwResEntry **ownerRef, RwInt32 size, RwResEntryDestroyNotify)
{
    *ownerRef = (RwResEntry *)Take(sizeof(RwResEntry) + size);
    return *ownerRef;
}
RpMatFXMaterialFlags RpMatFXMaterialGetEffects(const RpMaterial *) { return rpMATFXEFFECTNULL; }
RwBool RpMatFXAtomicQueryEffects(RpAtomic *) { return FALSE; }
RwBool RpMaterialUVAnimExists(const RpMaterial *) { return FALSE; }
}

namespace PortPipeInternal {
void DestroyInstance(RwResEntry *) {}
}
RwUInt32 GetPipelineID(RpAtomic *) { return 0; }
void SetPipelineID(RpAtomic *, RwUInt32) {}
void PortGpuFlush(const void *, size_t) {}
bool PortRenderReleaseDeferred() { return false; }
void PortRenderGeometryAlloc(size_t) {}
void PortPipeMarkGeoCacheNightColours(RpGeometry *) {}
void PortGeoCacheEnqueue(int, TexCache::Buffer *buffer) { captured = buffer; }
void PortGeoCacheFreeBuffer(TexCache::Buffer *buffer) { delete buffer; }
TexCache::Buffer *PortGeoCacheAllocBuffer() { return new TexCache::Buffer; }
void PortGeoCacheExcludeModel(int) { excluded++; }
void PortGeoCacheRecordMainUs(uint32_t) {}
bool PortGeoCacheShouldCapture(int) { return wanted; }
bool PortGeoCacheHasAlphaOverride(const void *) { return false; }
uint32_t PortGeoCacheEffectiveGeometryFlags(const void *, uint32_t flags) { return flags; }
uint8_t PortGeoCacheEffectiveMaterialAlpha(const void *, int, uint8_t alpha) { return alpha; }
bool PortGeoCacheGetEntryMeta(int model, uint32_t *bytes, uint32_t *crc)
{
    *bytes = entryBytes;
    *crc = entryCrc;
    return model == MODEL;
}

int32 CTxdStore::FindTxdSlot(const char *) { return -1; }
void CTxdStore::PushCurrentTxd() {}
void CTxdStore::PopCurrentTxd() {}
void CTxdStore::SetCurrentTxd(int32) {}
int32 CVisibilityPlugins::GetModelInfoIndex(RpAtomic *) { return MODEL; }
void CVisibilityPlugins::SetModelInfoIndex(RpAtomic *, int32) {}
void CVisibilityPlugins::SetAtomicRenderCallback(RpAtomic *, RpAtomic *(*)(RpAtomic *)) {}
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
CBaseModelInfo::CBaseModelInfo() : m_flags(0) {}
void CBaseModelInfo::Init() {}
void CBaseModelInfo::Shutdown() {}
void CAtomicModelInfo::Init() {}
RwObject *CAtomicModelInfo::CreateInstance() { return NULL; }
RwObject *CAtomicModelInfo::CreateInstance(RwMatrix *) { return NULL; }
void CAtomicModelInfo::DeleteRwObject() {}
void CAtomicModelInfo::SetAtomic(RpAtomic *atomic) { builtAtomic = atomic; }
void CModelInfo::Initialise()
{
    static CAtomicModelInfo model;
    ms_modelInfoPtrs[MODEL] = &model;
}

namespace {

bool MakeEntry(TexCache::Buffer *entry, const char *lastTexture = "")
{
    static GeoCache::Group groups[GROUPS];
    static float vertices[VERTICES * 8];
    static uint16_t indices[VERTICES];
    GeoCache::EntryInfo info;
    memset(&info, 0, sizeof(info));
    info.vertexCount = VERTICES;
    info.vertexStride = 32;
    info.indexCount = VERTICES;
    info.sphere[3] = 1.0f;
    for (int i = 0; i < GROUPS; i++) {
        groups[i].firstIndex = 3 * i;
        groups[i].indexCount = 3;
        groups[i].color[3] = 255;
    }
    snprintf(groups[GROUPS - 1].texture, sizeof(groups[GROUPS - 1].texture), "%s", lastTexture);
    for (int i = 0; i < VERTICES; i++)
        indices[i] = (uint16_t)i;

    // Two road signs, whose text is a block of its own, behind a light
    GeoCache::EffectRecord records[EFFECTS];
    memset(records, 0, sizeof(records));
    records[0].type = GeoCache::EFFECT_LIGHT;
    for (int i = 1; i < EFFECTS; i++) {
        records[i].type = GeoCache::EFFECT_ROADSIGN;
        records[i].attr.roadsign.hasText = 1;
    }
    uint8_t effects[EFFECTS * GeoCache::EFFECT_RECORD_BYTES];
    for (int i = 0; i < EFFECTS; i++) {
        if (!GeoCache::WriteEffect(records[i], effects + i * GeoCache::EFFECT_RECORD_BYTES))
            return false;
    }
    return GeoCache::BuildEntry(info, groups, GROUPS, effects, sizeof(effects), EFFECTS, vertices, indices, entry) ==
           GeoCache::REASON_OK;
}

PortGeoCacheBuild Build(const uint8_t *data)
{
    allocations = 0;
    builtAtomic = NULL;
    uint32_t heapBytes = 0;
    uint32_t blockBytes = 0;
    return PortGeoCacheBuildAtomic(MODEL, data, entryBytes, &heapBytes, &blockBytes);
}

void Drop()
{
    void *storage = NULL;
    // The instance behind the resource entry starts with the address of its linear block
    memcpy(&storage, builtAtomic->geometry->repEntry + 1, sizeof(storage));
    RwFrameDestroy((RwFrame *)builtAtomic->object.object.parent);
    RpAtomicDestroy(builtAtomic);
    linearFree(storage);
}

// Entries of earlier versions may hold the textures of a stand-in, whose checksum is right.
void CheckStoredStandIns()
{
    const char *const names[] = {"missing_checker", "missing_label"};
    for (int i = 0; i < 2; i++) {
        TexCache::Buffer entry;
        CHECK(MakeEntry(&entry, names[i]));
        entryBytes = (uint32_t)entry.Size();
        entryCrc = TexCache::Crc32(0, entry.Data(), entryBytes);
        CHECK(Build(entry.Data()) == PORT_GEOCACHE_DAMAGED && !builtAtomic && liveBlocks == 0);
    }
}

// A drawn triangle as the pipeline hands it to the capture
struct Drawn {
    GeometryWithEffects model;
    RpMorphTarget morphTarget;
    RpAtomic atomic;
    RpMaterial material;
    RwTexture texture;
    RpMeshHeader header;
    RxPipelineNode node;
    PortPipeInternal::InstanceSource source;
    RwResEntry *entry;
    float vertices[3 * 8];
    RwUInt16 indices[3];
    char instance[sizeof(RwResEntry) + sizeof(PortPipeInternal::GeometryInstance) +
                  sizeof(PortPipeInternal::MeshInstance)];
};

void Draw(Drawn *drawn, const char *texture)
{
    memset(&drawn->texture, 0, sizeof(drawn->texture));
    drawn->morphTarget.boundingSphere.radius = 1.0f;
    drawn->model.geometry.morphTarget = &drawn->morphTarget;
    drawn->model.geometry.numVertices = 3;
    drawn->material.color.alpha = 255;
    drawn->material.texture = texture ? &drawn->texture : NULL;
    if (texture)
        strcpy(drawn->texture.name, texture);
    drawn->header.numMeshes = 1;
    drawn->source.numVertices = 3;
    drawn->source.meshHeader = &drawn->header;
    drawn->source.night = GetDNGeomExtension(&drawn->model.geometry)->base.m_pNightColTable;
    drawn->entry = (RwResEntry *)drawn->instance;
    PortPipeInternal::GeometryInstance *instance = (PortPipeInternal::GeometryInstance *)(drawn->entry + 1);
    instance->vertices = drawn->vertices;
    instance->indices = drawn->indices;
    instance->numVertices = 3;
    instance->numMeshes = 1;
    instance->vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
    PortPipeInternal::MeshInstance *mesh = (PortPipeInternal::MeshInstance *)(instance + 1);
    mesh->material = &drawn->material;
    mesh->numIndices = 3;
    mesh->primitive = GPU_TRIANGLES;
    delete captured;
    captured = NULL;
    excluded = 0;
    wanted = true;
    PortPipeInternal::CaptureAtomicGeoCache(&drawn->node, &drawn->atomic, &drawn->model.geometry, NULL, 1,
                                            drawn->source, drawn->entry);
}

uint32_t CapturedFlags()
{
    GeoCache::EntryView view;
    CHECK(GeoCache::ParseEntry(captured->Data(), (uint32_t)captured->Size(), &view) == GeoCache::REASON_OK);
    return view.info.flags;
}

void CheckCapturedTextures()
{
    static Drawn drawn;
    Draw(&drawn, "ws_oldbrick");
    CHECK(captured && !excluded);
    Draw(&drawn, NULL);
    CHECK(captured && !excluded);
    // The stand-ins are not stored, and the model stays open for a later capture.
    Draw(&drawn, "missing_checker");
    CHECK(!captured && !excluded);
    Draw(&drawn, "missing_label");
    CHECK(!captured && !excluded);
    Draw(&drawn, "ws_oldbrick");
    CHECK(captured && !excluded);
}

void ReadNight(Drawn *drawn, bool present)
{
    static uint8_t data[sizeof(uint32) + 3 * sizeof(RwRGBA)];
    data[0] = present;
    memset(data + sizeof(uint32), 0x55, sizeof(data) - sizeof(uint32));
    streamData = data;
    streamLeft = present ? sizeof(data) : sizeof(uint32);
    allocations = 0;
    CHECK(CCustomBuildingDNPipeline::pluginExtraVertColourStreamReadCB((RwStream *)drawn, 0, &drawn->model, 0, 0));
    CHECK(streamLeft == 0);
}

void CheckNightColours()
{
    static Drawn drawn, copy;
    drawn.model.geometry.numVertices = 3;
    PortDNGeomExtension *night = GetDNGeomExtension((void *)&drawn.model);

    // A model without night colours, and one with them
    ReadNight(&drawn, false);
    Draw(&drawn, NULL);
    CHECK(captured && !(CapturedFlags() & GeoCache::ENTRY_NIGHT_COLOURS));
    ReadNight(&drawn, true);
    Draw(&drawn, NULL);
    CHECK(captured && (CapturedFlags() & GeoCache::ENTRY_NIGHT_COLOURS));

    // A copy that finds no memory for a table loses them as a load does.
    failOnce = true;
    for (failFrom = 0; failFrom <= 2; failFrom++) {
        allocations = 0;
        CopyExtraVertColourCB(&copy.model, &drawn.model, 0, 0);
        Draw(&copy, NULL);
        CHECK((captured != NULL) == (failFrom == 0) && !excluded);
        CMemoryMgr::Free(copy.model.night.base.m_pNightColTable);
        CMemoryMgr::Free(copy.model.night.base.m_pDayColTable);
    }
    CMemoryMgr::Free(night->base.m_pNightColTable);
    CMemoryMgr::Free(night->base.m_pDayColTable);
    for (failFrom = 1; failFrom <= 2; failFrom++) {
        ReadNight(&drawn, true);
        Draw(&drawn, NULL);
        CHECK(!captured && !excluded);
        CopyExtraVertColourCB(&copy.model, &drawn.model, 0, 0);
        Draw(&copy, NULL);
        CHECK(!captured && !excluded);
    }

    // The next load has room, and the model is captured with its night colours.
    failFrom = 0;
    ReadNight(&drawn, true);
    Draw(&drawn, NULL);
    CHECK(captured && (CapturedFlags() & GeoCache::ENTRY_NIGHT_COLOURS));
    CMemoryMgr::Free(night->base.m_pNightColTable);
    CMemoryMgr::Free(night->base.m_pDayColTable);
    delete captured;
    captured = NULL;
}

// Verify capture rejects models with an empty mesh or mixed primitive types and loader rejects empty meshes.
void CheckEmptyMeshRejection()
{
    struct MultiMeshDrawn {
        GeometryWithEffects model;
        RpMorphTarget morphTarget;
        RpAtomic atomic;
        RpMaterial material;
        RwTexture texture;
        RpMeshHeader header;
        RxPipelineNode node;
        PortPipeInternal::InstanceSource source;
        RwResEntry *entry;
        float vertices[6 * 8];
        RwUInt16 indices[6];
        char instance[sizeof(RwResEntry) + sizeof(PortPipeInternal::GeometryInstance) +
                      2 * sizeof(PortPipeInternal::MeshInstance)];
    };
    static MultiMeshDrawn drawn;
    memset(&drawn, 0, sizeof(drawn));
    drawn.morphTarget.boundingSphere.radius = 1.0f;
    drawn.model.geometry.morphTarget = &drawn.morphTarget;
    drawn.model.geometry.numVertices = 6;
    drawn.material.color.alpha = 255;
    drawn.material.texture = &drawn.texture;
    strcpy(drawn.texture.name, "ws_oldbrick");
    drawn.source.numVertices = 6;
    drawn.source.meshHeader = &drawn.header;
    drawn.entry = (RwResEntry *)drawn.instance;
    PortPipeInternal::GeometryInstance *instance = (PortPipeInternal::GeometryInstance *)(drawn.entry + 1);
    instance->vertices = drawn.vertices;
    instance->indices = drawn.indices;
    instance->numVertices = 6;
    instance->vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
    PortPipeInternal::MeshInstance *meshes = (PortPipeInternal::MeshInstance *)(instance + 1);
    for (int i = 0; i < 6; i++)
        drawn.indices[i] = (RwUInt16)i;

    // Single empty mesh (0 indices) must not be captured and must exclude the model.
    drawn.header.numMeshes = 1;
    instance->numMeshes = 1;
    meshes[0].material = &drawn.material;
    meshes[0].firstIndex = 0;
    meshes[0].numIndices = 0;
    meshes[0].primitive = GPU_TRIANGLES;
    delete captured;
    captured = NULL;
    excluded = 0;
    wanted = true;
    PortPipeInternal::CaptureAtomicGeoCache(&drawn.node, &drawn.atomic, &drawn.model.geometry, NULL, 1,
                                            drawn.source, drawn.entry);
    CHECK(!captured && excluded == 1);

    // Multi-mesh model containing one populated mesh and one empty mesh must be rejected and excluded.
    drawn.header.numMeshes = 2;
    instance->numMeshes = 2;
    meshes[0].material = &drawn.material;
    meshes[0].firstIndex = 0;
    meshes[0].numIndices = 3;
    meshes[0].primitive = GPU_TRIANGLES;
    meshes[1].material = &drawn.material;
    meshes[1].firstIndex = 3;
    meshes[1].numIndices = 0;
    meshes[1].primitive = GPU_TRIANGLES;
    excluded = 0;
    wanted = true;
    PortPipeInternal::CaptureAtomicGeoCache(&drawn.node, &drawn.atomic, &drawn.model.geometry, NULL, 1,
                                            drawn.source, drawn.entry);
    CHECK(!captured && excluded == 1);

    // Mixed primitive types across meshes are rejected by shared validation before queuing.
    meshes[1].numIndices = 3;
    meshes[1].primitive = GPU_TRIANGLE_STRIP;
    excluded = 0;
    wanted = true;
    PortPipeInternal::CaptureAtomicGeoCache(&drawn.node, &drawn.atomic, &drawn.model.geometry, NULL, 1,
                                            drawn.source, drawn.entry);
    CHECK(!captured && excluded == 1);

    // Valid two-mesh model captures cleanly and reconstructs through PortGeoCacheBuildAtomic.
    meshes[1].primitive = GPU_TRIANGLES;
    excluded = 0;
    wanted = true;
    PortPipeInternal::CaptureAtomicGeoCache(&drawn.node, &drawn.atomic, &drawn.model.geometry, NULL, 1,
                                            drawn.source, drawn.entry);
    CHECK(captured && excluded == 0);
    if (captured) {
        entryBytes = (uint32_t)captured->Size();
        entryCrc = TexCache::Crc32(0, captured->Data(), entryBytes);
        CHECK(Build(captured->Data()) == PORT_GEOCACHE_BUILT && builtAtomic);
        if (builtAtomic)
            Drop();
        delete captured;
        captured = NULL;
    }

    // Crafted cache entry containing an empty mesh group is rejected by the loader without leaks.
    GeoCache::EntryInfo emptyInfo;
    memset(&emptyInfo, 0, sizeof(emptyInfo));
    emptyInfo.vertexCount = 6;
    emptyInfo.vertexStride = 32;
    emptyInfo.indexCount = 3;
    emptyInfo.sphere[3] = 1.0f;
    GeoCache::Group emptyGroups[2];
    memset(emptyGroups, 0, sizeof(emptyGroups));
    emptyGroups[0].firstIndex = 0;
    emptyGroups[0].indexCount = 3;
    emptyGroups[0].color[3] = 255;
    emptyGroups[1].firstIndex = 3;
    emptyGroups[1].indexCount = 0;
    emptyGroups[1].color[3] = 255;
    TexCache::Buffer crafted;
    CHECK(GeoCache::BuildEntry(emptyInfo, emptyGroups, 2, NULL, 0, 0, drawn.vertices, drawn.indices, &crafted) ==
          GeoCache::REASON_OK);
    entryBytes = (uint32_t)crafted.Size();
    entryCrc = TexCache::Crc32(0, crafted.Data(), entryBytes);
    CHECK(Build(crafted.Data()) == PORT_GEOCACHE_DAMAGED && !builtAtomic && liveBlocks == 0);
}

}  // namespace

int main()
{
    CCustomBuildingDNPipeline::ms_extraVertColourPluginOffset = offsetof(GeometryWithEffects, night);
    CModelInfo::Initialise();
    TexCache::Buffer entry;
    CHECK(MakeEntry(&entry));
    entryBytes = (uint32_t)entry.Size();
    entryCrc = TexCache::Crc32(0, entry.Data(), entryBytes);

    CHECK(Build(entry.Data()) == PORT_GEOCACHE_BUILT && builtAtomic);
    int needed = allocations;
    CHECK(needed > GROUPS && optionalRequests == 0);
    Drop();
    CHECK(liveBlocks == 0);

    // Whichever allocation fails, alone or with all that follow, the entry is sound and nothing stays behind
    for (int once = 0; once < 2; once++) {
        failOnce = once != 0;
        for (failFrom = 1; failFrom <= needed; failFrom++) {
            CHECK(Build(entry.Data()) == PORT_GEOCACHE_NO_MEMORY && !builtAtomic);
            CHECK(liveBlocks == 0);
        }
    }

    // Runtime stream-in skips software CRC32 hashing when header, counts, and bounds are valid.
    failFrom = 0;
    entryCrc ^= 0x12345678u;
    CHECK(Build(entry.Data()) == PORT_GEOCACHE_BUILT && builtAtomic);
    Drop();
    CHECK(liveBlocks == 0);
    entryCrc ^= 0x12345678u;

    // Structural damage is rejected before anything is allocated, also when memory is short.
    for (failFrom = 0; failFrom < 2; failFrom++) {
        entry.Data()[0] ^= 1;
        CHECK(Build(entry.Data()) == PORT_GEOCACHE_DAMAGED && allocations == 0);
        entry.Data()[0] ^= 1;
        entry.Data()[20] ^= 1;
        CHECK(Build(entry.Data()) == PORT_GEOCACHE_DAMAGED && allocations == 0);
        entry.Data()[20] ^= 1;
        entryBytes--;
        CHECK(Build(entry.Data()) == PORT_GEOCACHE_DAMAGED && allocations == 0);
        entryBytes++;
    }

    failFrom = 0;
    CheckStoredStandIns();
    CheckCapturedTextures();
    CheckNightColours();
    CheckEmptyMeshRejection();
    CHECK(liveBlocks == 0);

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all cached model build checks passed, %d allocations\n", needed);
    return 0;
}
