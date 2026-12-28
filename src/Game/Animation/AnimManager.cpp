#include "AnimManager.h"
#include "../Core/KeyGen.h"
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Renderer/Streaming.h"
#include "../RwStuff/MemoryMgr.h"
#include "../RwStuff/handy.h"
#include "AnimBlendAssocGroup.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "AnimBlendHierarchy.h"
#include "AnimBlendSequence.h"
#include "RpAnimBlend.h"
#include <stdio.h>
#include <string.h>
#ifdef PLATFORM_3DS
#include "startup_3ds.h"
#endif

// The numbers left bare in this file (#4452) are Android's literals too: the
// anim files' four-character chunk tags (ANP2, ANP3, KRTS, KRT0, KR00) and the
// file name's 260 (Windows' MAX_PATH, which this file doesn't include)

CAnimBlendHierarchy CAnimManager::ms_aAnimations[NUM_ANIMATIONS];
CAnimBlock CAnimManager::ms_aAnimBlocks[NUM_ANIM_BLOCKS];
CAnimBlendAssocGroup *CAnimManager::ms_aAnimAssocGroups;
int32 CAnimManager::ms_numAnimBlocks;
int32 CAnimManager::ms_numAnimations;
CLinkList<CAnimBlendHierarchy *> CAnimManager::ms_animCache;
int32 CAnimManager::ms_numAnimAssocDefinitions;

// PC-only stub with no name or use in any source: nothing in the exe refers to
// it, so its class, name and parameters are unknown, and only its address puts
// it here.
int AnimManagerReturnZero() // real name unknown: named from what it does;
                            // nothing calls it (was sub_4D38D0)
{
  return 0;
}

void CAnimManager::Shutdown() {
  int32 i;
  for (i = 0; i < NUM_ANIM_BLOCKS; i++)
    CStreaming::RemoveAnimations(i);

  for (i = 0; i < ms_numAnimations; i++) {
    ms_aAnimations[i].Shutdown();
  }

  ms_animCache.Shutdown();

  delete[] ms_aAnimAssocGroups;
}

void CAnimManager::UncompressAnimation(CAnimBlendHierarchy *pAnim) {
  CLink<CAnimBlendHierarchy *> *pLink;

  if (pAnim->IsRunningCompressed()) {
    if (pAnim->GetTotalTime() == 0.0f)
      pAnim->CalcTotalTimeCompressed();
    return;
  }

  if (pAnim->IsUncompressed()) {
    pLink = pAnim->GetLinkPtr();
#ifdef PLATFORM_3DS
    if (pLink && pLink->GetPrevious() != ms_animCache.GetFirst())
#else
    if (pLink)
#endif
    {
      pLink->Remove();
      ms_animCache.GetFirst()->Insert(pLink);
    }
  } else {
    pLink = ms_animCache.Insert(pAnim);
    if (pLink == nullptr) {
      CLink<CAnimBlendHierarchy *> *pOldLink =
          ms_animCache.GetLast()->GetPrevious();
      pOldLink->item->RemoveUncompressedData();
      ms_animCache.Remove(pOldLink);
      pOldLink->item->SetLinkPtr(nullptr);
      pLink = ms_animCache.Insert(pAnim);
    }
    pAnim->SetLinkPtr(pLink);
    pAnim->Uncompress();
  }
}

void CAnimManager::RemoveFromUncompressedCache(CAnimBlendHierarchy *pAnim) {
  CLink<CAnimBlendHierarchy *> *pLink = pAnim->GetLinkPtr();
  if (pLink) {
    ms_animCache.Remove(pLink);
    pAnim->SetLinkPtr(nullptr);
  }
}

// Android's two direct strcasecmp calls (here and in GetFirstAssocGroup) are
// _stricmp, not the old name the files before this one use: the original's
// LIBCMT has stricmp.obj between VehicleModelInfo.cpp's _ctype.obj and
// AEUserRadioTrackManager.cpp's memmove.obj, so an object between those two
// asked for __stricmp, and this is the only one there that calls it other than
// through CGeneral::faststricmp (#3752)
CAnimBlock *CAnimManager::GetAnimationBlock(const char *pName) {
  for (int32 i = 0; i < ms_numAnimBlocks; i++) {
    if (!_stricmp(ms_aAnimBlocks[i].m_name, pName))
      return &ms_aAnimBlocks[i];
  }
  return nullptr;
}

int32 CAnimManager::GetAnimationBlockIndex(const char *pName) {
  CAnimBlock *pAnimBlock = GetAnimationBlock(pName);
  if (pAnimBlock == nullptr)
    return -1;

  return (int32)(pAnimBlock - ms_aAnimBlocks);
}

AssocGroupId CAnimManager::GetFirstAssocGroup(const char *pName) {
  for (int32 i = 0; i < ANIM_NUM_ASSOCGROUPS; i++) {
    if (!_stricmp(ms_aAnimAssocDefinitions[i].pBlockName, pName))
      return (AssocGroupId)i;
  }
  return ANIM_NUM_ASSOCGROUPS;
}

