// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Maths/Vector.h"
#include "../Task/TaskAnims.h"
#include "pathfind.h"
#include <stddef.h>

class CPointRoute {
  // the DWARF's anonymous enum in the class (Route.h line 34)
  enum { MAX_NUM_ROUTE_ELEMENTS = 8 };

  int m_iRouteSize;
  CVector m_routePoints[MAX_NUM_ROUTE_ELEMENTS];

public:
  CPointRoute() : m_iRouteSize(0) {}
  CPointRoute(const CPointRoute &src) { From(src); }
  // not in Android's header: PC has a scalar deleting destructor for it
  // (63cf70), and each delete tests for NULL first
  ~CPointRoute() {}
  CPointRoute &operator=(const CPointRoute &src) {
    if (this != &src)
      From(src);
    return *this;
  }
  // the body is a guess from the code its users left: only the used points are
  // copied
  void From(const CPointRoute &src) {
    m_iRouteSize = src.m_iRouteSize;
    int i;
    for (i = 0; i < m_iRouteSize; i++)
      m_routePoints[i] = src.m_routePoints[i];
  }
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  bool operator==(const CPointRoute &src) const {
    if (m_iRouteSize != src.m_iRouteSize)
      return false;
    for (int i = 0; i < m_iRouteSize; i++) {
      if (m_routePoints[i] != src.m_routePoints[i])
        return false;
    }
    return true;
  }
  bool operator!=(const CPointRoute &src) const { return !(*this == src); }
  void Clear() { m_iRouteSize = 0; }
  bool Add(const CVector &routeElement) {
    if (m_iRouteSize < MAX_NUM_ROUTE_ELEMENTS) {
      m_routePoints[m_iRouteSize] = routeElement;
      m_iRouteSize++;
      return true;
    }
    return false;
  }
  // libGTASA's DWARF declares this (Route.h:93); no libGTASA unit defines it
  bool Insert(int, const CVector &);
  // the callers index within the route (0 to m_iRouteSize - 1, which Add keeps
  // under MAX_NUM_ROUTE_ELEMENTS); the analyzer can't follow the size
  // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound)
  const CVector &Get(const int i) const { return m_routePoints[i]; }
  int GetSize() const { return m_iRouteSize; }
  // libGTASA's DWARF declares this (Route.h:128); no libGTASA unit defines it
  void SetSize(const int);
  void Reverse() {
    int i0 = 0;
    int i1 = m_iRouteSize - 1;
    while (i0 < i1) {
      CVector a = m_routePoints[i0];
      m_routePoints[i0] = m_routePoints[i1];
      m_routePoints[i1] = a;
      i0++;
      i1--;
    }
  }
  void Remove(const int index) {
    int i;
    for (i = index; i < m_iRouteSize - 1; i++)
      m_routePoints[i] = m_routePoints[i + 1];
    m_iRouteSize--;
  }
};

// 0x1a4 bytes (CTaskComplexFollowPatrolRoute's new)
class CPatrolRoute {
  enum { MAX_NUM_ROUTE_ELEMENTS = 8 };

