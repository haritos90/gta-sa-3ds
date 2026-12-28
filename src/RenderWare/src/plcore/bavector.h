#pragma once

#include <rwcore.h>

typedef struct rwVectorGlobals rwVectorGlobals;

struct rwVectorGlobals {
  RwSplitBits *SqrtTab;
  RwSplitBits *InvSqrtTab;
  rwVectorMultFn multPoint;
  rwVectorsMultFn multPoints;
  rwVectorMultFn multVector;
  rwVectorsMultFn multVectors;
};

/* functions (defined in bavector.c) */
RwBool _rwVectorSetMultFn(rwVectorMultFn multPoint, rwVectorsMultFn multPoints,
                          rwVectorMultFn multVector,
                          rwVectorsMultFn multVectors);

void *_rwVectorClose(void *instance, RwInt32 offset, RwInt32 size);

void *_rwVectorOpen(void *instance, RwInt32 offset, RwInt32 size);
