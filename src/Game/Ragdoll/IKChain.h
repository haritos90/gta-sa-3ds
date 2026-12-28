#pragma once

#include "../Core/dma.h"
#include "../Effects/fxList.h"
#include "BoneNode.h"

// IKChainManager_c::LookAt's usual look time (ms), speed, blend time (ms) and
// priority, which most of its callers pass. Real names unknown: Android has the
// literals
#define LOOK_AT_DEFAULT_TIME 2000      // real name unknown
#define LOOK_AT_DEFAULT_SPEED 0.25f    // real name unknown
#define LOOK_AT_DEFAULT_BLEND_TIME 500 // real name unknown
#define LOOK_AT_DEFAULT_PRIORITY 3     // real name unknown
// IKChainManager_c's pool of IK chains. Real name unknown: Android has the
// literal
#define NUM_IK_CHAINS 32 // real name unknown

struct AnimBlendFrameData;
class BoneNode_c;
class CEntity;
class CPed;
class CVector;
class IKChain_c;

class IKChain_c : public ListItem_c {
  CPed *m_pPed;
  int32 m_numBoneNodes;
  BoneNode_c **m_ppBoneNodes;
  RwMatrix *m_pPivotWldMat;
  float m_blend;
  static BoneInfo_t ms_boneInfos[NUM_BONE_INFOS];
  int16 m_effectorBoneTag;
  RwV3d m_effectorVec;
  int16 m_pivotBoneTag;
  CEntity *m_pEntity;
  int32 m_offsetBoneTag;
  RwV3d m_offsetPos;
  float m_speed;
  RwV3d m_targetPos;
  bool8 m_updateTarget;
  uint8 m_slotId;
  int8 m_priority;

public:
  IKChain_c();
  ~IKChain_c();
  bool8 Init(const char *idString, int32 slotId, CPed *pPed,
             int32 effectorBoneTag, RwV3d effectorVec, int32 pivotBoneTag,
             CEntity *pEntity, int32 offsetBoneTag, RwV3d offsetPos,
             float speed, int32 priority);
  void Exit();
  void Update(float deltaTime);
  void SetBlend(float blend);
  void SetOffsetBoneTag(int32 offsetBoneTag);
  void SetOffsetPos(RwV3d offsetPos);
  void ClampLimits(int32 boneTag, bool8 xAxis, bool8 yAxis, bool8 zAxis,
                   int32 current);
  void GetLimits(int32 boneTag, int32 axis, float *min, float *max);
  void SetLimits(int32 boneTag, int32 axis, float min, float max);
  float GetBoneSpeed(int32 boneTag);
  void SetBoneSpeed(int32 boneTag, float speed);
  int32 GetPriority();
  void UpdateEntity(CEntity *pEntity);
  void UpdateOffset(int32 offsetBoneTag, RwV3d offsetPos);
  void UpdateTarget(bool8 update);
  bool8 IsFacingTarget();
  bool8 IsAtTarget(float range, float *dist);
  CPed *GetParentPed() { return m_pPed; }

private:
  void SetupBones(int32 effectorBoneTag, RwV3d effectorVec, int32 pivotBoneTag,
                  AnimBlendFrameData *frameData);
  void MoveBonesToTarget();
  BoneNode_c *GetBoneNodeFromTag(int32 boneTag);

  // IKChainManager_c reads m_slotId (not in the DWARF)
  friend class IKChainManager_c;
};

class IKChainManager_c {
  IKChain_c m_ikChains[NUM_IK_CHAINS];
  List_c m_ikChainList;
  List_c m_ikChainPool;

public:
  IKChainManager_c();
  ~IKChainManager_c();
  bool8 Init();
  void Exit();
  void Reset();
  void Update(float deltaTime);
  IKChain_c *AddIKChain(const char *idString, int32 slotId, CPed *pPed,
                        int32 effectorBoneTag, RwV3d effectorVec,
                        int32 pivotBoneTag, CEntity *pEntity,
                        int32 offsetBoneTag, RwV3d offsetPos, float speed,
                        int32 priority);
  void RemoveIKChain(IKChain_c *pIKChain);
  bool8 CanAccept(CPed *pPed, float range);
  bool8 CanAcceptLookAt(CPed *pPed);
  void LookAt(const char *idString, CPed *pPed, CEntity *pEntity, int32 time,
              int32 offsetBoneTag, RwV3d *pOffsetPos, bool8 useTorso,
              float speed, int32 blendTime, int32 priority, bool8 fromScript);
  bool8 IsLooking(CPed *pPed);
  CEntity *GetLookAtEntity(CPed *pPed);
  void GetLookAtOffset(CPed *pPed, CVector *pOffset);
  // The default blend time is from the calls that leave it out
  // (CanAcceptLookAt, LookAt)
  void AbortLookAt(CPed *pPed, int32 blendTime = 250);
  void PointArm(const char *idString, int32 armId, CPed *pPed, CEntity *pEntity,
                int32 offsetBoneTag, RwV3d *pOffsetPos, float speed,
                int32 blendTime, float cullDist);
  bool8 IsArmPointing(int32 armId, CPed *pPed);
  void AbortPointArm(int32 armId, CPed *pPed, int32 blendTime);
  bool8 IsFacingTarget(CPed *pPed, int32 slotId);
};

// Defined in IKChain.cpp.
extern IKChainManager_c g_ikChainMan;
