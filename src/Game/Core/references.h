#pragma once

#include "dma.h"

// CReferences::aRefs, the references to entities the game can hold at once.
// Real name unknown: Android has the literal
#define NUM_REFERENCES 3000 // real name unknown

class CReference {
public:
  CReference *pNext;
  void **ppReferenceAddress;
};

class CReferences {
public:
  static CReference *pEmptyList;
  static CReference aRefs[NUM_REFERENCES];
  static Int32 ListSize(CReference *pListHead);
  static void Init();
  static void RemoveReferencesToPlayer();
  static void PruneAllReferencesInWorld();
};
