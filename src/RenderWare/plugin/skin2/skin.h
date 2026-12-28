#ifndef SKIN_H
#define SKIN_H

#include <rphanim.h>
#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

/* The skin plugin's private types (Android's plugin/skin2/skin.h). Offsets are
   this binary's: skinSplitData is at 0x24, and _rpSkinGlobals (0x54 bytes, from
   the SDK's skind3d9.obj) is at c978a0 */

/* a vertex's most weights: RwMatrixWeights' four (rpskin.h), and a matrix
 * index's four bytes */
#define rpSKINMAXWEIGHTS 4 /* real name unknown */
/* the most bones a skin can use: a bone index is a byte (the used-bone list,
 * the matrix cache) */
#define rpSKINMAXBONES 256 /* real name unknown */

enum SkinPipeline {
  rpNASKINPIPELINE = 0,
  rpSKINPIPELINESKINGENERIC = 1,
  rpSKINPIPELINESKINMATFX = 2,
  rpSKINPIPELINESKINTOON = 4,
  rpSKINPIPELINEFORCEENUMSIZEINT = RWFORCEENUMSIZEINT
};
typedef enum SkinPipeline SkinPipeline;

typedef struct SkinSplitData SkinSplitData;

struct SkinSplitData {
  RwUInt32 boneLimit;
  RwUInt32 numMeshes;
  RwUInt32 numRLE;
  RwUInt8 *matrixRemapIndices;
  RwUInt8 *meshRLECount;
  RwUInt8 *meshRLE;
};

typedef struct SkinBoneData SkinBoneData;

struct SkinBoneData {
  RwUInt32 numBones;
  RwUInt32 numUsedBones;
  RwUInt8 *usedBoneList;
  RwMatrix *invBoneToSkinMat;
};

typedef struct SkinVertexMaps SkinVertexMaps;

struct SkinVertexMaps {
  RwUInt32 maxWeights;
  RwUInt32 *matrixIndices;
  RwMatrixWeights *matrixWeights;
};

typedef struct SkinPlatformData SkinPlatformData;
typedef struct SkinGlobalPlatform SkinGlobalPlatform;

/* the platform's data and functions (Android's mbr/skinmbr.h, which libGTASA's
 * DWARF gives for both structs) */
#include "d3d9/skind3d9.h"

typedef void *SkinUnaligned;

struct RpSkin {
  SkinBoneData boneData;
  SkinVertexMaps vertexMaps;
  SkinPlatformData platformData;
  SkinSplitData skinSplitData;
  SkinUnaligned *unaligned;
};

typedef struct SkinAtomicData SkinAtomicData;

struct SkinAtomicData {
  RpHAnimHierarchy *hierarchy;
};

typedef struct SkinMatrixCache SkinMatrixCache;

struct SkinMatrixCache {
  RwMatrix *aligned;
  SkinUnaligned unaligned;
};

typedef struct SkinGlobals SkinGlobals;

struct SkinGlobals {
  RwInt32 engineOffset;
  RwInt32 atomicOffset;
  RwInt32 geometryOffset;
  SkinMatrixCache matrixCache;
  RwUInt32 numMatrices;
  RwFreeList *freeList;
  RwModuleInfo module;
  SkinGlobalPlatform platform;
  SkinSplitData *skinSplitData;
};

/* defined with the platform code (the SDK's skind3d9.obj) */
extern SkinGlobals _rpSkinGlobals;

#define RPSKINATOMICGETDATA(atomic)                                            \
  ((SkinAtomicData *)(((RwUInt8 *)(atomic)) + _rpSkinGlobals.atomicOffset))
#define RPSKINATOMICGETCONSTDATA(atomic)                                       \
  ((const SkinAtomicData *)(((const RwUInt8 *)(atomic)) +                      \
                            _rpSkinGlobals.atomicOffset))
#define RPSKINGEOMETRYGETDATA(geometry)                                        \
  ((RpSkin **)(((RwUInt8 *)(geometry)) + _rpSkinGlobals.geometryOffset))
#define RPSKINGEOMETRYGETCONSTDATA(geometry)                                   \
  ((const RpSkin *const *)(((const RwUInt8 *)(geometry)) +                     \
                           _rpSkinGlobals.geometryOffset))

/* rpskin.c */
extern RwMatrix *_rpSkinGetAlignedMatrixCache(void);

#endif /* SKIN_H */