// libGTASA's DWARF defines GetAnimation(const char*) at :196, ahead of
// GetAnimation(uint32) at :218, and Android has the same order. This one calls
// the uint32 one ahead of its definition, so cl holds it to the original's
// 4d42f0, well after the uint32 one's 4d39f0. #4122 put the uint32 one first
// while it waited on GetHashKey's precompiled body, which #4332's
// precompiled-header order has since moved ahead of it
CAnimBlendHierarchy *CAnimManager::GetAnimation(const char *pName,
                                                const CAnimBlock *pAnimBlock) {
  return GetAnimation(CKeyGen::GetUppercaseKey(pName), pAnimBlock);
}

CAnimBlendHierarchy *CAnimManager::GetAnimation(uint32 hashKey,
                                                const CAnimBlock *pAnimBlock) {
  CAnimBlendHierarchy *pAnim = &ms_aAnimations[pAnimBlock->m_animIndex];
  for (int32 i = 0; i < pAnimBlock->m_numAnims; i++) {
    if (pAnim->GetHashKey() == hashKey)
      return pAnim;
    pAnim++;
  }
  return nullptr;
}

const char *CAnimManager::GetAnimGroupName(AssocGroupId groupId) {
  return ms_aAnimAssocDefinitions[groupId].pName;
}

const char *CAnimManager::GetAnimBlockName(AssocGroupId groupId) {
  return ms_aAnimAssocDefinitions[groupId].pBlockName;
}

CAnimBlendAssociation *CAnimManager::CreateAnimAssociation(AssocGroupId groupId,
                                                           AnimationId animId) {
  return ms_aAnimAssocGroups[groupId].CopyAnimation(animId);
}

CAnimBlendStaticAssociation *
CAnimManager::GetAnimAssociation(AssocGroupId groupId, AnimationId animId) {
  return ms_aAnimAssocGroups[groupId].GetAnimation(animId);
}

CAnimBlendStaticAssociation *
CAnimManager::GetAnimAssociation(AssocGroupId groupId, const char *pName) {
  return ms_aAnimAssocGroups[groupId].GetAnimation(pName);
}

CAnimBlendAssociation *CAnimManager::AddAnimation(RpClump *pClump,
                                                  AssocGroupId groupId,
                                                  AnimationId animId) {
  CAnimBlendAssociation *pAssociation = CreateAnimAssociation(groupId, animId);
  CAnimBlendAssociation *pSyncAnim;

  CAnimBlendClumpData *pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);

  if (pAssociation->IsFlagSet(ABA_FLAG_ISSYNCRONISED)) {
    ListLink *pList = pAnimBlendClump->GetList();
    while ((pList = pList->pNext) != nullptr) {
      pSyncAnim = ANIMBLENDASSOC_FROM_LINK(pList);
      if (pSyncAnim->IsFlagSet(ABA_FLAG_ISSYNCRONISED))
        break;
    }

    if (pList) {
      pAssociation->SyncAnimation(pSyncAnim);
      pAssociation->SetFlag(ABA_FLAG_ISPLAYING);
    } else {
      pAssociation->Start(0.0f);
    }
  } else {
    pAssociation->Start(0.0f);
  }

  AddListLink(pAnimBlendClump->GetList(), pAssociation->GetList());
  return pAssociation;
}

CAnimBlendAssociation *CAnimManager::AddAnimation(RpClump *pClump,
                                                  CAnimBlendHierarchy *pHier,
                                                  int32 flags) {
  CAnimBlendAssociation *pAssociation =
      new CAnimBlendAssociation(pClump, pHier);
  CAnimBlendAssociation *pSyncAnim;

  pAssociation->SetFlags(flags);
  pAssociation->ReferenceAnimBlock();
  UncompressAnimation(pHier);

  CAnimBlendClumpData *pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);

  if (pAssociation->IsFlagSet(ABA_FLAG_ISSYNCRONISED)) {
    ListLink *pList = pAnimBlendClump->GetList();
    while ((pList = pList->pNext) != nullptr) {
      pSyncAnim = ANIMBLENDASSOC_FROM_LINK(pList);
      if (pSyncAnim->IsFlagSet(ABA_FLAG_ISSYNCRONISED))
        break;
    }

    if (pList) {
      pAssociation->SyncAnimation(pSyncAnim);
      pAssociation->SetFlag(ABA_FLAG_ISPLAYING);
    } else {
      pAssociation->Start(0.0f);
    }
  } else {
    pAssociation->Start(0.0f);
  }

  AddListLink(pAnimBlendClump->GetList(), pAssociation->GetList());
  return pAssociation;
}

