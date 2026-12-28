// Partial: declarations are added as decompiled units need them.
#pragma once

#include "Entity.h"
#include <stddef.h>

class CDummy : public CEntity {
public:
  CDummy();
  ~CDummy() override; // vtable 0
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
};

// defined in Dummy.cpp; which header declares them isn't in the DWARF (this
// one, unconfirmed)
bool IsDummyPointerValid(CDummy *pDummy);
bool IsDummyPointerValid_NotInWorld(CDummy *pDummy);
