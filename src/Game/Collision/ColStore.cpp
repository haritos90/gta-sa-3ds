#include <new>
#include "ColStore.h"
#include "ColAccel.h"
#include "ColModel.h"
#include "../Control/script.h"
#include "../Core/Camera.h"
#include "../Core/Entity.h"
#include "../Core/FileLoader.h"
#include "../Core/Game.h"
#include "../Core/Pools.h"
#include "../Core/QuadTree.h"
#include "../Core/Timer.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../FrontEnd/Frontend.h"
#include "../Maths/Vector2D.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Peds/Ped.h"
#include "../Peds/PlayerPed.h"
#include "../Peds/copped.h"
#include "../Renderer/Streaming.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Vehicle.h"

#include <string.h>
#ifdef PLATFORM_3DS
#include "update_stage_3ds.h"
#include "progress_screen_3ds.h"
#else
#define PORT_COLL_ALWAYS(stage)
#endif

// Android's strncasecmp, as the CRT's old name (General.h has strcasecmp)
#define strncasecmp strnicmp

// The numbers left bare in this file (#4452) are Android's literals too: a new slot's empty model range (Int16's
// highest first and lowest last, as IplStore.cpp's AddIplSlot has them) and the interior names' prefix lengths

// Android's order but for m_onlyBB, which the original has after ms_pColPool (965564)
bool CColStore::m_onlyBB;
CPool<ColDef, ColDef> *CColStore::ms_pColPool;
CQuadTreeNode *CColStore::ms_pQuadTree;

bool displayCollisionInMemory;
static CVector gCollisionPosn;
static bool gCheckCollisionPosn;
static int32 entityAreaCode;
#ifdef PLATFORM_3DS
static const int32 COL_MASK_WORDS = (NUM_COL_SLOTS + 31) / 32;
static uint32 gColLoadedMask[COL_MASK_WORDS];
static uint32 gColRequiredMask[COL_MASK_WORDS];
static uint32 gColPinnedMask[COL_MASK_WORDS];
static bool gColHystValid;
static float gColHystX;
static float gColHystY;
static int32 gColHystCurrArea;
static int32 gColHystPlayerArea;
static bool gColHystPendingUnloaded;
static bool gColDirty = true;
static uint32 gColLastLoadFrame;
static float gColLastLoadX;
static float gColLastLoadY;
static bool gColLastLoadCanSkipEnsure;

static inline void ColMaskSet(uint32 *mask, int32 index)
{
    mask[(uint32)index >> 5] |= (1u << ((uint32)index & 31u));
}

static inline void ColMaskClear(uint32 *mask, int32 index)
{
    mask[(uint32)index >> 5] &= ~(1u << ((uint32)index & 31u));
}

static inline void InvalidateColHysteresis()
{
    gColDirty = true;
    gColHystValid = false;
    gColLastLoadCanSkipEnsure = false;
}

static bool HasActiveMissionCleanupColEntity()
{
    cleanup_entity_struct *pMissionEntities = CTheScripts::MissionCleanUp.GetMissionEntities();
    for (int32 j = 0; j < NUM_MISSION_CLEANUP_ENTITIES; j++)
    {
        const uint8 type = pMissionEntities[j].Type;
        if (type == CLEANUP_CAR || type == CLEANUP_CHAR)
            return true;
    }
    return false;
}

void CColStore::MarkRequiredSlot(ColDef *pColDef)
{
    pColDef->required = true;
    ColMaskSet(gColRequiredMask, ms_pColPool->GetJustIndex(pColDef));
}
#endif

