// Host test of the clothes builder's own functions while memory is short:
// - they are cut out of ClothesBuilder.cpp, which needs the whole game to compile
// - the rescue behind the allocations is the real one, on a model heap
#include "Clothes/ClothesBuilder.h"
#include "Clothes/clothes.h"
#include "Core/Timer.h"
#include "Renderer/Streaming.h"

static_assert(sizeof(((CStreamingFile *)0)->m_name) == 64, "3DS streaming image path buffer must hold 64 bytes");

#include "heap_model_3ds.h"
#include "heap_rescue_3ds.h"
#include "memory_3ds.h"
#include "playercache_3ds.h"
#include "raster_texels_3ds.h"
#include "texture_retry_3ds.h"

#include <rphanim.h>
#include <rpskin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const size_t KIB = 1024;
// What each part of a model asks for, and what the copy for the outfit cache asks for
const size_t PART_BYTES = 8 * KIB;
const size_t COPY_BYTES = 40 * KIB;
const size_t TEXEL_BYTES = 64 * KIB;

// Parts whose memory was missing; the builder uses every one without a check
int missingParts;
int parts;
int lines;
int modelDoneAt;
int copyStartedAt;
int copyEvictions;
bool copyHadMemory;
bool saved;
bool entryStored;
bool outfitBuilt;
// What a locked raster asks for its texels
size_t lockBytes;

// The texture pool: free bytes, and files that nothing uses with the bytes of each
const size_t POOL_PLENTY = 4096 * KIB;
size_t poolFree;
int poolFiles;
size_t poolFileBytes;
int roomRequests;
int liveRasters;
// Room enough in total, but in pieces too small for a texture
bool poolInPieces;
// The stored outfit's texture, and the texels of the body and of the clothes that a build composes
const int STORED_SIDE = 64;
const int STORED_BYTES = STORED_SIDE * STORED_SIDE * 4;
const uint8 STORED_VALUE = 7;
const uint8 BODY_VALUE = 100;
const uint8 CLOTHES_VALUE = 200;
bool entryHasTextures;
int entryReads;

void Part()
{
    parts++;
    if (!PortMemoryMalloc(PART_BYTES, PORT_MEMORY_RETRIED))
        missingParts++;
}

// The objects that the builder passes on; their contents do not matter here
RpGeometry geometry;
RpAtomic atomic;
RpClump clump;
RpMaterial material;
RwFrame frame;
RwTexture texture;
RwTexture body;
RwTexture clothes;
RwTexture *dictionary[8];
int dictionaryCount;
RwTexDictionary *const playerTxd = (RwTexDictionary *)&dictionary;
RpHAnimAnimation animation;
RtAnimInterpolator interpolator;
RpHAnimHierarchy hierarchy;
char skinMemory[64];
RpSkin *const skin = (RpSkin *)skinMemory;
RwMatrix boneMatrix;

// The renderer's data of a raster, kept in a field that the builder does not read
struct RasterData {
    bool allocated;
    bool levelsDropped;
    bool substituted;
    size_t bytes;
};
RasterData *GetRasterData(RwRaster *pRaster) { return (RasterData *)pRaster->palette; }

}  // namespace

#include "raster_source.inc"

#define GETATOMICFROMCLUMP(clump) (&atomic)
#define CLAMP8(x) (((x) > 255 ? 255 : (x)) > 0 ? (255 < (x) ? (uint8)255 : (x)) : (uint8)0)
const char *torsoDffName = "torso";
const char *headDffName = "head";
const char *handsDffName = "hands";
const char *legsDffName = "legs";
const char *feetDffName = "feet";
const char *clothesTextureNames[CLOTHES_MAX_MODELS] = {"torso", "head", "torso", "legs", "feet",
                                                       "necklace", "watch", "glasses", "hat", "extra1"};
static RwTexture *RemoveTexturesCB(RwTexture *pTexture, void *)
{
    for (int i = 0; i < dictionaryCount; i++) {
        if (dictionary[i] == pTexture)
            dictionary[i--] = dictionary[--dictionaryCount];
    }
    RwRasterDestroy(pTexture->raster);
    return pTexture;
}
static void WorkOutRatios(CPedClothesDesc &, float &, float &, float &) {}