CAnimBlendAssociation *
CAnimManager::AddAnimationAndSync(RpClump *pClump,
                                  CAnimBlendAssociation *pSyncAnim,
                                  AssocGroupId groupId, AnimationId animId) {
  CAnimBlendAssociation *pAssociation = CreateAnimAssociation(groupId, animId);
  CAnimBlendClumpData *pAnimBlendClump;

  pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);

  if (pAssociation->IsFlagSet(ABA_FLAG_ISSYNCRONISED) && pSyncAnim) {
    pAssociation->SyncAnimation(pSyncAnim);
    pAssociation->SetFlag(ABA_FLAG_ISPLAYING);
  } else {
    pAssociation->Start(0.0f);
  }

  AddListLink(pAnimBlendClump->GetList(), pAssociation->GetList());
  return pAssociation;
}

CAnimBlendAssociation *CAnimManager::BlendAnimation(RpClump *pClump,
                                                    CAnimBlendHierarchy *pHier,
                                                    int32 flags, float delta) {
  int32 numAnims = 0;
  CAnimBlendAssociation *pAnim;
  CAnimBlendAssociation *pNewAnim = nullptr;
  CAnimBlendClumpData *pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);
  bool isPartial = (flags & ABA_FLAG_ISPARTIAL) != 0;

  ListLink *pList = pAnimBlendClump->GetList();
  while ((pList = pList->pNext) != nullptr) {
    pAnim = ANIMBLENDASSOC_FROM_LINK(pList);

    if (pAnim->GetAnimHierarchy() && pAnim->GetAnimHierarchy() == pHier) {
      pNewAnim = pAnim;
    } else if (pAnim->IsFlagSet(ABA_FLAG_ISPARTIAL) == isPartial) {
      if (pAnim->GetBlendAmount() > 0.0f) {
        if (-delta * pAnim->GetBlendAmount() < pAnim->GetBlendDelta() ||
            !isPartial ||
            (pAnim->GetAnimHierarchy()->GetAnimBlock() ==
                 pHier->GetAnimBlock() &&
             pAnim->GetAnimHierarchy()->GetAnimBlock())) {
          pAnim->SetBlendDelta(CMaths::Min(-ANIM_BLEND_OUT_MIN_DELTA,
                                           -delta * pAnim->GetBlendAmount()));
        }
      } else {
        pAnim->SetBlendDelta(-1.0f);
      }
      pAnim->SetFlag(ABA_FLAG_ISBLENDAUTOREMOVE);
      numAnims = 1;
    }
  }

  if (pNewAnim == nullptr) {
    pNewAnim = new CAnimBlendAssociation(pClump, pHier);
    pNewAnim->SetFlags(flags);
    pNewAnim->ReferenceAnimBlock();
    UncompressAnimation(pHier);
    AddListLink(pAnimBlendClump->GetList(), pNewAnim->GetList());
    pNewAnim->Start(0.0f);

    if (numAnims == 0 && !isPartial) {
      pNewAnim->SetBlendAmount(1.0f);
      return pNewAnim;
    }
    pNewAnim->SetBlendAmount(0.0f);
    pNewAnim->SetBlendDelta(delta);
  } else {
    pNewAnim->SetBlendDelta((1.0f - pNewAnim->GetBlendAmount()) * delta);
    if (pNewAnim->GetCurrentTime() == pNewAnim->GetTotalTime())
      pNewAnim->Start(0.0f);
  }

  UncompressAnimation(pNewAnim->GetAnimHierarchy());
  return pNewAnim;
}

CAnimBlendAssociation *CAnimManager::BlendAnimation(RpClump *pClump,
                                                    AssocGroupId groupId,
                                                    AnimationId animId,
                                                    float delta) {
  int32 numAnims = 0;
  CAnimBlendAssociation *pAnim;
  CAnimBlendAssociation *pNewAnim = nullptr;
  CAnimBlendAssociation *pSyncAnim = nullptr;
  CAnimBlendClumpData *pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);
  bool isSync =
      GetAnimAssociation(groupId, animId)->IsFlagSet(ABA_FLAG_ISSYNCRONISED);
  bool isPartial =
      GetAnimAssociation(groupId, animId)->IsFlagSet(ABA_FLAG_ISPARTIAL);
  bool isFacial =
      GetAnimAssociation(groupId, animId)->IsFlagSet(ABA_FLAG_FACIAL);

  ListLink *pList;
  for (pList = pAnimBlendClump->GetList()->pNext; pList != nullptr;
       pList = pList->pNext) {
    pAnim = ANIMBLENDASSOC_FROM_LINK(pList);

    if (isSync && pAnim->IsFlagSet(ABA_FLAG_ISSYNCRONISED))
      pSyncAnim = pAnim;

    if (pAnim->GetAnimId() == animId && pAnim->GetAnimGrp() == groupId) {
      pNewAnim = pAnim;
    } else if (pAnim->IsFlagSet(ABA_FLAG_ISPARTIAL) == isPartial) {
      bool8 blendOut = TRUE;
      if (isFacial) {
        if (!pAnim->IsFlagSet(ABA_FLAG_FACIAL))
          blendOut = FALSE;
      } else {
        if (pAnim->IsFlagSet(ABA_FLAG_FACIAL))
          blendOut = FALSE;
      }
      if (blendOut) {
        if (pAnim->GetBlendAmount() > 0.0f) {
          if (-delta * pAnim->GetBlendAmount() < pAnim->GetBlendDelta() ||
              !isPartial)
            pAnim->SetBlendDelta(CMaths::Min(-ANIM_BLEND_OUT_MIN_DELTA,
                                             -delta * pAnim->GetBlendAmount()));
        } else {
          pAnim->SetBlendDelta(-1.0f);
        }
        pAnim->SetFlag(ABA_FLAG_ISBLENDAUTOREMOVE);
        numAnims = 1;
      }
    }
  }

  if (pNewAnim == nullptr) {
    pNewAnim = AddAnimationAndSync(pClump, pSyncAnim, groupId, animId);

    if (numAnims == 0 && !isPartial) {
      pNewAnim->SetBlendAmount(1.0f);
      return pNewAnim;
    }
    pNewAnim->SetBlendAmount(0.0f);
    pNewAnim->SetBlendDelta(delta);
  } else {
    pNewAnim->SetBlendDelta((1.0f - pNewAnim->GetBlendAmount()) * delta);
    if (pNewAnim->GetCurrentTime() == pNewAnim->GetTotalTime())
      pNewAnim->Start(0.0f);
  }

  UncompressAnimation(pNewAnim->GetAnimHierarchy());
  return pNewAnim;
}

