// Partial: declarations are added as decompiled units need them.
#pragma once

#include <stddef.h>

struct ListLink {
  ListLink *pNext;
  ListLink *pPrev;
};
using ListLink = struct ListLink;

// The bodies are from their inlined copies (CAnimBlendClumpData,
// CCutsceneMgr::SetCutsceneAnim)
inline void ClearListLink(ListLink *pLink) {
  pLink->pNext = nullptr;
  pLink->pPrev = nullptr;
}

inline void AddListLink(ListLink *pLink, ListLink *pNewLink) {
  if (pLink->pNext)
    pLink->pNext->pPrev = pNewLink;
  pNewLink->pNext = pLink->pNext;
  pNewLink->pPrev = pLink;
  pLink->pNext = pNewLink;
}

inline void RemoveListLink(ListLink *pLink) {
  if (pLink->pPrev)
    pLink->pPrev->pNext = pLink->pNext;
  if (pLink->pNext)
    pLink->pNext->pPrev = pLink->pPrev;
  ClearListLink(pLink);
}
