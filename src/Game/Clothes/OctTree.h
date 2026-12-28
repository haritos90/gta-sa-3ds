#pragma once

#include "../Core/dma.h"
#include <stddef.h>

// Names ours, not the original's (unconfirmed); macros, as the original's
// compile unit has no enum for them (an OCTTREE_ prefix, since QuadTree.h's
// CQuadTreeNode has the DWARF's own NUM_CHILDREN): one child per combination of
// the three RGB bits
#define OCTTREE_NUM_CHILDREN 8
// each UInt8 RGB channel supplies one bit per level
#define OCTTREE_COLOUR_BITS 8

class COctTree {
  Int32 cc;
  bool leaf;
  int16 nextIndex[OCTTREE_NUM_CHILDREN];
  UInt32 red;
  UInt32 green;
  UInt32 blue;

protected:
  static Int32 ms_level;
  static bool ms_bFailed;

public:
  COctTree();
  // virtual: the tree deletes its children through COctTree pointers, and
  // COctTreeBase derives from it (the children are all plain COctTrees)
  virtual ~COctTree();
  static void *operator new(size_t nSize);
  static void operator delete(void *pMem);
  Int32 ColourCount();
  Int32 NoOfChildren();
  virtual bool InsertTree(UInt8 r, UInt8 g, UInt8 b);
  void empty();
  void RemoveChildren();
  void ReduceTree();
  void Chop() {
    leaf = true;
    RemoveChildren();
  }
  virtual void FillPalette(UInt8 *pPalette);
  int32 FindNearestColour(UInt8 r, UInt8 g, UInt8 b);
  static void InitPool(void *pMem, int32 size);
  static void ShutdownPool();
};

class COctTreeBase : public COctTree {
  Int32 noOfColsLeft;
  int32 includeAlpha;

public:
  COctTreeBase();
  void Init(int32 numColours);
  void IncludeAlpha() { includeAlpha = true; }
  bool InsertTree(UInt8 r, UInt8 g, UInt8 b) override;
  bool Insert(UInt8 r, UInt8 g, UInt8 b);
  void FillPalette(UInt8 *pPalette) override;
  void ReduceBranches(Int32 num);
};