void CAnimManager::LoadAnimFiles() {
  LoadAnimFile("ANIM\\PED.IFP");

  ms_aAnimAssocGroups = new CAnimBlendAssocGroup[ms_numAnimAssocDefinitions];

  CreateAnimAssocGroups();
}

CAnimManager::AnimAssocDefinition *
CAnimManager::AddAnimAssocDefinition(const char *pName, const char *pFile,
                                     uint32 modelId, uint32 numAnims,
                                     CAnimManager::AnimDescriptor *pAnimDescs) {
  while (ms_aAnimAssocDefinitions[ms_numAnimAssocDefinitions].pName[0] != '\0')
    ms_numAnimAssocDefinitions++;

  AnimAssocDefinition *pDef =
      &ms_aAnimAssocDefinitions[ms_numAnimAssocDefinitions];

  strcpy(pDef->pName, pName);
  strcpy(pDef->pBlockName, pFile);
  pDef->associatedClumpId = modelId;
  pDef->numReqAnims = numAnims;
  pDef->aAnimDesc = pAnimDescs;

  pDef->aReqAnims = new const char *[numAnims];
  char *pAnimNames = new char[numAnims * ANIM_NAME_LENGTH];
  for (int32 i = 0; (uint32)i < numAnims; i++) {
    pDef->aReqAnims[i] = &pAnimNames[i * ANIM_NAME_LENGTH];
    ((char *)pDef->aReqAnims[i])[0] = '\0';
  }

  ms_numAnimAssocDefinitions++;
  if (ms_numAnimAssocDefinitions < NUM_ANIM_ASSOC_DEFINITIONS)
    ms_aAnimAssocDefinitions[ms_numAnimAssocDefinitions].pName[0] = '\0';

  return pDef;
}

void CAnimManager::AddAnimToAssocDefinition(
    CAnimManager::AnimAssocDefinition *pDef, const char *pName) {
  int32 i = 0;
  while (pDef->aReqAnims[i][0] != '\0')
    i++;

  strcpy((char *)pDef->aReqAnims[i], pName);
}

void CAnimManager::CreateAnimAssocGroups() {
  for (int32 i = 0; i < ms_numAnimAssocDefinitions; i++) {
    CAnimBlock *pAnimBlock =
        GetAnimationBlock(ms_aAnimAssocDefinitions[i].pBlockName);
    if (pAnimBlock == nullptr || !pAnimBlock->m_loaded)
      continue;

    if (ms_aAnimAssocGroups[i].IsCreated())
      continue;

    CBaseModelInfo *pModelInfo;
    RpClump *pClump = nullptr;
    int32 modelId = ms_aAnimAssocDefinitions[i].associatedClumpId;
    if (modelId != -1) {
      pModelInfo = CModelInfo::GetModelInfo(modelId);
      pClump = (RpClump *)pModelInfo->CreateInstance();
      RpAnimBlendClumpInit(pClump);
    }

    ms_aAnimAssocGroups[i].SetGroupId(i);
    ms_aAnimAssocGroups[i].SetIdOffset(
        ms_aAnimAssocDefinitions[i].aAnimDesc[0].id);
    ms_aAnimAssocGroups[i].CreateAssociations(
        ms_aAnimAssocDefinitions[i].pBlockName, pClump,
        ms_aAnimAssocDefinitions[i].aReqAnims,
        ms_aAnimAssocDefinitions[i].numReqAnims);

    for (uint32 j = 0; j < (uint32)ms_aAnimAssocGroups[i].GetNumAnimations();
         j++) {
      CAnimManager::AnimDescriptor &animDesc =
          ms_aAnimAssocDefinitions[i].aAnimDesc[j];
      CAnimBlendStaticAssociation *pAssoc =
          ms_aAnimAssocGroups[i].GetAnimation(animDesc.id);
      pAssoc->SetFlag(animDesc.defaultFlags);
    }

    if (pClump) {
      if (IsClumpSkinned(pClump))
        RpClumpForAllAtomics(pClump, AtomicRemoveAnimFromSkinCB, nullptr);
      RpClumpDestroy(pClump);
    }
  }
}