struct PlayerCacheKey
{
    uint32 cutscene;
};
struct PlayerCacheCapture
{
    PortPlayerModel *pModel;
    bool failed;
};
static bool PlayerCacheMakeKey(PlayerCacheKey &, RpClump *, CPedClothesDesc &, float, float, float, bool)
{
    return true;
}
static bool gOutfitFaulty;
struct ScopedRgba8Textures
{
    ~ScopedRgba8Textures() {}
};
void Port3dsGenerateMipmaps(RwRaster *) {}
static bool PlayerCacheUnpackGeometry(const PortPlayerModel *, RpMaterial **, RpGeometry **ppGeometry,
                                      RwMatrixWeights **ppWeights, uint32 **ppIndices)
{
    Part();
    *ppGeometry = &geometry;
    *ppWeights = NULL;
    *ppIndices = NULL;
    return true;
}
static uint8 *PlayerCachePackGeometry(RpGeometry *, RwMatrixWeights *, uint32 *, RpGeometry **, uint32_t &bytes)
{
    copyStartedAt = ++lines;
    int before = heapModel.evictions;
    uint8 *copy = (uint8 *)PortMemoryMalloc(COPY_BYTES, PORT_MEMORY_RETRIED);
    copyEvictions = heapModel.evictions - before;
    copyHadMemory = copy != NULL;
    bytes = COPY_BYTES;
    return copy;
}
static RwTexture *PlayerCacheCaptureCB(RwTexture *pTexture, void *pData)
{
    ((PlayerCacheCapture *)pData)->pModel->textureCount++;
    return pTexture;
}

const CPedClothesDesc *CClothesBuilder::ms_pOldClothesState;
bool CClothesBuilder::ms_ratiosHaveChanged;
bool CClothesBuilder::ms_geometryHasChanged;
bool CClothesBuilder::ms_textureHasChanged;

#include "clothes_memory_source.inc"

CPedClothesDesc::CPedClothesDesc() { memset(this, 0, sizeof(*this)); }
void CPedClothesDesc::SetModel(const char *, int32 modelType) { modelsKeyArray[modelType] = 1; }
void CClothesBuilder::LoadCdDirectory() {}
void CClothesBuilder::PreprocessClothesDesc(CPedClothesDesc &, bool) {}
void CClothesBuilder::ConstructTextures(RwTexDictionary *, uint32 *, float, float, float)
{
    outfitBuilt = true;
    Part();
    // The short memory checks count no locks of a build
    size_t cachedLockBytes = lockBytes;
    lockBytes = 0;
    RwTexture *pBuilt = CopyTexture(&body);
    PlaceTextureOnTopOfTexture(pBuilt, &clothes);
    lockBytes = cachedLockBytes;
    RwTextureSetName(pBuilt, "torso");
    RwTexDictionaryAddTexture(NULL, pBuilt);
}
void CClothesBuilder::ConstructGeometryArray(RpGeometry **ppGeometry, uint32 *, float, float, float)
{
    for (int32 i = 0; i < CLOTHES_MAX_MODELS; i++) {
        Part();
        ppGeometry[i] = &geometry;
    }
}
void CClothesBuilder::ConstructGeometryAndSkinArrays(RpHAnimHierarchy *, RpGeometry **ppGeometry,
                                                     RwMatrixWeights **ppWeights, uint32 **ppIndices, uint32,
                                                     RpGeometry **, RpMaterial **)
{
    Part();
    *ppGeometry = &geometry;
    *ppWeights = NULL;
    *ppIndices = NULL;
}
void CClothesBuilder::DestroySkinArrays(RwMatrixWeights *, uint32 *) {}
bool CStreaming::EvictUnusedFileForRescue(void *) { return HeapModelEvict(NULL); }
void CStreaming::MakeTexturePoolRoom(size_t bytes)
{
    roomRequests++;
    for (; poolFree < bytes && poolFiles; poolFiles--)
        poolFree += poolFileBytes;
}
size_t PortMemoryTexturePoolFree() { return poolFree; }
RwRaster *Port3dsCreateStoredRaster(RwInt32 width, RwInt32 height, RwInt32 depth, RwInt32 flags)
{
    RwRaster *pRaster = RwRasterCreate(width, height, depth, flags);
    if (Port3dsRasterWhole(pRaster))
        return pRaster;
    RwRasterDestroy(pRaster);
    return NULL;
}

