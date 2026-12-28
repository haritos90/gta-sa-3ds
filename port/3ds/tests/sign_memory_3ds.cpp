// Host test of road signs and number plates that find no memory for their text:
// - RenderWare's own objects, on a device whose texture memory the test sets
// - each allocation of a sign and of a plate fails once
#include "Core/FileLoader.h"
#include "Core/Timer.h"
#include "ModelInfo/ModelInfo.h"
#include "ModelInfo/VehicleModelInfo.h"
#include "Renderer/2DEffect.h"
#include "Renderer/CustomCarPlateMgr.h"
#include "Renderer/CustomRoadsignMgr.h"
#include "Vehicles/Vehicle.h"

#include "memory_3ds.h"
#include "raster_texels_3ds.h"
#include "texture_retry_3ds.h"

#include <rpworld.h>
#include <rwcore.h>

#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// RenderWare's modules, opened here without an engine
extern "C" {
void *RwEngineInstance;
RwBool _rwMemoryOpen(const RwMemoryFunctions *functions);
RwBool _rwPluginRegistryOpen(void);
RwBool _rwStringOpen(void);
void *_rwVectorOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwMatrixOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwFrameOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwRasterOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwTextureOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpMaterialOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpGeometryOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpClumpOpen(void *instance, RwInt32 offset, RwInt32 size);

// What the linked units name and this test never reaches
RwInt32 _rxPipelineGlobalsOffset;
RpWorld *RpAtomicGetWorld(const RpAtomic *) { return NULL; }
RxPipeline *RxPipelineExecute(RxPipeline *, void *, RwBool) { return NULL; }
RwBool _rwDeviceSystemRequest(RwDevice *, RwInt32, void *, void *, RwInt32) { return FALSE; }
RwUInt32 _rwGetNumEngineInstances(void) { return 0; }
void _rwPipeInitForCamera(const RwCamera *) {}
RwBool _rwpathisabsolute(const RwChar *) { return TRUE; }
}

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const int MODULE_BYTES = 8192;
const int MODULES = 16;
RwUInt64 engineMemory[MODULE_BYTES * MODULES / sizeof(RwUInt64)];

// Allocations of one object, and the one that fails; 0 fails none
int allocations;
int failAt;
// Allocations after the failed one fail too
bool failOn;
std::map<void *, size_t> live;

bool Refused()
{
    allocations++;
    return failAt && (failOn ? allocations >= failAt : allocations == failAt);
}

void *Keep(void *memory, size_t bytes)
{
    live[memory] = bytes;
    return memory;
}

void *Malloc(size_t bytes, RwUInt32) { return Refused() ? NULL : Keep(malloc(bytes), bytes); }
void *Calloc(size_t count, size_t bytes, RwUInt32)
{
    return Refused() ? NULL : Keep(calloc(count, bytes), count * bytes);
}
void Free(void *memory)
{
    CHECK(live.erase(memory) == 1);
    free(memory);
}
void *Realloc(void *memory, size_t bytes, RwUInt32)
{
    if (Refused())
        return NULL;
    live.erase(memory);
    return Keep(realloc(memory, bytes), bytes);
}

// The texture pool, and what each raster holds of it
size_t poolFree;
// The pool reports room that no texture gets, as when it is in pieces
bool poolBroken;
int rastersAsked;
std::map<RwRaster *, size_t> storage;
bool suppressTextureDegrade;

RwBool RasterCreate(void *, void *out, RwInt32 flags)
{
    RwRaster *raster = (RwRaster *)out;
    rastersAsked++;
    raster->cType = (RwUInt8)(flags & rwRASTERTYPEMASK);
    raster->cFormat = (RwUInt8)((flags & rwRASTERFORMATMASK) >> 8);
    raster->depth = 32;
    raster->stride = raster->width * 4;
    size_t bytes = (size_t)raster->width * raster->height * 2;
    bool stored = bytes <= poolFree && !poolBroken;
    // As the console: a texture without memory is made all the same, unless its caller asks not to
    if (!stored && suppressTextureDegrade)
        return FALSE;
    if (stored)
        poolFree -= bytes;
    storage[raster] = stored ? bytes : 0;
    return TRUE;
}