void CColStore::Initialise()
{
    CRect worldBB(-WORLD_HALF_SIZE, -WORLD_HALF_SIZE, WORLD_HALF_SIZE,
                  WORLD_HALF_SIZE);

    gCheckCollisionPosn = false;
#ifdef PLATFORM_3DS
    memset(gColLoadedMask, 0, sizeof(gColLoadedMask));
    memset(gColRequiredMask, 0, sizeof(gColRequiredMask));
    memset(gColPinnedMask, 0, sizeof(gColPinnedMask));
    InvalidateColHysteresis();
#endif
    if (ms_pColPool == NULL)
        ms_pColPool = new CPool<ColDef, ColDef>(NUM_COL_SLOTS, "CollisionFiles");

    AddColSlot("generic");

    ms_pQuadTree = new CQuadTreeNode(worldBB, COLSTORE_QUADTREE_DEPTH);
}

void CColStore::Shutdown()
{
    for (int32 i = 0; i < GetSize(); i++)
    {
        if (IsValidSlot(i))
            RemoveColSlot(i);
    }

    delete ms_pColPool;
    ms_pColPool = NULL;

    delete ms_pQuadTree;
    ms_pQuadTree = NULL;
#ifdef PLATFORM_3DS
    memset(gColLoadedMask, 0, sizeof(gColLoadedMask));
    memset(gColRequiredMask, 0, sizeof(gColRequiredMask));
    memset(gColPinnedMask, 0, sizeof(gColPinnedMask));
    InvalidateColHysteresis();
#endif
}

// Equivalent: the crack moved it, and only the forms it reassembled differ
int32 CColStore::AddColSlot(const char *pName)
{
    ColDef *pColDef = ms_pColPool->New();

    pColDef->loaded = false;
    pColDef->required = false;
    pColDef->inMemoryAlways = false;
    pColDef->interior = false;
    pColDef->bb.Init();
    pColDef->firstModel = 32767;
    pColDef->lastModel = -32768;
    pColDef->refCount = 0;

    if (!strcasecmp(pName, "procobj") || !strcasecmp(pName, "proc_int") || !strcasecmp(pName, "proc_int2"))
        pColDef->inMemoryAlways = true;

    if (!strncasecmp(pName, "int_la", 6) || !strncasecmp(pName, "int_sf", 6) || !strncasecmp(pName, "int_veg", 7) ||
        !strncasecmp(pName, "int_cont", 8) || !strncasecmp(pName, "gen_int1", 8) ||
        !strncasecmp(pName, "gen_int2", 8) || !strncasecmp(pName, "gen_int3", 8) ||
        !strncasecmp(pName, "gen_int4", 8) || !strncasecmp(pName, "gen_int5", 8) ||
        !strncasecmp(pName, "gen_intb", 8) || !strncasecmp(pName, "savehous", 8) || !strcasecmp(pName, "props") ||
        !strcasecmp(pName, "props2") || !strncasecmp(pName, "levelmap", 8) || !strncasecmp(pName, "stadint", 7))
        pColDef->interior = true;

    int32 index = ms_pColPool->GetJustIndex(pColDef);
#ifdef PLATFORM_3DS
    ColMaskClear(gColLoadedMask, index);
    ColMaskClear(gColRequiredMask, index);
    if (pColDef->inMemoryAlways)
        ColMaskSet(gColPinnedMask, index);
    else
        ColMaskClear(gColPinnedMask, index);
    InvalidateColHysteresis();
#endif
    return index;
}

// Equivalent: 4 bytes: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
void CColStore::RemoveColSlot(int32 index)
{
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    if (pColDef->loaded)
        RemoveCol(index);

#ifdef PLATFORM_3DS
    ColMaskClear(gColLoadedMask, index);
    ColMaskClear(gColRequiredMask, index);
    ColMaskClear(gColPinnedMask, index);
    InvalidateColHysteresis();
#endif
    ms_pQuadTree->DeleteItem(ms_pColPool->GetSlot(index));
    ms_pColPool->Delete(ms_pColPool->GetSlot(index));
}

int32 CColStore::FindColSlot(const char *pName)
{
    return -1;
}

void CColStore::LoadCol(int32 index, const char *pFilename)
{
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    CFileLoader::LoadCollisionFile(pFilename, index);
    pColDef->loaded = true;
#ifdef PLATFORM_3DS
    ColMaskSet(gColLoadedMask, index);
    InvalidateColHysteresis();
#endif
}