PortPlayerModel *PortPlayerCacheLoad(const char *, const void *, size_t)
{
    entryReads++;
    if (!entryStored)
        return NULL;
    PortPlayerModel *model = (PortPlayerModel *)calloc(1, sizeof(PortPlayerModel));
    model->textureCount = entryHasTextures;
    strcpy(model->textures[0].name, "torso");
    model->textures[0].width = model->textures[0].height = STORED_SIDE;
    model->textures[0].packed = (uint8_t *)model;
    return model;
}
void PortPlayerCacheFree(PortPlayerModel *model) { free(model); }
void PortPlayerTexelsUnpack(PortPlayerTexels, const uint8_t *, size_t count, uint8_t *pixels)
{
    memset(pixels, STORED_VALUE, count * 4);
}
bool PortPlayerCacheSaveAsync(const char *, const char *, const void *, size_t, PortPlayerModel *, unsigned, uint32_t)
{
    saved = true;
    return true;
}
void PortPlayerCacheReport(const char *) {}
uint32_t PortPlayerCacheMicroseconds() { return 0; }

namespace {

int suspended;
// Locks that fail, as bits: the first lock of a function is bit 0
unsigned int refusedLocks;
int locks;

}  // namespace

uint32 CTimer::m_FrameCounter;
void CTimer::Suspend() { suspended++; }
void CTimer::Resume() { suspended--; }

extern "C" {
RpMaterial *RpMaterialCreate(void) { Part(); return &material; }
RwBool RpMaterialDestroy(RpMaterial *) { return TRUE; }
RpMaterial *RpMaterialSetTexture(RpMaterial *pMaterial, RwTexture *) { return pMaterial; }
RwBool RpGeometryDestroy(RpGeometry *) { return TRUE; }
RpSkin *RpSkinCreate(RwUInt32, RwUInt32, RwMatrixWeights *, RwUInt32 *, RwMatrix *) { Part(); return skin; }
RpGeometry *RpSkinGeometrySetSkin(RpGeometry *pGeometry, RpSkin *) { return pGeometry; }
RpSkin *RpSkinGeometryGetSkin(RpGeometry *) { return skin; }
RwUInt32 RpSkinGetNumBones(RpSkin *) { return 1; }
const RwMatrix *RpSkinGetSkinToBoneMatrices(RpSkin *) { return &boneMatrix; }
RpAtomic *RpSkinAtomicSetHAnimHierarchy(RpAtomic *pAtomic, RpHAnimHierarchy *) { return pAtomic; }
RpHAnimHierarchy *RpSkinAtomicGetHAnimHierarchy(const RpAtomic *) { return &hierarchy; }
RpAtomic *RpSkinAtomicSetType(RpAtomic *pAtomic, RpSkinType) { return pAtomic; }
RpHAnimHierarchy *RpHAnimHierarchyCreateFromHierarchy(RpHAnimHierarchy *, RpHAnimHierarchyFlag, RwInt32)
{
    Part();
    return &hierarchy;
}
RwBool RpHAnimFrameSetHierarchy(RwFrame *, RpHAnimHierarchy *) { return TRUE; }
RwFrame *RwFrameCreate(void) { Part(); return &frame; }
RwFrame *RwFrameAddChild(RwFrame *pParent, RwFrame *) { return pParent; }
RpAtomic *RpAtomicCreate(void) { Part(); return &atomic; }
RpAtomic *RpAtomicSetGeometry(RpAtomic *pAtomic, RpGeometry *, RwUInt32) { return pAtomic; }
RpAtomic *RpAtomicSetFrame(RpAtomic *pAtomic, RwFrame *) { return pAtomic; }
RpClump *RpClumpCreate(void) { Part(); return &clump; }
RpClump *RpClumpAddAtomic(RpClump *pClump, RpAtomic *)
{
    modelDoneAt = ++lines;
    return pClump;
}
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *, const RwChar *pName)
{
    for (int i = 0; i < dictionaryCount; i++) {
        if (strcmp(dictionary[i]->name, pName) == 0)
            return dictionary[i];
    }
    return &texture;
}
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *pDictionary, RwTextureCallBack callback,
                                                     void *pData)
{
    for (int i = dictionaryCount - 1; i >= 0; i--)
        callback(dictionary[i], pData);
    return pDictionary;
}
RwTexDictionary *RwTexDictionarySetCurrent(RwTexDictionary *pDictionary) { return pDictionary; }

