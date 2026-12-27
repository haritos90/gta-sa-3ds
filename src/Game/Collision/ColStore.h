// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Rect.h"
#include "../Templates/Pool.h"

class CQuadTreeNode;
class CRect;
class CVector;

// a collision slot's name (ColDef's name), the 0 included: IplStore.h's IPLDEF_NAME_LENGTH's 18 too
#define COLDEF_NAME_LENGTH 18  // real name unknown

typedef struct
{
    CRect bb;
    char name[COLDEF_NAME_LENGTH];
    int16 firstModel;
    int16 lastModel;
    int16 refCount;
    bool loaded;
    bool required;
    bool inMemoryAlways;
    bool interior;
} ColDef;

#define NUM_COL_SLOTS 255  // the collision file pool's size; Android's name, not the original's (unconfirmed)
// CColStore's quad tree (over WORLD_HALF_SIZE's square): the tree's depth
#define COLSTORE_QUADTREE_DEPTH 3  // real name unknown
// BoundingBoxesPostProcess grows each slot's box by COLDEF_BOX_GROWTH. A slot of another area than the current one is
// required only COLDEF_OTHER_AREA_INSET inside that box, and LoadCollision, RequestCollision and HasCollisionLoaded
// load one only COLDEF_LOAD_INSET inside it (negative: DoesIntersect's margin)
#define COLDEF_BOX_GROWTH 120.0f  // real name unknown
#define COLDEF_OTHER_AREA_INSET -80.0f  // real name unknown
#define COLDEF_LOAD_INSET -110.0f  // real name unknown
// LoadCollision looks this many time steps ahead of the player's vehicle
#define COLSTORE_VEHICLE_LOOKAHEAD 20.0f  // real name unknown

class CColStore
{
    static CPool<ColDef, ColDef> *ms_pColPool;
    static CQuadTreeNode *ms_pQuadTree;
    static bool m_onlyBB;
public:
    static void Initialise();
    static void Shutdown();
    // ColStore.h:41 in the original's DWARF, without a body; this file's copy (410300) returns the pool's size
    static int32 GetSize() { return NUM_COL_SLOTS; }
    static int32 AddColSlot(const char *pName);
    static void RemoveColSlot(int32 index);
    static bool IsValidSlot(int32 index) { return ms_pColPool->GetSlot(index) != NULL; }
    static int32 FindColSlot(const char *pName);
    static void AddRef(int32 index);
    static void RemoveRef(int32 index);
    static void LoadCol(int32 index, const char *pFilename);
    static bool LoadCol(int32 index, uint8 *pBuffer, int32 size);
    static void RemoveCol(int32 index);
    static void IncludeModelIndex(int32 index, int32 modelIndex);
    static int32 GetFirstModel(int32 index)
    {
        ColDef *pColDef = ms_pColPool->GetSlot(index);
        return pColDef->firstModel;
    }

    static int32 GetLastModel(int32 index)
    {
        ColDef *pColDef = ms_pColPool->GetSlot(index);
        return pColDef->lastModel;
    }
    static CRect &GetBoundingBox(int32 index);
    static void SetCollisionRequired(const CVector &posn, int32 areaCode);
    static void LoadCollision(CVector posn, bool bLoadScene);
    static void EnsureCollisionIsInMemory(const CVector &posn);
    static void AddCollisionNeededAtPosn(const CVector &posn);
    static void RequestCollision(const CVector &posn, int32 areaCode);
    static bool HasCollisionLoaded(const CVector &posn, int32 areaCode);
    static void LoadAllBoundingBoxes();
    static void BoundingBoxesPostProcess();
    static void RemoveAllCollision();
    static void LoadAllCollision();
#ifdef PLATFORM_3DS
    static void MarkRequiredSlot(ColDef *pColDef);
#endif
};