  int m_iRouteSize;
  CAnimNameDescriptor m_anims[MAX_NUM_ROUTE_ELEMENTS]; // 0x04
  CVector m_routePoints[MAX_NUM_ROUTE_ELEMENTS];       // 0x144
public:
  CPatrolRoute() : m_iRouteSize(0) {
    for (int i = 0; i < MAX_NUM_ROUTE_ELEMENTS; i++)
      m_anims[i].Clear();
  }
  ~CPatrolRoute() {}
  CPatrolRoute &operator=(const CPatrolRoute &src) {
    if (this != &src)
      From(src);
    return *this;
  }
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  bool operator==(const CPatrolRoute &src) const {
    if (m_iRouteSize != src.m_iRouteSize)
      return false;
    for (int i = 0; i < m_iRouteSize; i++) {
      if (m_routePoints[i] != src.m_routePoints[i])
        return false;
      if (m_anims[i] != src.m_anims[i])
        return false;
    }
    return true;
  }
  bool operator!=(const CPatrolRoute &src) const { return !(*this == src); }
  void From(const CPatrolRoute &src) {
    m_iRouteSize = src.m_iRouteSize;
    int i;
    for (i = 0; i < m_iRouteSize; i++) {
      m_routePoints[i] = src.m_routePoints[i];
      m_anims[i] = src.m_anims[i];
    }
  }
  void Clear() { m_iRouteSize = 0; }
  // the full case first, as CPointRoute's: script10.cpp's copy (46ae80) keeps
  // the false return at its end
  bool Add(const CVector &routeElement,
           const CAnimNameDescriptor &animNameDescriptor) {
    if (m_iRouteSize < MAX_NUM_ROUTE_ELEMENTS) {
      m_routePoints[m_iRouteSize] = routeElement;
      m_anims[m_iRouteSize] = animNameDescriptor;
      m_iRouteSize++;
      return true;
    }
    return false;
  }
  // the callers index within the route (0 to m_iRouteSize - 1, which Add keeps
  // under MAX_NUM_ROUTE_ELEMENTS); the analyzer can't follow the size
  // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound)
  const CVector &Get(const int i) const { return m_routePoints[i]; }
  const CAnimNameDescriptor &GetAnim(const int i) const { return m_anims[i]; }
  int GetSize() const { return m_iRouteSize; }
  // libGTASA's DWARF declares this (Route.h:303); no libGTASA unit defines it
  void SetSize(const int);
  void Reverse() {
    int i0 = 0;
    int i1 = m_iRouteSize - 1;
    while (i0 < i1) {
      CVector a = m_routePoints[i0];
      m_routePoints[i0] = m_routePoints[i1];
      m_routePoints[i1] = a;
      CAnimNameDescriptor b = m_anims[i0];
      m_anims[i0] = m_anims[i1];
      m_anims[i1] = b;
      i0++;
      i1--;
    }
  }
  // libGTASA's DWARF declares this (Route.h:333); no libGTASA unit defines it
  void Remove(const int);
};

class CNodeRoute {
  // the DWARF's anonymous enum in the class (Route.h line 384)
  enum { MAX_NUM_ROUTE_ELEMENTS = 8 };

  int m_iRouteSize;
  CNodeAddress m_routePoints[MAX_NUM_ROUTE_ELEMENTS];

public:
  CNodeRoute() : m_iRouteSize(0) {}
  // not in Android's header: PC has a scalar deleting destructor for it
  // (6694c0)
  ~CNodeRoute() {}
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  // libGTASA's DWARF declares these (Route.h:389, :407, :412); no libGTASA unit
  // defines them
  bool operator==(const CNodeRoute &) const;
  bool operator!=(const CNodeRoute &) const;
  void From(const CNodeRoute &);
  void Clear() { m_iRouteSize = 0; }
  bool Add(const CNodeAddress &routeElement) {
    if (m_iRouteSize < MAX_NUM_ROUTE_ELEMENTS) {
      m_routePoints[m_iRouteSize] = routeElement;
      m_iRouteSize++;
      return true;
    }
    return false;
  }
  const CNodeAddress &Get(const int i) const { return m_routePoints[i]; }
  int GetSize() const { return m_iRouteSize; }
  void SetSize(const int iSize) {
    if (iSize <= MAX_NUM_ROUTE_ELEMENTS)
      m_iRouteSize = iSize;
  }
  void Reverse() {
    int i0 = 0;
    int i1 = m_iRouteSize - 1;
    while (i0 < i1) {
      CNodeAddress a = m_routePoints[i0];
      m_routePoints[i0] = m_routePoints[i1];
      m_routePoints[i1] = a;
      i0++;
      i1--;
    }
  }
  // libGTASA's DWARF declares this (Route.h:485); no libGTASA unit defines it
  void Remove(const int);
};