// A raster's texels lie behind its cpPixels all the time; a failed lock gives no address
RwUInt8 *RwRasterLock(RwRaster *pRaster, RwUInt8, RwInt32)
{
    if (lockBytes && !PortMemoryMalloc(lockBytes, PORT_MEMORY_RETRIED))
        return NULL;
    return refusedLocks & 1u << locks++ ? NULL : pRaster->cpPixels;
}
RwBool RwRasterDestroy(RwRaster *pRaster)
{
    poolFree += GetRasterData(pRaster)->bytes;
    free(pRaster->palette);
    liveRasters--;
    free(pRaster->cpPixels);
    free(pRaster);
    return TRUE;
}
RwTexture *RwTextureSetRaster(RwTexture *pTexture, RwRaster *pRaster)
{
    pTexture->raster = pRaster;
    return pTexture;
}
RwTexture *RwTextureSetName(RwTexture *pTexture, const RwChar *pName)
{
    strcpy(pTexture->name, pName);
    return pTexture;
}
RwTexture *RwTextureSetMaskName(RwTexture *pTexture, const RwChar *) { return pTexture; }
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *, RwTexture *pTexture)
{
    dictionary[dictionaryCount++] = pTexture;
    return pTexture;
}
RwRaster *RwRasterUnlock(RwRaster *pRaster) { return pRaster; }
// Without pool room a raster has no storage, and can still be locked
RwRaster *RwRasterCreate(RwInt32 width, RwInt32 height, RwInt32 depth, RwInt32)
{
    size_t bytes = (size_t)width * height * 4;
    bool stored = !poolInPieces && poolFree >= bytes;
    RwRaster *pRaster = (RwRaster *)calloc(1, sizeof(RwRaster));
    pRaster->width = width;
    pRaster->height = height;
    pRaster->depth = depth;
    pRaster->stride = width * 4;
    pRaster->palette = (RwUInt8 *)calloc(1, sizeof(RasterData));
    GetRasterData(pRaster)->allocated = stored;
    GetRasterData(pRaster)->bytes = stored ? bytes : 0;
    poolFree -= GetRasterData(pRaster)->bytes;
    liveRasters++;
    pRaster->cpPixels = (RwUInt8 *)calloc(width * height, 4);
    return pRaster;
}
RwTexture *RwTextureCreate(RwRaster *pRaster)
{
    Part();
    RwTexture *pTexture = (RwTexture *)calloc(1, sizeof(RwTexture));
    pTexture->raster = pRaster;
    return pTexture;
}
}