RwBool RasterDestroy(void *, void *in, RwInt32)
{
    RwRaster *raster = (RwRaster *)in;
    if (raster->cpPixels)
        RwFree(raster->cpPixels);
    poolFree += storage[raster];
    storage.erase(raster);
    return TRUE;
}

RwBool RasterLock(void *out, void *in, RwInt32)
{
    RwRaster *raster = (RwRaster *)in;
    raster->cpPixels = (RwUInt8 *)RwMalloc(raster->stride * raster->height, 0);
    *(RwUInt8 **)out = raster->cpPixels;
    if (raster->cpPixels)
        memset(raster->cpPixels, 0, raster->stride * raster->height);
    return raster->cpPixels != NULL;
}

RwBool RasterUnlock(void *, void *in, RwInt32)
{
    RwRaster *raster = (RwRaster *)in;
    RwFree(raster->cpPixels);
    raster->cpPixels = NULL;
    return TRUE;
}

RwBool TextureSetRaster(void *texture, void *raster, RwInt32)
{
    ((RwTexture *)texture)->raster = (RwRaster *)raster;
    return TRUE;
}

RwBool Nothing(void *, void *, RwInt32) { return TRUE; }

void OpenRenderWare()
{
    RwGlobals *globals = (RwGlobals *)engineMemory;
    RwEngineInstance = globals;
    // Every object is an allocation of its own, so that each one can fail and none stays unseen.
    globals->memoryAlloc = [](RwFreeList *list, RwUInt32 hint) { return RwMalloc(list->entrySize, hint); };
    globals->memoryFree = [](RwFreeList *list, void *memory) { RwFree(memory); return list; };
    for (size_t i = 0; i < sizeof(globals->stdFunc) / sizeof(globals->stdFunc[0]); i++)
        globals->stdFunc[i] = Nothing;
    globals->stdFunc[rwSTANDARDRASTERCREATE] = RasterCreate;
    globals->stdFunc[rwSTANDARDRASTERDESTROY] = RasterDestroy;
    globals->stdFunc[rwSTANDARDRASTERLOCK] = RasterLock;
    globals->stdFunc[rwSTANDARDRASTERUNLOCK] = RasterUnlock;
    globals->stdFunc[rwSTANDARDTEXTURESETRASTER] = TextureSetRaster;
    RwMemoryFunctions functions = {Malloc, Free, Realloc, Calloc};
    CHECK(_rwMemoryOpen(&functions));
    CHECK(_rwPluginRegistryOpen());
    CHECK(_rwStringOpen());
    void *(*const modules[])(void *, RwInt32, RwInt32) = {
        _rwVectorOpen, _rwMatrixOpen, _rwFrameOpen, _rwRasterOpen, _rwTextureOpen,
        _rpMaterialOpen, _rpMeshOpen, _rpGeometryOpen, _rpClumpOpen};
    for (size_t i = 0; i < sizeof(modules) / sizeof(modules[0]); i++)
        CHECK(modules[i](globals, (RwInt32)(i + 1) * MODULE_BYTES, MODULE_BYTES));
}

RwTexDictionary *fonts;
char *customText;
int randomNumbers;
C2dEffect *modelEffect;

}  // namespace