// Equivalent: 1 byte: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
bool CColStore::LoadCol(int32 index, uint8 *pBuffer, int32 size)
{
    PORT_COLL_ALWAYS(PORT_UPDATE_COLL_STORE);
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    {
        bool rt;

        if (pColDef->firstModel > pColDef->lastModel)
            rt = CFileLoader::LoadCollisionFileFirstTime(pBuffer, size, index);
        else
            rt = CFileLoader::LoadCollisionFile(pBuffer, size, index);

        if (rt)
        {
            pColDef->loaded = true;
#ifdef PLATFORM_3DS
            ColMaskSet(gColLoadedMask, index);
            InvalidateColHysteresis();
#endif
            return true;
        }
    }

    return false;
}

// Equivalent: 1 byte: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
void CColStore::RemoveCol(int32 index)
{
    PORT_COLL_ALWAYS(PORT_UPDATE_COLL_STORE);
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    pColDef->loaded = false;
#ifdef PLATFORM_3DS
    ColMaskClear(gColLoadedMask, index);
    InvalidateColHysteresis();
#endif

    for (int32 i = pColDef->firstModel; i <= pColDef->lastModel; i++)
    {
        CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(i);
        if (pModelInfo)
        {
            if (pModelInfo->HasColModel() && pModelInfo->DoesItOwnTheColModel())
            {
                CColModel &pColModel = pModelInfo->GetColModel();
                // GetLevel where Android reads m_level: this file has its copy (4102f0), and this is its only read
                if (pColModel.GetLevel() == index)
                    pColModel.RemoveCollisionVolumes();
            }
        }
    }
}

// Equivalent: 1 byte: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
void CColStore::AddRef(int32 index)
{
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    pColDef->refCount++;
#ifdef PLATFORM_3DS
    ColMaskSet(gColPinnedMask, index);
    InvalidateColHysteresis();
#endif
}

// Equivalent: 1 byte: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
void CColStore::RemoveRef(int32 index)
{
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    pColDef->refCount--;
#ifdef PLATFORM_3DS
    if (pColDef->refCount <= 0 && !pColDef->inMemoryAlways)
        ColMaskClear(gColPinnedMask, index);
    InvalidateColHysteresis();
#endif
}

// Equivalent: 1 byte: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
CRect &CColStore::GetBoundingBox(int32 index)
{
    ColDef *pColDef = ms_pColPool->GetSlot(index);
    return pColDef->bb;
}

// Equivalent: 1 byte: GetSlot gives cmp byte ptr [index + flags], where the original has [flags + index], a single byte of the SIB.
void CColStore::IncludeModelIndex(int32 index, int32 modelIndex)
{
    ColDef *pColDef = ms_pColPool->GetSlot(index);

    if (modelIndex < pColDef->firstModel)
        pColDef->firstModel = modelIndex;
    if (modelIndex > pColDef->lastModel)
        pColDef->lastModel = modelIndex;
}

void CColStore::AddCollisionNeededAtPosn(const CVector &posn)
{
    gCheckCollisionPosn = true;
    gCollisionPosn = posn;
#ifdef PLATFORM_3DS
    InvalidateColHysteresis();
#endif
}

void SetIfCollisionIsRequired(const CVector2D &posn, void *data)
{
    ColDef *pColDef = (ColDef *)data;

    if ((entityAreaCode != 0 || !pColDef->interior) && pColDef->bb.IsInside(posn))
#ifdef PLATFORM_3DS
        CColStore::MarkRequiredSlot(pColDef);
#else
        pColDef->required = true;
#endif
}

void SetIfInteriorCollisionIsRequired(const CVector2D &posn, void *data)
{
    ColDef *pColDef = (ColDef *)data;

    if (pColDef->interior && pColDef->bb.IsInside(posn))
#ifdef PLATFORM_3DS
        CColStore::MarkRequiredSlot(pColDef);
#else
        pColDef->required = true;
#endif
}