namespace {

// A raster with one value in every byte
RwRaster *Filled(int width, int height, uint8 value)
{
    RwRaster *pRaster = RwRasterCreate(width, height, 32, 0);
    memset(pRaster->cpPixels, value, width * height * 4);
    return pRaster;
}

void Reset(size_t freeBytes, int unusedFiles, size_t fileBytes, bool stored)
{
    poolInPieces = false;
    poolFree = POOL_PLENTY;
    body.raster = Filled(STORED_SIDE, STORED_SIDE, BODY_VALUE);
    clothes.raster = Filled(STORED_SIDE, STORED_SIDE, CLOTHES_VALUE);
    HeapModelReset(freeBytes, unusedFiles, fileBytes);
    missingParts = parts = lines = modelDoneAt = copyStartedAt = copyEvictions = 0;
    copyHadMemory = saved = outfitBuilt = false;
    lockBytes = TEXEL_BYTES;
    locks = 0;
    entryStored = stored;
    dictionaryCount = 0;
    poolFree = POOL_PLENTY;
    poolFiles = roomRequests = entryReads = liveRasters = 0;
    poolFileBytes = 0;
    entryHasTextures = true;
}

RpClump *Build()
{
    CPedClothesDesc clothes;
    return CClothesBuilder::CreateSkinnedClump(&clump, playerTxd, clothes, NULL, false);
}

// What a whole build and a whole load ask for
int buildParts;
int loadParts;

void TestEnoughMemory()
{
    Reset(4096 * KIB, 8, 64 * KIB, false);
    CHECK(Build() == &clump && missingParts == 0 && heapModel.evictions == 0);
    buildParts = parts;
    // The copy for the outfit cache comes after the model
    CHECK(saved && modelDoneAt && copyStartedAt > modelDoneAt);

    Reset(4096 * KIB, 8, 64 * KIB, true);
    CHECK(Build() == &clump && missingParts == 0 && heapModel.evictions == 0 && !copyStartedAt && !outfitBuilt);
    loadParts = parts;
    CHECK(buildParts > 20 && loadParts > 10);
}

void TestShortMemory()
{
    for (int stored = 0; stored < 2; stored++) {
        // A cached outfit asks for its texels first, and nothing frees a file for them
        size_t texels = stored ? TEXEL_BYTES : 0;
        size_t wanted = texels + (stored ? loadParts : buildParts) * PART_BYTES;
        // Unused files make room for every part, whichever is the first without memory
        for (size_t freeBytes = texels; freeBytes < wanted; freeBytes += PART_BYTES) {
            Reset(freeBytes, 100, 16 * KIB, stored);
            CHECK(Build() == &clump && missingParts == 0 && heapModel.reserveBytes != 0);
            int needed = (int)((wanted - freeBytes + 16 * KIB - 1) / (16 * KIB));
            CHECK(heapModel.evictions == needed);
            // The copy takes no file away, and the outfit is built again next time
            CHECK(copyEvictions == 0 && !copyHadMemory && !saved);
        }

        // Without such a file the reserve is used, and the copy does not take it
        Reset(wanted - 4 * PART_BYTES, 0, 0, stored);
        CHECK(Build() == &clump && missingParts == 0 && heapModel.reserveBytes == 0);
        Reset(wanted, 0, 0, stored);
        CHECK(Build() == &clump && missingParts == 0 && heapModel.reserveBytes != 0 && !saved);
    }

    // Without room for the texels the stored outfit is built again, instead of ending the game
    for (size_t freeBytes = 0; freeBytes < TEXEL_BYTES; freeBytes += PART_BYTES) {
        Reset(freeBytes, 100, 16 * KIB, true);
        CHECK(Build() == &clump && missingParts == 0 && outfitBuilt && heapModel.reserveBytes != 0);
        size_t wanted = buildParts * PART_BYTES - freeBytes;
        CHECK(heapModel.evictions == (int)((wanted + 16 * KIB - 1) / (16 * KIB)));
    }
}

// A texture with one value in every byte
RwTexture *Layer(int width, int height, uint8 value)
{
    return RwTextureCreate(Filled(width, height, value));
}

// A raster read without its largest level, or one that found no storage
void Reduce(RwRaster *pRaster, bool dropped)
{
    GetRasterData(pRaster)->levelsDropped = dropped;
    GetRasterData(pRaster)->allocated = dropped;
    GetRasterData(pRaster)->substituted = !dropped;
}

// A raster holding a reduced cached mip while awaiting full level-0 refill
void ReduceCachedMip(RwRaster *pRaster)
{
    GetRasterData(pRaster)->allocated = true;
    GetRasterData(pRaster)->levelsDropped = true;
    GetRasterData(pRaster)->substituted = true;
}

// Restore a reduced cached mip back to full level-0 status
void PromoteCachedMip(RwRaster *pRaster)
{
    GetRasterData(pRaster)->allocated = true;
    GetRasterData(pRaster)->levelsDropped = false;
    GetRasterData(pRaster)->substituted = false;
}

bool AllTexels(RwTexture *pLayer, uint8 value)
{
    RwRaster *pRaster = pLayer->raster;
    for (int i = 0; i < pRaster->width * pRaster->height * 4; i++) {
        if (pRaster->cpPixels[i] != value)
            return false;
    }
    return true;
}

// Runs one of the functions that change a texture with up to three others
void Apply(int function, RwTexture *pDest, RwTexture **pLayers)
{
    locks = 0;
    gOutfitFaulty = false;
    if (function == 0)
        CClothesBuilder::PlaceTextureOnTopOfTexture(pDest, pLayers[0]);
    else if (function == 1)
        CClothesBuilder::BlendTextures(pDest, pLayers[0], 0.5f, 0.5f, 0);
    else if (function == 2)
        CClothesBuilder::BlendTextures(pDest, pLayers[0], pLayers[1], 0.5f, 0.25f, 0.25f, 0);
    else
        CClothesBuilder::BlendTextures(pDest, pLayers[0], pLayers[1], 0.5f, 0.25f, 0.25f, 0, pLayers[2]);
    CHECK(suspended == 0);
}

void TestTextures()
{
    Reset(4096 * KIB, 0, 0, false);
    lockBytes = 0;
    static const int LAYERS[] = {1, 1, 2, 3};
    static const int SIZES[][2] = {{16, 8}, {8, 16}, {4, 8}, {8, 4}, {16, 4}, {32, 32}, {1, 1}};
    for (int function = 0; function < 4; function++) {
        RwTexture *same[3] = {Layer(8, 8, 200), Layer(8, 8, 200), Layer(8, 8, 200)};
        RwTexture *pDest = Layer(8, 8, 100);
        Apply(function, pDest, same);
        CHECK(!AllTexels(pDest, 100) && locks == LAYERS[function] + 1 && !gOutfitFaulty);

        // Every single lock, and every group of them
        for (refusedLocks = 1; refusedLocks < 1u << (LAYERS[function] + 1); refusedLocks++) {
            pDest = Layer(8, 8, 100);
            Apply(function, pDest, same);
            CHECK(AllTexels(pDest, 100) && gOutfitFaulty);
        }
        refusedLocks = 0;

        // Each layer in turn has another size
        for (int layer = 0; layer < LAYERS[function]; layer++) {
            for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++) {
                RwTexture *layers[3] = {same[0], same[1], same[2]};
                layers[layer] = Layer(SIZES[i][0], SIZES[i][1], 200);
                pDest = Layer(8, 8, 100);
                Apply(function, pDest, layers);
                CHECK(AllTexels(pDest, 100) && gOutfitFaulty);
            }
        }

        // Each layer in turn, then the texture itself, lost its largest level or has no storage
        for (int layer = 0; layer <= LAYERS[function]; layer++) {
            for (int dropped = 0; dropped < 2; dropped++) {
                RwTexture *layers[4] = {same[0], same[1], same[2], NULL};
                layers[layer] = Layer(8, 8, 200);
                pDest = layer == LAYERS[function] ? layers[layer] : Layer(8, 8, 100);
                Reduce(layers[layer]->raster, dropped);
                Apply(function, pDest, layers);
                CHECK(gOutfitFaulty);
            }
        }
    }

