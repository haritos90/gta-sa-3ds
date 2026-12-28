#pragma once

#include "../Maths/Rect.h"
#include "../Maths/Vector2D.h"
#include "../Templates/Pool.h"
#include "PtrList.h"
#include "dma.h"
#include <stddef.h>

#define NUM_QUADTREE_NODES                                                     \
  400 // real name unknown: the node pool's size (Android has the literal)

class CQuadTreeNode {
public:
  // the children's indices and count: the DWARF's anonymous enum in the class
  // (QuadTree.h:17)
  enum {
    TOP_LEFT,
    TOP_RIGHT,
    BOTTOM_LEFT,
    BOTTOM_RIGHT,
    NUM_CHILDREN,
  };

  CRect m_rect;
  CPtrListSingleLink m_DataItems;
  CQuadTreeNode *mp_Children[NUM_CHILDREN];
  Int32 m_Depth;

protected:
  static CPool<CQuadTreeNode, CQuadTreeNode> *ms_pQuadTreeNodePool;

public:
  CQuadTreeNode(const CRect &, Int32);
  ~CQuadTreeNode();
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  void AddItem(void *p_vData, const CRect &bb);
  void DeleteItem(void *p_vData);
  void DeleteItem(void *p_vData, const CRect &bb);
  void GetAllMatching(const CRect &bb, CPtrListSingleLink &Matches);
  void GetAllMatching(const CVector2D &position, CPtrListSingleLink &matches);
  void GetAll(CPtrListSingleLink &Matches);
  void ForAllMatching(const CRect &bb, void (*fn)(const CRect &, void *));
  void ForAllMatching(const CVector2D &posn,
                      void (*fn)(const CVector2D &, void *));
  static void InitPool();

protected:
  bool InSector(const CRect &bb, int32 sectorIndex);
  Int32 FindSector(const CRect &bb);
  Int32 FindSector(const CVector2D &Position);
};