// The game's parts that the signs and plates name
void CTxdStore::PushCurrentTxd() {}
void CTxdStore::PopCurrentTxd() {}
void CTxdStore::SetCurrentTxd(int32) { RwTexDictionarySetCurrent(fonts); }
int32 CTxdStore::FindTxdSlot(const char *) { return -1; }
void CTxdStore::RemoveTxd(int32) {}
int16 CWeather::WeatherRegion;
void CFileMgr::SetDir(const char *) {}
s_native CFileMgr::OpenFile(const char *, const char *) { return 0; }
int CFileMgr::CloseFile(s_native) { return 0; }
char *CFileLoader::LoadLine(s_native) { return NULL; }
bool8 RpGeometryReplaceOldMaterialWithNewMaterial(RpGeometry *, RpMaterial *, RpMaterial *) { return FALSE; }
extern "C" int gtasa_rand(void) { return randomNumbers++ * 4099 % 32768; }
UInt32 CTimer::m_FrameCounter;
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
void CEntity::ProcessLightsForEntity() {}
void CVehicle::CalculateLightingFromCollision() {}
void CVehicle::PreRenderDriverAndPassengers() {}
C2dEffect *CBaseModelInfo::Get2dEffect(int32) { return modelEffect; }
void CBaseModelInfo::Add2dEffect(C2dEffect *pEffect)
{
    modelEffect = pEffect;
    m_num2dEffects = 1;
}
char *CVehicleModelInfo::GetCustomCarPlateText() { return customText; }
void CVehicleModelInfo::SetCustomCarPlateText(char *pText) { customText = pText; }
size_t PortMemoryTexturePoolFree() { return poolFree; }

// The game's own code, cut out of its files
#include "raster_source.inc"
#include "effect_source.inc"
#include "entity_source.inc"
#include "vehicle_source.inc"