    for (refusedLocks = 0; refusedLocks < 4; refusedLocks++) {
        locks = 0;
        gOutfitFaulty = false;
        RwTexture *pCopy = CClothesBuilder::CopyTexture(Layer(8, 8, 200));
        CHECK(pCopy && AllTexels(pCopy, refusedLocks ? 0 : 200) && gOutfitFaulty == (refusedLocks != 0));
    }
    refusedLocks = 0;
}

// The outfit's texture shows the stored texels
bool StoredTexelsShown()
{
    return dictionaryCount == 1 && Port3dsRasterWhole(dictionary[0]->raster) && AllTexels(dictionary[0], STORED_VALUE);
}

void Frames(int count)
{
    for (int i = 0; i < count; i++) {
        CTimer::m_FrameCounter++;
        CClothesBuilder::LoadWaitingTextures(playerTxd);
    }
}

// Puts a cached outfit on while the texture pool has these bytes
void PutOnCached(size_t poolBytes)
{
    Reset(4096 * KIB, 0, 0, true);
    lockBytes = 0;
    poolFree = poolBytes;
    CHECK(Build() == &clump && entryReads == 1);
}

void TestTextureRoom()
{
    // With room the entry's texels are shown, and nothing waits
    PutOnCached(POOL_PLENTY);
    CHECK(StoredTexelsShown() && !outfitBuilt);
    Frames(1000);
    CHECK(entryReads == 1 && roomRequests == 1);

    // Files that nothing uses make the room
    Reset(4096 * KIB, 0, 0, true);
    lockBytes = 0;
    poolFree = 0;
    poolFiles = 8;
    poolFileBytes = STORED_BYTES;
    CHECK(Build() == &clump && StoredTexelsShown() && !outfitBuilt && poolFiles > 0);

    // Without room the outfit does not count as loaded, and its entry is not replaced
    PutOnCached(0);
    CHECK(outfitBuilt && !saved && !StoredTexelsShown());
    // The card is not read while there is no room, and room is asked for once in 300 frames
    roomRequests = 0;
    Frames(3000);
    CHECK(entryReads == 1 && roomRequests >= 10 && roomRequests <= 11 && !StoredTexelsShown());
    // Another player model's textures are left alone
    poolFree = POOL_PLENTY;
    for (int i = 0; i < 1000; i++) {
        CTimer::m_FrameCounter++;
        CClothesBuilder::LoadWaitingTextures(NULL);
    }
    CHECK(entryReads == 1);
    // With room the texels are there in time, once, and the old raster is gone
    Frames(300);
    CHECK(StoredTexelsShown() && entryReads == 2 && poolFree == POOL_PLENTY - STORED_BYTES);
    CHECK(liveRasters == 1 && suspended == 0);
    Frames(3000);
    CHECK(entryReads == 2);

    // Room that comes soon is used soon
    PutOnCached(0);
    Frames(20);
    poolFree = POOL_PLENTY;
    Frames(10);
    CHECK(StoredTexelsShown() && entryReads == 2);

    // Room in pieces ends the reads after a few
    PutOnCached(0);
    poolFree = POOL_PLENTY;
    poolInPieces = true;
    Frames(10000);
    CHECK(entryReads == 5 && !StoredTexelsShown() && suspended == 0);

    // The build found room for its own textures, so nothing waits, and the entry stays
    Reset(4096 * KIB, 0, 0, true);
    lockBytes = 0;
    body.raster = Filled(STORED_SIDE / 2, STORED_SIDE / 2, BODY_VALUE);
    clothes.raster = Filled(STORED_SIDE / 2, STORED_SIDE / 2, CLOTHES_VALUE);
    poolFree = STORED_BYTES - 1;
    CHECK(Build() == &clump && outfitBuilt && !saved);
    poolFree = POOL_PLENTY;
    Frames(3000);
    CHECK(entryReads == 1);

    // Another outfit ends the wait for the one before
    PutOnCached(0);
    entryStored = false;
    poolFree = POOL_PLENTY;
    CHECK(Build() == &clump && saved);
    Frames(3000);
    CHECK(entryReads == 2);

    // An entry without textures is built and replaced, and nothing waits for it
    Reset(4096 * KIB, 0, 0, true);
    lockBytes = 0;
    entryHasTextures = false;
    CHECK(Build() == &clump && outfitBuilt && saved);
    Frames(3000);
    CHECK(entryReads == 1);
}