struct IFFBlockHeader {
  char tag[4];
  int32 size;
};

// the old format's INFO block: the animation count (an int32), then the block's
// name. Real name unknown
#define IFF_INFO_BLOCK_MAX_SIZE                                                \
  256 // real name unknown: LoadAnimFile's buffer for it

#define ROUNDSIZE(size)                                                        \
  if ((size) & 3)                                                              \
  (size) += 4 - ((size) & 3)

int32 CAnimManager::RegisterAnimBlock(const char *pName) {
  CAnimBlock *pAnimBlock = GetAnimationBlock(pName);
  if (pAnimBlock == nullptr) {
    pAnimBlock = &ms_aAnimBlocks[ms_numAnimBlocks++];
    pAnimBlock->SetName(pName);
    pAnimBlock->m_numAnims = 0;
    pAnimBlock->m_firstAssocGroup = GetFirstAssocGroup(pAnimBlock->m_name);
  }
  return (int32)(pAnimBlock - ms_aAnimBlocks);
}

// The ANP2/ANP3 path comes first in the source (the two `new`s' EH states) and
// ends in its own copy of the tail and a `return`; libGTASA's DWARF has its own
// pAnimBlock (line 1040) apart from the function-scope one (line 1263). The old
// format's KRT0 keys have no clamps here, and the ANP3 flag is an if/else
// (below).
void CAnimManager::LoadAnimFile(
    RwStream *pStream, bool bLoadCompressed,
    const char (*pLoadUncompressed)[ANIM_UNCOMPRESSED_NAME_LENGTH]) {
  IFFBlockHeader anpkblock;
  IFFBlockHeader dganblock;
  IFFBlockHeader block;
  char blockData[IFF_INFO_BLOCK_MAX_SIZE];
  int32 animIndex;
  bool bLoadThisAnimCompressed;

  RwStreamRead(pStream, &anpkblock, sizeof(IFFBlockHeader));

  if (!strncmp(anpkblock.tag, "ANP2", 4) ||
      !strncmp(anpkblock.tag, "ANP3", 4)) {
    bool bBlockAllocInfo = false;

    // both function-local enums are in the DWARF (AnimKeyType at line 1026, the
    // CANIMBLEN flags at 1096)
    enum AnimKeyType {
      TYPE_UNKNOWN,
      TYPE_ROT,
      TYPE_ROT_TRANS,
      TYPE_ROT_COMPRESSED,
      TYPE_ROT_TRANS_COMPRESSED
    };

    if (!strncmp(anpkblock.tag, "ANP3", 4))
      bBlockAllocInfo = true;

    char cNameBuffer[ANIM_NAME_LENGTH];
    int32 iNumAnims;
    int32 i, j;
    CAnimBlock *pAnimBlock;

    RwStreamRead(pStream, cNameBuffer, ANIM_NAME_LENGTH);
    RwStreamRead(pStream, &iNumAnims, sizeof(int32));

    pAnimBlock = GetAnimationBlock(cNameBuffer);
    if (!pAnimBlock) {
      pAnimBlock = &ms_aAnimBlocks[ms_numAnimBlocks++];
      pAnimBlock->SetName(cNameBuffer);
      pAnimBlock->m_numAnims = iNumAnims;
      pAnimBlock->m_animIndex = ms_numAnimations;
      pAnimBlock->m_firstAssocGroup = GetFirstAssocGroup(pAnimBlock->m_name);
    } else if (pAnimBlock->m_numAnims == 0) {
      pAnimBlock->m_numAnims = iNumAnims;
      pAnimBlock->m_animIndex = ms_numAnimations;
    }

    pAnimBlock->m_loaded = true;

    animIndex = pAnimBlock->m_animIndex;

    for (i = 0; i < iNumAnims; i++) {
      int32 iNumNodes;
      int32 iAllocSize;
      int32 iFlags;
      uint8 *pPreAlloc = nullptr;

      enum { CANIMBLEN_FLAG_NONE, CANIMBLEN_FLAG_COMPRESSED };

      CAnimBlendHierarchy *pAnim = &ms_aAnimations[animIndex++];

      RwStreamRead(pStream, cNameBuffer, ANIM_NAME_LENGTH);
      RwStreamRead(pStream, &iNumNodes, sizeof(int32));

      if (bBlockAllocInfo) {
        RwStreamRead(pStream, &iAllocSize, sizeof(int32));
        RwStreamRead(pStream, &iFlags, sizeof(int32));

        // an if/else, not SetCompressed(iFlags & ...): libGTASA tests iFlags at
        // 1112 (`if(` columns) and its one merged inlined SetCompressed has
        // call line 1118, the else arm's. In a function with EH, cl 13 keeps
        // the bool argument of an inline as a `$T` byte range, which the
        // colourer puts in al; the folded if/else has none, and the flag takes
        // the scratch rotation's cl (docs/symptoms/2026-11-15-0704-*)
        if (iFlags & CANIMBLEN_FLAG_COMPRESSED)
          pAnim->SetCompressed(true);
        else
          pAnim->SetCompressed(false);

        pPreAlloc = (uint8 *)CMemoryMgr::Malloc(iAllocSize, 0);
      }

      pAnim->SetName(cNameBuffer);
      pAnim->SetAnimBlock((int32)(pAnimBlock - ms_aAnimBlocks));
      pAnim->SetRunCompressed(false);
      pAnim->SetNumSequences(iNumNodes);
      pAnim->SetAnimSequences(new CAnimBlendSequence[iNumNodes]);

      bool bFirstNode = true;

      for (j = 0; j < iNumNodes; j++) {
        int32 iNumKeys, iType, iBoneTag;

        RwStreamRead(pStream, cNameBuffer, ANIM_NAME_LENGTH);
        RwStreamRead(pStream, &iType, sizeof(int32));
        RwStreamRead(pStream, &iNumKeys, sizeof(int32));
        RwStreamRead(pStream, &iBoneTag, sizeof(int32));

        CAnimBlendSequence *pAnimSeq = pAnim->GetAnimSequence(j);

        pAnimSeq->SetName(cNameBuffer);
        pAnimSeq->SetBoneTag(iBoneTag);

        if (bFirstNode) {
          bFirstNode = false;
          // an if/else (lines 1152-1155): the DWARF keeps one inlined
          // SetCompressed (line 1153) whose parameter is DW_OP_constu 0 (a
          // 1-bit piece), as this gives; the columns (iType at 1152:11, the
          // merged compare at the '||', 1152:30) fit the parenthesised compares
          if ((iType == TYPE_ROT) || (iType == TYPE_ROT_TRANS))
            pAnim->SetCompressed(false);
          else
            pAnim->SetCompressed(true);
        }

        switch (iType) {
        case TYPE_ROT:
          pAnimSeq->SetNumFrames(iNumKeys, false, false, pPreAlloc);
          RwStreamRead(pStream, &pAnimSeq->GetKeyFrame(0),
                       iNumKeys * sizeof(CAnimBlendKeyFrameNoTrans));
          if (bBlockAllocInfo)
            pPreAlloc += iNumKeys * sizeof(CAnimBlendKeyFrameNoTrans);
          break;
        case TYPE_ROT_TRANS:
          pAnimSeq->SetNumFrames(iNumKeys, true, false, pPreAlloc);
          RwStreamRead(pStream, &pAnimSeq->GetKeyFrame(0),
                       iNumKeys * sizeof(CAnimBlendKeyFrame));
          if (bBlockAllocInfo)
            pPreAlloc += iNumKeys * sizeof(CAnimBlendKeyFrame);
          break;
        case TYPE_ROT_COMPRESSED:
          pAnimSeq->SetNumFrames(iNumKeys, false, true, pPreAlloc);
          RwStreamRead(pStream, &pAnimSeq->GetCompressedKeyFrame(0),
                       iNumKeys * sizeof(CCompressedAnimBlendKeyFrameNoTrans));
          if (bBlockAllocInfo)
            pPreAlloc += iNumKeys * sizeof(CCompressedAnimBlendKeyFrameNoTrans);
          break;
        case TYPE_ROT_TRANS_COMPRESSED:
          pAnimSeq->SetNumFrames(iNumKeys, true, true, pPreAlloc);
          RwStreamRead(pStream, &pAnimSeq->GetCompressedKeyFrame(0),
                       iNumKeys * sizeof(CCompressedAnimBlendKeyFrame));
          if (bBlockAllocInfo)
            pPreAlloc += iNumKeys * sizeof(CCompressedAnimBlendKeyFrame);
          break;
        }

        if (bBlockAllocInfo)
          pAnimSeq->SetFlag(ABS_FLAG_DOESNT_OWN_KEYMEM);
      }

      if (pAnim->IsUncompressed()) {
        pAnim->RemoveQuaternionFlips();
        pAnim->CalcTotalTime();
      }
    }

    if (animIndex > ms_numAnimations)
      ms_numAnimations = animIndex;
    return;
  }

  ROUNDSIZE(anpkblock.size);

  RwStreamRead(pStream, &block, sizeof(IFFBlockHeader));

  ROUNDSIZE(block.size);

  RwStreamRead(pStream, blockData, block.size);

  CAnimBlock *pAnimBlock = GetAnimationBlock(blockData + sizeof(int32));
  if (!pAnimBlock) {
    pAnimBlock = &ms_aAnimBlocks[ms_numAnimBlocks++];
    pAnimBlock->SetName(blockData + sizeof(int32));
    pAnimBlock->m_numAnims = *(int32 *)blockData;
    pAnimBlock->m_animIndex = ms_numAnimations;
    pAnimBlock->m_firstAssocGroup = GetFirstAssocGroup(pAnimBlock->m_name);
  } else if (pAnimBlock->m_numAnims == 0) {
    pAnimBlock->m_numAnims = *(int32 *)blockData;
    pAnimBlock->m_animIndex = ms_numAnimations;
  }

  pAnimBlock->m_loaded = true;

  animIndex = pAnimBlock->m_animIndex;

  for (int32 anim = 0; anim < pAnimBlock->m_numAnims; anim++) {
    RwStreamRead(pStream, &block, sizeof(IFFBlockHeader));

    ROUNDSIZE(block.size);

    RwStreamRead(pStream, blockData, block.size);

    CAnimBlendHierarchy *pAnim = &ms_aAnimations[animIndex++];

    pAnim->SetName(blockData);
    pAnim->SetAnimBlock((int32)(pAnimBlock - ms_aAnimBlocks));

    bLoadThisAnimCompressed = bLoadCompressed;
    if (pLoadUncompressed) {
      // 'int32 i = 0;' on its own line (1313, i is const 0 in the DWARF) and a
      // while loop (its condition at column 10, 'while(' at depth 3): a for
      // loop keeps the list pointer in registers instead of reloading both
      // spilled arguments in the loop's preheader
      int32 i = 0;
      while (pLoadUncompressed[i][0] != '\0') {
        if (CKeyGen::GetUppercaseKey(pLoadUncompressed[i]) ==
            pAnim->GetHashKey())
          bLoadThisAnimCompressed = false;
        i++;
      }
    }

    pAnim->SetCompressed(bLoadThisAnimCompressed);
    pAnim->SetRunCompressed(false);

    RwStreamRead(pStream, &dganblock, sizeof(IFFBlockHeader));

    ROUNDSIZE(dganblock.size);

    RwStreamRead(pStream, &block, sizeof(IFFBlockHeader));

    ROUNDSIZE(block.size);

    RwStreamRead(pStream, blockData, block.size);

    int32 iNumNodes = *(int32 *)blockData;

    pAnim->SetNumSequences(iNumNodes);
    pAnim->SetAnimSequences(new CAnimBlendSequence[iNumNodes]);

    for (int32 node = 0; node < iNumNodes; node++) {

      RwStreamRead(pStream, &block, sizeof(IFFBlockHeader));

      ROUNDSIZE(block.size);

      RwStreamRead(pStream, &block, sizeof(IFFBlockHeader));

      ROUNDSIZE(block.size);

      RwStreamRead(pStream, blockData, block.size);

      CIFFAnimData *pIFFAnimData = (CIFFAnimData *)blockData;
      CAnimBlendSequence *pAnimSeq = pAnim->GetAnimSequence(node);

      pAnimSeq->SetName(pIFFAnimData->NodeName);

      if (block.size == sizeof(CIFFAnimData))
        pAnimSeq->SetBoneTag(pIFFAnimData->BoneTag);

      if (pIFFAnimData->NFrames) {
        bool hasScaleAndTranslation = false, hasTranslation = false;

        RwStreamRead(pStream, &block, sizeof(IFFBlockHeader));

        if (!strncmp(block.tag, "KRTS", 4)) {
          hasScaleAndTranslation = true;
          pAnimSeq->SetNumFrames(pIFFAnimData->NFrames, true,
                                 bLoadThisAnimCompressed, nullptr);
        } else if (!strncmp(block.tag, "KRT0", 4)) {
          hasTranslation = true;
          pAnimSeq->SetNumFrames(pIFFAnimData->NFrames, true,
                                 bLoadThisAnimCompressed, nullptr);
        } else if (!strncmp(block.tag, "KR00", 4)) {
          pAnimSeq->SetNumFrames(pIFFAnimData->NFrames, false,
                                 bLoadThisAnimCompressed, nullptr);
        }

        for (int32 keyframe = 0; keyframe < pAnimSeq->GetNumKeyFrames();
             keyframe++) {
          if (hasScaleAndTranslation) {
            CIFFRTSKey key;
            CQuaternion q;

            RwStreamRead(pStream, &key, sizeof(CIFFRTSKey));

            q = CQuaternion(key.quatRotation);
            q.Invert();

            if (bLoadThisAnimCompressed) {
              CCompressedAnimBlendKeyFrame &compKey =
                  pAnimSeq->GetCompressedKeyFrame(keyframe);

              CompressQuaternion(compKey.m_quatRotation, (QuaternionData &)q);
              CompressAnimTranslationVector(compKey.m_vecTranslation,
                                            key.vecTranslation);
              compKey.m_fDeltaTime = CompressKeyframeTimeFloat(key.time);
            } else {
              CAnimBlendKeyFrame &key2 = pAnimSeq->GetKeyFrame(keyframe);

              key2.m_quatRotation = (QuaternionData &)q;
              key2.m_vecTranslation = key.vecTranslation;
              key2.m_fDeltaTime = key.time;
            }
          } else if (hasTranslation) {
            CIFFRTKey key;
            CQuaternion q;

            RwStreamRead(pStream, &key, sizeof(CIFFRTKey));

            q = CQuaternion(key.quatRotation);
            q.Invert();

            if (bLoadThisAnimCompressed) {
              CCompressedAnimBlendKeyFrame &compKey =
                  pAnimSeq->GetCompressedKeyFrame(keyframe);

              CompressQuaternion(compKey.m_quatRotation, (QuaternionData &)q);

              CompressAnimTranslationVector(compKey.m_vecTranslation,
                                            key.vecTranslation);
              compKey.m_fDeltaTime = CompressKeyframeTimeFloat(key.time);
            } else {
              CAnimBlendKeyFrame &key2 = pAnimSeq->GetKeyFrame(keyframe);

              key2.m_quatRotation = (QuaternionData &)q;
              key2.m_vecTranslation = key.vecTranslation;
              key2.m_fDeltaTime = key.time;
            }
          } else {
            CIFFRKey key;
            CQuaternion q;

            RwStreamRead(pStream, &key, sizeof(CIFFRKey));

            q = CQuaternion(key.quatRotation);
            q.Invert();

            if (bLoadThisAnimCompressed) {
              CCompressedAnimBlendKeyFrame &compKey =
                  pAnimSeq->GetCompressedKeyFrame(keyframe);

              CompressQuaternion(compKey.m_quatRotation, (QuaternionData &)q);
              compKey.m_fDeltaTime = CompressKeyframeTimeFloat(key.time);
            } else {
              CAnimBlendKeyFrame &key2 = pAnimSeq->GetKeyFrame(keyframe);

              key2.m_quatRotation = (QuaternionData &)q;
              key2.m_fDeltaTime = key.time;
            }
          }
        }
      }
    }

    if (!bLoadThisAnimCompressed) {
      pAnim->RemoveQuaternionFlips();
      pAnim->CalcTotalTime();
    }
  }

  if (animIndex > ms_numAnimations)
    ms_numAnimations = animIndex;
}