namespace {

const size_t MANY = 1 << 20;
const size_t LINE_BYTES = 16 * ROADSIGN_CHAR_WIDTH * ROADSIGN_CHAR_HEIGHT * 2;

RwTexture *AddFont(const char *name)
{
    RwTexture *texture = RwTextureCreate(RwRasterCreate(32, 256, 32, rwRASTERTYPETEXTURE | rwRASTERFORMAT8888));
    RwTextureSetName(texture, name);
    RwTexDictionaryAddTexture(fonts, texture);
    return texture;
}

RpMaterial *HasTextCB(RpMaterial *material, void *data)
{
    RwTexture *texture = RpMaterialGetTexture(material);
    if (!texture || !RwTextureGetRaster(texture) || !storage[RwTextureGetRaster(texture)])
        *(bool *)data = false;
    return material;
}

// A sign that draws: every line has its texels and its mesh
bool DrawsText(RpAtomic *atomic, int lines)
{
    RpGeometry *geometry = RpAtomicGetGeometry(atomic);
    bool whole = true;
    RpGeometryForAllMaterials(geometry, HasTextCB, &whole);
    return whole && RpAtomicGetFrame(atomic) && geometry->mesh && geometry->mesh->numMeshes == lines;
}

void DestroySign(RpAtomic *atomic)
{
    RwFrame *frame = RpAtomicGetFrame(atomic);
    RpAtomicDestroy(atomic);
    RwFrameDestroy(frame);
}

RpAtomic *CreateSign(int lines)
{
    char text[4][17] = {"Los_Santos______", "San_Fierro______", "Las_Venturas____", "Angel_Pine______"};
    allocations = 0;
    return CCustomRoadsignMgr::CreateRoadsignAtomic(4.0f, 2.0f, lines, text[0], text[1], text[2], text[3], 16,
                                                    ROADSIGN_PAL_BLACK);
}

// Each allocation fails in turn, alone and together with those after it.
void TestSignAllocations()
{
    poolFree = MANY;
    for (int lines = 1; lines <= ROADSIGN_MAX_LINES; lines++) {
        failAt = 0;
        size_t before = live.size();
        RpAtomic *whole = CreateSign(lines);
        CHECK(whole && DrawsText(whole, lines));
        DestroySign(whole);
        CHECK(live.size() == before);
        CHECK(poolFree == MANY);
        int count = allocations;
        for (int on = 0; on < 2; on++) {
            for (failAt = 1; failAt <= count; failAt++) {
                failOn = on != 0;
                RpAtomic *atomic = CreateSign(lines);
                int failed = failAt;
                failAt = 0;
                if (atomic) {
                    CHECK(DrawsText(atomic, lines));
                    DestroySign(atomic);
                }
                failAt = failed;
                if (live.size() != before || poolFree != MANY) {
                    printf("FAIL allocation %d of a sign with %d lines: %d blocks and %d texture bytes stay\n", failAt,
                           lines, (int)(live.size() - before), (int)(MANY - poolFree));
                    failures++;
                    before = live.size();
                    poolFree = MANY;
                }
            }
        }
        failAt = 0;
    }
}

// Without texture memory for every line there is no sign, so nothing draws as a bar.
void TestSignWithoutTextureMemory()
{
    size_t before = live.size();
    for (int room = 0; room < 3; room++) {
        poolFree = room * LINE_BYTES;
        RpAtomic *atomic = CreateSign(3);
        CHECK(!atomic);
        CHECK(live.size() == before);
        CHECK(poolFree == room * LINE_BYTES);
    }
    poolFree = 3 * LINE_BYTES;
    RpAtomic *atomic = CreateSign(3);
    CHECK(atomic && DrawsText(atomic, 3));
    DestroySign(atomic);
}

// A sign gets its text when memory is back, without an attempt in every frame.
void TestSignRetry()
{
    char text[64];
    memset(text, 'A', sizeof(text));
    C2dEffect effect;
    memset((void *)&effect, 0, sizeof(effect));
    effect.m_type = ET_ROADSIGN;
    effect.m_posn = CVector(10.0f, 20.0f, 30.0f);
    effect.attr.rs.width = 4.0f;
    effect.attr.rs.height = 2.0f;
    effect.attr.rs.rsFlags.nNumLines = 2;
    effect.attr.rs.textTabPtr = text;
    static RwUInt64 modelMemory[1024];
    CBaseModelInfo *model = (CBaseModelInfo *)modelMemory;
    model->Add2dEffect(&effect);

    CTimer::m_FrameCounter = 100000;
    poolFree = 0;
    CHECK(!CreateRoadsignText(&effect));
    CHECK(!effect.attr.rs.m_rsAtomic);
    rastersAsked = 0;
    for (int frame = 0; frame < 300; frame++, CTimer::m_FrameCounter++)
        RetryRoadsignText(model);
    CHECK(rastersAsked == 0);

    // Room that is there and still gives no texture: ten attempts in 300 frames
    poolFree = MANY;
    poolBroken = true;
    for (int frame = 0; frame < 300; frame++, CTimer::m_FrameCounter++)
        RetryRoadsignText(model);
    CHECK(rastersAsked > 0 && rastersAsked <= 10);
    CHECK(!effect.attr.rs.m_rsAtomic);

    poolBroken = false;
    int frames = 0;
    for (; frames < 60 && !effect.attr.rs.m_rsAtomic; frames++, CTimer::m_FrameCounter++)
        RetryRoadsignText(model);
    CHECK(frames <= 31);
    CHECK(effect.attr.rs.m_rsAtomic && DrawsText(effect.attr.rs.m_rsAtomic, 2));
    if (effect.attr.rs.m_rsAtomic) {
        CHECK(RwMatrixGetPos(RwFrameGetMatrix(RpAtomicGetFrame(effect.attr.rs.m_rsAtomic)))->z == 30.0f);
        rastersAsked = 0;
        CTimer::m_FrameCounter += 100;
        RetryRoadsignText(model);
        CHECK(rastersAsked == 0);
        DestroySign(effect.attr.rs.m_rsAtomic);
        effect.attr.rs.m_rsAtomic = NULL;
    }

    // A new game sets the frame counter back.
    poolBroken = true;
    CTimer::m_FrameCounter += 100;
    RetryRoadsignText(model);
    CHECK(!effect.attr.rs.m_rsAtomic);
    poolBroken = false;
    CTimer::m_FrameCounter = 1;
    RetryRoadsignText(model);
    CHECK(effect.attr.rs.m_rsAtomic);
    if (effect.attr.rs.m_rsAtomic)
        DestroySign(effect.attr.rs.m_rsAtomic);
    poolFree = MANY;
}

bool Stored(RwTexture *texture) { return texture && texture->raster && storage[texture->raster]; }

// A plate without texture memory is blank, and gets the text that it had from the start.
void TestPlateRetry()
{
    static RwUInt64 vehicleMemory[sizeof(CVehicle) / sizeof(RwUInt64) + 1];
    static RwUInt64 modelMemory[sizeof(CVehicleModelInfo) / sizeof(RwUInt64) + 1];
    CVehicle *vehicle = (CVehicle *)vehicleMemory;
    CVehicleModelInfo *model = (CVehicleModelInfo *)modelMemory;
    CModelInfo::SetModelInfo(0, model);
    size_t before = live.size();

    CTimer::m_FrameCounter = 200000;
    poolFree = 0;
    char ownText[] = "GTA 2026";
    customText = ownText;
    CHECK(vehicle->CustomCarPlate_TextureCreate(model));
    CHECK(!customText);
    int numbers = randomNumbers;
    CHECK(Stored(vehicle->GetCustomPlateTexture()));
    CHECK(vehicle->GetCustomPlateTexture() == CCustomCarPlateMgr::GetBlankPlateTexture());
    rastersAsked = 0;
    for (int frame = 0; frame < 300; frame++, CTimer::m_FrameCounter++)
        vehicle->CVehicle::PreRender();
    CHECK(rastersAsked == 0);

    poolFree = MANY;
    poolBroken = true;
    for (int frame = 0; frame < 300; frame++, CTimer::m_FrameCounter++)
        vehicle->CVehicle::PreRender();
    CHECK(rastersAsked > 0 && rastersAsked <= 10);
    poolBroken = false;
    CTimer::m_FrameCounter += GTASA_3DS_TEXTURE_RETRY_FRAMES;
    vehicle->CVehicle::PreRender();
    RwTexture *plate = vehicle->GetCustomPlateTexture();
    CHECK(Stored(plate) && plate != CCustomCarPlateMgr::GetBlankPlateTexture());
    CHECK(!strcmp(RwTextureGetName(plate), ownText));
    // The game's random numbers go on as if nothing had failed.
    CHECK(randomNumbers == numbers);
    vehicle->CustomCarPlate_TextureDestroy();
    CHECK(live.size() == before);
    CHECK(poolFree == MANY);

    // Each allocation of a plate fails in turn, including the fallback texture object itself.
    allocations = 0;
    customText = ownText;
    vehicle->CustomCarPlate_TextureCreate(model);
    int count = allocations;
    vehicle->CustomCarPlate_TextureDestroy();
    for (int on = 0; on < 2; on++) {
        for (int at = 1; at <= count; at++) {
            allocations = 0;
            failOn = on != 0;
            failAt = at;
            customText = ownText;
            vehicle->CustomCarPlate_TextureCreate(model);
            failAt = 0;
            CHECK(Stored(vehicle->GetCustomPlateTexture()));
            if (vehicle->GetCustomPlateTexture() == CCustomCarPlateMgr::GetBlankPlateTexture()) {
                CTimer::m_FrameCounter += GTASA_3DS_TEXTURE_RETRY_FRAMES;
                vehicle->CVehicle::PreRender();
                RwTexture *recovered = vehicle->GetCustomPlateTexture();
                CHECK(Stored(recovered) && recovered != CCustomCarPlateMgr::GetBlankPlateTexture());
                CHECK(!strcmp(RwTextureGetName(recovered), ownText));
            }
            vehicle->CustomCarPlate_TextureDestroy();
            CHECK(live.size() == before);
            CHECK(poolFree == MANY);
        }
    }
}

}  // namespace

int main()
{
    // Lines written before a crash are kept.
    setvbuf(stdout, NULL, _IONBF, 0);
    OpenRenderWare();
    fonts = RwTexDictionaryCreate();
    poolFree = MANY;
    AddFont("roadsignfont");
    AddFont("platecharset");
    AddFont("plateback1");
    AddFont("plateback2");
    AddFont("plateback3");
    CHECK(CCustomRoadsignMgr::Initialise());
    CHECK(CCustomCarPlateMgr::Initialise());

    TestSignWithoutTextureMemory();
    TestSignRetry();
    TestPlateRetry();
    TestSignAllocations();
    CCustomCarPlateMgr::Shutdown();
    CCustomRoadsignMgr::Shutdown();
    if (failures)
        return 1;
    printf("sign memory: all checks passed\n");
    return 0;
}