// Builds an outfit that is not in the cache; true when it was stored
bool BuiltAndStored()
{
    locks = 0;
    saved = outfitBuilt = false;
    dictionaryCount = 0;
    CHECK(Build() == &clump && outfitBuilt && dictionaryCount == 1);
    return saved;
}

void ResetOutfit()
{
    Reset(4096 * KIB, 0, 0, false);
    lockBytes = 0;
}

void TestFaultyOutfit()
{
    // An outfit without a fault is stored
    ResetOutfit();
    CHECK(BuiltAndStored() && AllTexels(dictionary[0], CLOTHES_VALUE));

    // Clothes of another size are left out, and the outfit is not stored
    ResetOutfit();
    clothes.raster = Filled(STORED_SIDE / 2, STORED_SIDE / 2, CLOTHES_VALUE);
    CHECK(!BuiltAndStored() && AllTexels(dictionary[0], BODY_VALUE));
    // The next outfit without a fault is stored again
    clothes.raster = Filled(STORED_SIDE, STORED_SIDE, CLOTHES_VALUE);
    CHECK(BuiltAndStored());

    // A layer that lost its largest level or has no storage
    for (int layer = 0; layer < 2; layer++) {
        for (int dropped = 0; dropped < 2; dropped++) {
            ResetOutfit();
            Reduce(layer ? clothes.raster : body.raster, dropped);
            CHECK(!BuiltAndStored());
        }
    }

    // The outfit's own texture has no storage
    ResetOutfit();
    poolFree = 0;
    CHECK(!BuiltAndStored());

    // Any lock of the build fails
    for (int lock = 0; lock < 4; lock++) {
        ResetOutfit();
        refusedLocks = 1u << lock;
        CHECK(!BuiltAndStored());
    }
    refusedLocks = 0;
}

int FramesWithRebuild(int count, bool canRebuild)
{
    int rebuilds = 0;
    for (int i = 0; i < count; i++) {
        CTimer::m_FrameCounter++;
        if (CClothesBuilder::LoadWaitingTextures(playerTxd, canRebuild)) {
            rebuilds++;
            Build();
        }
    }
    return rebuilds;
}