void SetIfCollisionIsRequiredReducedBB(const CVector2D &posn, void *data)
{
    ColDef *pColDef = (ColDef *)data;

    if (pColDef->bb.DoesIntersect(posn, COLDEF_OTHER_AREA_INSET) &&
        ((entityAreaCode != AREA_MAIN_MAP && pColDef->interior) ||
         (entityAreaCode == AREA_MAIN_MAP && !pColDef->interior)))
#ifdef PLATFORM_3DS
        CColStore::MarkRequiredSlot(pColDef);
#else
        pColDef->required = true;
#endif
}

// the crack moved it: the original reaches the CVector2D at esp + 0 with no displacement, cl with a zero one, so it's
// recorded as equivalent, and dual: VC10 gives Steam's 41b250.
// Each branch sets entityAreaCode itself, and the test reads it, as libGTASA's line table has it: the area code's
// assignments (lines 346 and 348) start their right-hand side at column 21, which under its tab indent is
// "entityAreaCode = " (its call on line 344 is at column 25, "CPlayerPed *pPlayer = "), and line 355's
// CGame::currArea is at column 30, after "if(entityAreaCode == CGame::". Android's source assigns areaCode.
void CColStore::SetCollisionRequired(const CVector &posn, int32 areaCode)
{
    if (areaCode == -1)
    {
        CPlayerPed *pPlayer = FindPlayerPed();
        if (pPlayer)
            entityAreaCode = pPlayer->GetAreaCode();
        else
            entityAreaCode = CGame::currArea;
    }
    else
        entityAreaCode = areaCode;

    if (entityAreaCode == CGame::currArea)
        ms_pQuadTree->ForAllMatching(CVector2D(posn), SetIfCollisionIsRequired);
    else
        ms_pQuadTree->ForAllMatching(CVector2D(posn), SetIfCollisionIsRequiredReducedBB);
}