void CAnimManager::LoadAnimFile(const char *pShortName) {
  char pFilename[260];
  RwStream *pStream;

  sprintf(pFilename, "%s", pShortName);

  pStream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, pFilename);

#ifdef PLATFORM_3DS
  // Buffer small animation file reads in larger chunks to reduce SD overhead.
  void *file = pStream ? pStream->Type.file.fpFile : nullptr;
  PortReadBuffered(file);
#endif

  LoadAnimFile(pStream, true, nullptr);

  RwStreamClose(pStream, nullptr);
#ifdef PLATFORM_3DS
  PortReadBufferedEnd(file);
#endif
}

void CAnimManager::RemoveLastAnimFile() {
  ms_numAnimBlocks--;
  ms_numAnimations = ms_aAnimBlocks[ms_numAnimBlocks].m_animIndex;
  for (int32 i = 0; i < ms_aAnimBlocks[ms_numAnimBlocks].m_numAnims; i++) {
    CAnimBlendHierarchy *pAnim =
        &ms_aAnimations[ms_aAnimBlocks[ms_numAnimBlocks].m_animIndex + i];
    pAnim->Shutdown();
  }
  ms_aAnimBlocks[ms_numAnimBlocks].m_loaded = false;
}

void CAnimManager::RemoveAnimBlock(int32 index) {
  CAnimBlock *pAnimBlock = &ms_aAnimBlocks[index];
  int32 i;

  for (i = 0; i < ms_numAnimAssocDefinitions; i++) {
    if (ms_aAnimAssocGroups[i].GetAnimBlock() == pAnimBlock)
      ms_aAnimAssocGroups[i].DestroyAssociations();
  }

  for (i = 0; i < pAnimBlock->m_numAnims; i++) {
    CAnimBlendHierarchy *pAnim = &ms_aAnimations[pAnimBlock->m_animIndex + i];
    pAnim->Shutdown();
  }

  pAnimBlock->m_loaded = false;
  pAnimBlock->m_numRefs = 0;
}

void CAnimManager::AddAnimBlockRef(int32 index) {
  CAnimBlock *pAnimBlock = &ms_aAnimBlocks[index];
  pAnimBlock->m_numRefs++;
}

void CAnimManager::RemoveAnimBlockRef(int32 index) {
  CAnimBlock *pAnimBlock = &ms_aAnimBlocks[index];
  pAnimBlock->m_numRefs--;
}

void CAnimManager::RemoveAnimBlockRefWithoutDelete(int32 index) {
  CAnimBlock *pAnimBlock = &ms_aAnimBlocks[index];
  pAnimBlock->m_numRefs--;
}

int32 CAnimManager::GetNumRefsToAnimBlock(int32 index) {
  CAnimBlock *pAnimBlock = &ms_aAnimBlocks[index];
  return pAnimBlock->m_numRefs;
}