void TestFaultyOutfitRetry()
{
    // A faulty uncached outfit waits while the pool lacks room, then rebuilds and caches once room returns.
    ResetOutfit();
    poolFree = 0;
    CHECK(!BuiltAndStored() && !Port3dsRasterWhole(dictionary[0]->raster));
    roomRequests = 0;
    CHECK(FramesWithRebuild(3000, true) == 0);
    CHECK(roomRequests >= 10 && roomRequests <= 11 && !saved);

    // Other texture dictionaries and non-rebuildable states do not trigger or consume attempts.
    poolFree = POOL_PLENTY;
    for (int i = 0; i < 600; i++) {
        CTimer::m_FrameCounter++;
        CHECK(!CClothesBuilder::LoadWaitingTextures(NULL, true));
    }
    CHECK(FramesWithRebuild(600, false) == 0 && !saved);

    // Once room is back and rebuilding is allowed, the outfit is built cleanly and stored once.
    CHECK(FramesWithRebuild(300, true) == 1);
    CHECK(saved && Port3dsRasterWhole(dictionary[0]->raster) && AllTexels(dictionary[0], CLOTHES_VALUE));
    CHECK(FramesWithRebuild(3000, true) == 0);

    // A permanent fault stops after four retry attempts.
    ResetOutfit();
    clothes.raster = Filled(STORED_SIDE / 2, STORED_SIDE / 2, CLOTHES_VALUE);
    CHECK(!BuiltAndStored());
    CHECK(FramesWithRebuild(10000, true) == 4 && !saved);
    CHECK(FramesWithRebuild(3000, true) == 0);

    // Fragmented pool room also stops after four retry attempts.
    ResetOutfit();
    poolFree = 0;
    CHECK(!BuiltAndStored());
    poolFree = POOL_PLENTY;
    poolInPieces = true;
    CHECK(FramesWithRebuild(10000, true) == 4 && !saved);
    poolInPieces = false;
    CHECK(FramesWithRebuild(3000, true) == 0);

    // Changing to a clean outfit cancels the pending retry.
    ResetOutfit();
    poolFree = 0;
    CHECK(!BuiltAndStored());
    poolFree = POOL_PLENTY;
    CHECK(BuiltAndStored());
    CHECK(FramesWithRebuild(3000, true) == 0);

    // A cached reduced-level texture is visible during composition, never saved to SD, and retries once promoted.
    ResetOutfit();
    ReduceCachedMip(clothes.raster);
    CHECK(!Port3dsRasterWhole(clothes.raster));
    CHECK(!BuiltAndStored() && AllTexels(dictionary[0], CLOTHES_VALUE));
    // A raster marked substituted alone is also rejected by Port3dsRasterWhole.
    ResetOutfit();
    GetRasterData(clothes.raster)->substituted = true;
    CHECK(!Port3dsRasterWhole(clothes.raster));
    CHECK(!BuiltAndStored());

    // An outfit built from a reduced cached mip stays unsaved while degraded, then saves once promoted to level 0.
    ResetOutfit();
    ReduceCachedMip(clothes.raster);
    poolFree = 0;
    CHECK(!BuiltAndStored());
    CHECK(FramesWithRebuild(600, true) == 0 && !saved);
    poolFree = POOL_PLENTY;
    PromoteCachedMip(clothes.raster);
    CHECK(Port3dsRasterWhole(clothes.raster));
    CHECK(FramesWithRebuild(300, true) == 1);
    CHECK(saved && Port3dsRasterWhole(dictionary[0]->raster) && AllTexels(dictionary[0], CLOTHES_VALUE));
    CHECK(FramesWithRebuild(3000, true) == 0);

    // If a reduced cached mip never recovers, outfit retries stop after four attempts without caching to SD.
    ResetOutfit();
    ReduceCachedMip(body.raster);
    CHECK(!BuiltAndStored());
    CHECK(FramesWithRebuild(10000, true) == 4 && !saved);
    CHECK(FramesWithRebuild(3000, true) == 0);

    // A frame counter reset after starting a new game does not stall the retry.
    ResetOutfit();
    CTimer::m_FrameCounter = 100000;
    poolFree = 0;
    CHECK(!BuiltAndStored());
    poolFree = POOL_PLENTY;
    CTimer::m_FrameCounter = 1;
    CHECK(CClothesBuilder::LoadWaitingTextures(playerTxd, true));
    Build();
    CHECK(saved && Port3dsRasterWhole(dictionary[0]->raster) && AllTexels(dictionary[0], CLOTHES_VALUE));
}

void TestNothingLeft()
{
    // The message is final for the process, so this comes last
    Reset(0, 0, 0, false);
    bool ended = false;
    try {
        for (int i = 0; i < 4; i++)
            Build();
    } catch (const HeapModelGameEnded &) {
        ended = true;
    }
    CHECK(ended && missingParts == 0 && heapModel.reserveBytes == 0);
}

}  // namespace

int main()
{
    interpolator.maxInterpKeyFrameSize = 1;
    hierarchy.currentAnim = &interpolator;
    TestEnoughMemory();
    TestShortMemory();
    TestTextures();
    TestTextureRoom();
    TestFaultyOutfit();
    TestFaultyOutfitRetry();
    TestNothingLeft();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all short memory clothes checks passed\n");
    return 0;
}