void CColStore::LoadCollision(CVector posn, bool bLoadScene)
{
    PORT_COLL_ALWAYS(PORT_UPDATE_COLL_STORE);
    if (CStreaming::IsStreamingDisabled())
        return;

#ifdef PLATFORM_3DS
    const CVector origPosn = posn;
    bool hadLookahead = false;
#endif
    CEntity *pPlayer = FindPlayerPed();
    if (pPlayer && !bLoadScene)
    {
        CVehicle *pVehicle = FindPlayerVehicle();
        if (pVehicle)
        {
            CVector vel = pVehicle->GetMoveSpeed();
            const float dx = vel.x * COLSTORE_VEHICLE_LOOKAHEAD;
            const float dy = vel.y * COLSTORE_VEHICLE_LOOKAHEAD;
            posn.x += dx;
            posn.y += dy;
#ifdef PLATFORM_3DS
            if (dx != 0.0f || dy != 0.0f)
                hadLookahead = true;
#endif
        }
    }

#ifdef PLATFORM_3DS
    const int32 playerArea = pPlayer ? pPlayer->GetAreaCode() : CGame::currArea;
    if (!bLoadScene && !gCheckCollisionPosn && gColHystValid && !gColDirty && !gColHystPendingUnloaded &&
        CGame::currArea == gColHystCurrArea && playerArea == gColHystPlayerArea &&
        CWorld::Players[0].pRemoteVehicle == NULL)
    {
        const float dx = posn.x - gColHystX;
        const float dy = posn.y - gColHystY;
        if (dx * dx + dy * dy < 4.0f && !HasActiveMissionCleanupColEntity())
        {
            gColLastLoadFrame = CTimer::m_FrameCounter;
            gColLastLoadX = origPosn.x;
            gColLastLoadY = origPosn.y;
            gColLastLoadCanSkipEnsure = !hadLookahead;
            return;
        }
    }
#endif

    SetCollisionRequired(posn, -1);

    if (gCheckCollisionPosn)
        SetCollisionRequired(gCollisionPosn, CGame::currArea);

    cleanup_entity_struct *pMissionEntities = CTheScripts::MissionCleanUp.GetMissionEntities();

    for (int32 j = 0; j < NUM_MISSION_CLEANUP_ENTITIES; j++)
    {
        cleanup_entity_struct *pMissionEntity = &pMissionEntities[j];
        CPhysical *pEntity = NULL;
        if (pMissionEntity->Type == CLEANUP_CAR)
        {
            pEntity = CPools::GetVehiclePool().GetAt(pMissionEntity->Id);
            if (pEntity && pEntity->GetStatus() == STATUS_WRECKED)
                continue;
        }
        else if (pMissionEntity->Type == CLEANUP_CHAR)
        {
            CPed *pPed = CPools::GetPedPool().GetAt(pMissionEntity->Id);
            if (pPed && (pPed->GetPedState() == PED_DIE || pPed->GetPedState() == PED_DEAD))
                continue;
            pEntity = pPed;
        }
        else
            continue;

        if (pEntity && !pEntity->m_nPhysicalFlags.bCoorsFrozenByScript && !pEntity->m_nPhysicalFlags.bDontLoadCollision)
        {
            entityAreaCode = pEntity->GetAreaCode();
            ms_pQuadTree->ForAllMatching(CVector2D(pEntity->GetPosition()), SetIfCollisionIsRequiredReducedBB);
        }
    }

#ifdef PLATFORM_3DS
    // Walk only required, pinned, or loaded bits instead of scanning all 255 slots.
    bool anyUnloadedRequired = false;
    for (int32 w = 0; w < COL_MASK_WORDS; w++)
    {
        uint32 req = gColRequiredMask[w];
        gColRequiredMask[w] = 0u;
        const uint32 validMask = (w == 0) ? ~1u : (w == COL_MASK_WORDS - 1 ? ((1u << (NUM_COL_SLOTS & 31)) - 1u) : ~0u);
        const uint32 want = (req | gColPinnedMask[w]) & validMask;
        uint32 toLoad = want & ~gColLoadedMask[w];
        uint32 toRemove = (gColLoadedMask[w] & validMask) & ~want;
        const int32 base = w << 5;

        while (toLoad)
        {
            const int32 bit = __builtin_ctz(toLoad);
            toLoad &= toLoad - 1u;
            const int32 i = base + bit;
            if (IsValidSlot(i))
            {
                anyUnloadedRequired = true;
                CStreaming::RequestCollisionModels(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
            }
        }
        while (toRemove)
        {
            const int32 bit = __builtin_ctz(toRemove);
            toRemove &= toRemove - 1u;
            const int32 i = base + bit;
            if (IsValidSlot(i))
                CStreaming::RemoveCollisionModels(i);
        }
        while (req)
        {
            const int32 bit = __builtin_ctz(req);
            req &= req - 1u;
            ColDef *pColDef = ms_pColPool->GetSlot(base + bit);
            if (pColDef)
                pColDef->required = false;
        }
    }

    if (!bLoadScene && !gCheckCollisionPosn && CWorld::Players[0].pRemoteVehicle == NULL)
    {
        gColHystValid = true;
        gColHystX = posn.x;
        gColHystY = posn.y;
        gColHystCurrArea = CGame::currArea;
        gColHystPlayerArea = playerArea;
        gColHystPendingUnloaded = anyUnloadedRequired;
        gColDirty = false;
    }
    else
    {
        gColHystValid = false;
    }
    gColLastLoadFrame = CTimer::m_FrameCounter;
    gColLastLoadX = origPosn.x;
    gColLastLoadY = origPosn.y;
    gColLastLoadCanSkipEnsure = !hadLookahead && !anyUnloadedRequired;
#else
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        if (IsValidSlot(i))
        {
            ColDef *pColDef = ms_pColPool->GetSlot(i);
            if (pColDef->required || pColDef->inMemoryAlways || pColDef->refCount > 0)
            {
                if (!pColDef->loaded)
                    CStreaming::RequestCollisionModels(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
                pColDef->required = false;
            }
            else if (pColDef->loaded)
            {
                CStreaming::RemoveCollisionModels(i);
            }
        }
    }
#endif

    if (!bLoadScene)
        gCheckCollisionPosn = false;
}

// with no player the area is the current one, where Android only tests the player's
void CColStore::EnsureCollisionIsInMemory(const CVector &posn)
{
    PORT_COLL_ALWAYS(PORT_UPDATE_COLL_STORE);
    if (CStreaming::IsStreamingDisabled())
        return;

    int32 entityAreaCode;
    CEntity *pPlayer = FindPlayerPed();
    if (pPlayer)
        entityAreaCode = FindPlayerPed()->GetAreaCode();
    else
        entityAreaCode = CGame::currArea;
    if (entityAreaCode != CGame::currArea)
        return;

#ifdef PLATFORM_3DS
    // Skip redundant quadtree walk when LoadCollision verified every required slot loaded here.
    if (gColLastLoadCanSkipEnsure && gColLastLoadFrame == CTimer::m_FrameCounter &&
        posn.x == gColLastLoadX && posn.y == gColLastLoadY)
        return;
#endif

    SetCollisionRequired(posn, -1);

#ifdef PLATFORM_3DS
    for (int32 w = 0; w < COL_MASK_WORDS; w++)
    {
        uint32 req = gColRequiredMask[w];
        gColRequiredMask[w] = 0u;
        if (w == 0)
            req &= ~1u;
        const int32 base = w << 5;
        while (req)
        {
            const int32 bit = __builtin_ctz(req);
            req &= req - 1u;
            const int32 i = base + bit;
            ColDef *pColDef = ms_pColPool->GetSlot(i);
            if (pColDef && pColDef->required)
            {
                if (pColDef->bb.DoesIntersect(CVector2D(posn), COLDEF_LOAD_INSET) &&
                    !CStreaming::HasModelLoaded(i + RESOURCE_ID_COL))
                {
                    CStreaming::RequestCollisionModels(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
                    if (TheCamera.GetScreenFadeStatus() == 0)
                        FrontEndMenuManager.MessageScreen((char *)"LOADCOL", false, false);
                    CTimer::Suspend();
                    CStreaming::LoadAllRequestedModels(true);
                    CTimer::Resume();
                }
                pColDef->required = false;
            }
        }
    }
#else
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        ColDef *pColDef = ms_pColPool->GetSlot(i);

        if (pColDef && pColDef->required)
        {
            if (pColDef->bb.DoesIntersect(CVector2D(posn), COLDEF_LOAD_INSET) &&
                !CStreaming::HasModelLoaded(i + RESOURCE_ID_COL))
            {
                CStreaming::RequestCollisionModels(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
                if (TheCamera.GetScreenFadeStatus() == 0)
                    FrontEndMenuManager.MessageScreen((char *)"LOADCOL", false, false);
                CTimer::Suspend();
                CStreaming::LoadAllRequestedModels(true);
                CTimer::Resume();
            }
            pColDef->required = false;
        }
    }
#endif
}

void CColStore::RequestCollision(const CVector &posn, int32 areaCode)
{
    PORT_COLL_ALWAYS(PORT_UPDATE_COLL_STORE);
    SetCollisionRequired(posn, areaCode);

#ifdef PLATFORM_3DS
    for (int32 w = 0; w < COL_MASK_WORDS; w++)
    {
        uint32 req = gColRequiredMask[w];
        gColRequiredMask[w] = 0u;
        if (w == 0)
            req &= ~1u;
        const int32 base = w << 5;
        while (req)
        {
            const int32 bit = __builtin_ctz(req);
            req &= req - 1u;
            const int32 i = base + bit;
            ColDef *pColDef = ms_pColPool->GetSlot(i);
            if (pColDef && pColDef->required)
            {
                if (pColDef->bb.DoesIntersect(CVector2D(posn), COLDEF_LOAD_INSET))
                    CStreaming::RequestCollisionModels(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
                pColDef->required = false;
            }
        }
    }
#else
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        ColDef *pColDef = ms_pColPool->GetSlot(i);

        if (pColDef && pColDef->required)
        {
            if (pColDef->bb.DoesIntersect(CVector2D(posn), COLDEF_LOAD_INSET))
                CStreaming::RequestCollisionModels(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
            pColDef->required = false;
        }
    }
#endif
}

bool CColStore::HasCollisionLoaded(const CVector &posn, int32 areaCode)
{
    SetCollisionRequired(posn, areaCode);

#ifdef PLATFORM_3DS
    bool allLoaded = true;
    for (int32 w = 0; w < COL_MASK_WORDS; w++)
    {
        uint32 req = gColRequiredMask[w];
        gColRequiredMask[w] = 0u;
        if (w == 0)
            req &= ~1u;
        const int32 base = w << 5;
        while (req)
        {
            const int32 bit = __builtin_ctz(req);
            req &= req - 1u;
            ColDef *pColDef = ms_pColPool->GetSlot(base + bit);
            if (pColDef && pColDef->required)
            {
                pColDef->required = false;
                if (allLoaded && pColDef->bb.DoesIntersect(CVector2D(posn), COLDEF_LOAD_INSET) && !pColDef->loaded)
                    allLoaded = false;
            }
        }
    }
    return allLoaded;
#else
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        ColDef *pColDef = ms_pColPool->GetSlot(i);

        if (pColDef && pColDef->required)
        {
            pColDef->required = false;
            if (pColDef->bb.DoesIntersect(CVector2D(posn), COLDEF_LOAD_INSET) && !pColDef->loaded)
            {
                while (i < NUM_COL_SLOTS)
                {
                    pColDef = ms_pColPool->GetSlot(i++);
                    if (pColDef)
                        pColDef->required = false;
                }
                return false;
            }
        }
    }

    return true;
#endif
}

void CColStore::RemoveAllCollision()
{
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        if (IsValidSlot(i))
        {
            if (!(CStreaming::GetCollisionFlags(i) & (STRFLAG_DONTDELETE | STRFLAG_MISSION_REQUIRED)))
                CStreaming::RemoveCollisionModels(i);
        }
    }
}

void CColStore::LoadAllBoundingBoxes()
{
#ifdef PLATFORM_3DS
    CColAccel::checkCollision();
#endif
    if (CColAccel::isCacheLoading())
        CColAccel::cacheLoadCol();
    else
        LoadAllCollision();
}

// requested with no flags, where Android asks for a priority request
void CColStore::LoadAllCollision()
{
#ifdef PLATFORM_3DS
    int32 total = 0;
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        if (IsValidSlot(i))
            total++;
    }
    int32 done = 0;
#endif
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        if (IsValidSlot(i))
        {
            CStreaming::RequestCollisionModels(i, 0);
            CStreaming::LoadAllRequestedModels(false);
            CStreaming::RemoveCollisionModels(i);
#ifdef PLATFORM_3DS
            done++;
            PortLoadProgressStep("Scanning collision bounds", done, total, CColAccel::isCacheSaving());
#endif
        }
    }
}

void CColStore::BoundingBoxesPostProcess()
{
#ifdef PLATFORM_3DS
    InvalidateColHysteresis();
#endif
    for (int32 i = 1; i < NUM_COL_SLOTS; i++)
    {
        if (IsValidSlot(i))
        {
            ColDef *pColDef = ms_pColPool->GetSlot(i);

#ifdef PLATFORM_3DS
            // Read bounds from cache whenever collision bounds matched, even if IPLs rebuild.
            if (CColAccel::isColCacheLoading())
#else
            if (CColAccel::isCacheLoading())
#endif
            {
                CColAccel::getColDef(*pColDef);
            }
            else
            {
                pColDef->bb.Grow(COLDEF_BOX_GROWTH, COLDEF_BOX_GROWTH);
                CColAccel::addColDef(*pColDef);
            }

            ms_pQuadTree->AddItem(pColDef, pColDef->bb);
        }
    }
}
