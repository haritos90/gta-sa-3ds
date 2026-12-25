// Host test of the clothes builder's own functions while memory is short:
// - they are cut out of ClothesBuilder.cpp, which needs the whole game to compile
// - the rescue behind the allocations is the real one, on a model heap
#include "Clothes/ClothesBuilder.h"
#include "Clothes/clothes.h"
#include "Core/Timer.h"
#include "Renderer/Streaming.h"

#include "heap_model_3ds.h"
#include "heap_rescue_3ds.h"
#include "memory_3ds.h"
#include "playercache_3ds.h"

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
RpHAnimAnimation animation;
RtAnimInterpolator interpolator;
RpHAnimHierarchy hierarchy;
char skinMemory[64];
RpSkin *const skin = (RpSkin *)skinMemory;
RwMatrix boneMatrix;

}  // namespace

#define GETATOMICFROMCLUMP(clump) (&atomic)
#define CLAMP8(x) (((x) > 255 ? 255 : (x)) > 0 ? (255 < (x) ? (uint8)255 : (x)) : (uint8)0)
const char *torsoDffName = "torso";
const char *headDffName = "head";
const char *handsDffName = "hands";
const char *legsDffName = "legs";
const char *feetDffName = "feet";
const char *clothesTextureNames[CLOTHES_MAX_MODELS] = {"torso", "head", "torso", "legs", "feet",
                                                       "necklace", "watch", "glasses", "hat", "extra1"};
static RwTexture *RemoveTexturesCB(RwTexture *pTexture, void *) { return pTexture; }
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
struct ScopedRgba8Textures
{
    ~ScopedRgba8Textures() {}
};
static void Port3dsGenerateMipmaps(RwRaster *) {}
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

PortPlayerModel *PortPlayerCacheLoad(const char *, const void *, size_t)
{
    if (!entryStored)
        return NULL;
    PortPlayerModel *model = (PortPlayerModel *)calloc(1, sizeof(PortPlayerModel));
    model->textureCount = 1;
    model->textures[0].width = model->textures[0].height = 1;
    model->textures[0].packed = (uint8_t *)model;
    return model;
}
void PortPlayerCacheFree(PortPlayerModel *model) { free(model); }
void PortPlayerTexelsUnpack(PortPlayerTexels, const uint8_t *, size_t, uint8_t *) {}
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
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *, const RwChar *) { return &texture; }
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *pDictionary, RwTextureCallBack callback,
                                                     void *pData)
{
    callback(&texture, pData);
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
RwBool RwRasterDestroy(RwRaster *) { return TRUE; }
RwTexture *RwTextureSetName(RwTexture *pTexture, const RwChar *) { return pTexture; }
RwTexture *RwTextureSetMaskName(RwTexture *pTexture, const RwChar *) { return pTexture; }
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *, RwTexture *pTexture) { return pTexture; }
RwRaster *RwRasterUnlock(RwRaster *pRaster) { return pRaster; }
RwRaster *RwRasterCreate(RwInt32 width, RwInt32 height, RwInt32 depth, RwInt32)
{
    RwRaster *pRaster = (RwRaster *)calloc(1, sizeof(RwRaster));
    pRaster->width = width;
    pRaster->height = height;
    pRaster->depth = depth;
    pRaster->stride = width * 4;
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

void Reset(size_t freeBytes, int unusedFiles, size_t fileBytes, bool stored)
{
    HeapModelReset(freeBytes, unusedFiles, fileBytes);
    missingParts = parts = lines = modelDoneAt = copyStartedAt = copyEvictions = 0;
    copyHadMemory = saved = outfitBuilt = false;
    lockBytes = TEXEL_BYTES;
    locks = 0;
    entryStored = stored;
}

RpClump *Build()
{
    CPedClothesDesc clothes;
    return CClothesBuilder::CreateSkinnedClump(&clump, NULL, clothes, NULL, false);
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
    RwTexture *pLayer = RwTextureCreate(RwRasterCreate(width, height, 32, 0));
    memset(pLayer->raster->cpPixels, value, width * height * 4);
    return pLayer;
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
        CHECK(!AllTexels(pDest, 100) && locks == LAYERS[function] + 1);

        // Every single lock, and every group of them
        for (refusedLocks = 1; refusedLocks < 1u << (LAYERS[function] + 1); refusedLocks++) {
            pDest = Layer(8, 8, 100);
            Apply(function, pDest, same);
            CHECK(AllTexels(pDest, 100));
        }
        refusedLocks = 0;

        // Each layer in turn has another size
        for (int layer = 0; layer < LAYERS[function]; layer++) {
            for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++) {
                RwTexture *layers[3] = {same[0], same[1], same[2]};
                layers[layer] = Layer(SIZES[i][0], SIZES[i][1], 200);
                pDest = Layer(8, 8, 100);
                Apply(function, pDest, layers);
                CHECK(AllTexels(pDest, 100));
            }
        }
    }

    for (refusedLocks = 0; refusedLocks < 4; refusedLocks++) {
        locks = 0;
        RwTexture *pCopy = CClothesBuilder::CopyTexture(Layer(8, 8, 200));
        CHECK(pCopy && AllTexels(pCopy, refusedLocks ? 0 : 200));
    }
    refusedLocks = 0;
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
    TestNothingLeft();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all short memory clothes checks passed\n");
    return 0;
}
