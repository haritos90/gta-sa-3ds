#pragma once

#include "EntryInfoList.h"
#include <stddef.h>

class CEntryInfoList;
class CEntryInfoNode;
class CPtrListDoubleLink;
class CPtrNodeDoubleLink;
class CRepeatSector;
class CSector;

class CEntryInfoNode {
protected:
  CPtrListDoubleLink *m_pList;
  CPtrNodeDoubleLink *m_pNode;
  union {
    CSector *m_pStandardSector;
    CRepeatSector *m_pRepeatSector;
  } m_pSector;
  CEntryInfoNode *m_pPrevious;
  CEntryInfoNode *m_pNext;

public:
  CEntryInfoNode();
  CEntryInfoNode(CSector *, CPtrListDoubleLink *, CPtrNodeDoubleLink *);
  CEntryInfoNode(CRepeatSector *pSector, CPtrListDoubleLink *pList,
                 CPtrNodeDoubleLink *pNode) {
    m_pSector.m_pRepeatSector = pSector;
    m_pList = pList;
    m_pNode = pNode;
  }
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  CSector *GetSectorPtr();
  CRepeatSector *GetRepeatSectorPtr() { return m_pSector.m_pRepeatSector; }
  CPtrListDoubleLink *GetListPtr() { return m_pList; }
  CPtrNodeDoubleLink *GetNodePtr() { return m_pNode; }
  void SetSectorPtr(CSector *);
  void SetSectorPtr(CRepeatSector *pSector) {
    m_pSector.m_pRepeatSector = pSector;
  }
  void SetListPtr(CPtrListDoubleLink *pList) { m_pList = pList; }
  CEntryInfoNode *GetPreviousPtr();
  CEntryInfoNode *GetNextPtr() { return m_pNext; }
  // PC clears m_pPrevious here, not in the constructor: CPhysical::RemoveAndAdd
  // and Add store it after the new's null check
  void Add(CEntryInfoList &list) {
    m_pPrevious = nullptr;
    m_pNext = list.m_pHead;
    if (list.m_pHead)
      list.m_pHead->m_pPrevious = this;
    list.m_pHead = this;
  }
  void Remove(CEntryInfoList &list) {
    if (list.m_pHead == this)
      list.m_pHead = m_pNext;
    if (m_pPrevious)
      m_pPrevious->m_pNext = m_pNext;
    if (m_pNext)
      m_pNext->m_pPrevious = m_pPrevious;
  }
};
