#pragma once

#include "BaseModelInfo.h"

#define MI_ATOMIC_SPECIAL_MASK 0x7800
#define MI_ATOMIC_SPECIAL_SHIFT 11
#define MI_IS_UPGRADE 0x8000
#define MI_REPLACEMENT_UPGRADE 0x100
#define MI_UPGRADE_ID_SHIFT 10
#define MI_ATOMIC_TREE 1
#define MI_ATOMIC_PALMTREE 2
#define MI_ATOMIC_CODEGLASS 4
#define MI_ATOMIC_ARTISTGLASS 5
#define MI_ATOMIC_TAG 6
#define MI_ATOMIC_GARAGEDOOR 7
#define MI_ATOMIC_CRANE 9
#define MI_ATOMIC_NO_COVER 11
#define MI_DONT_COLLIDE_WITH_FLYER 0x400
#define MI_ATOMIC_DISPLAY_WET_ONLY 10
#define MI_WET_ROAD_REFLECTION 0x100
#define MI_REPLACEMENT_UPGRADE 0x100
#define MI_UPGRADE_ID_SHIFT 10

#define MI_PLANT_FRIENDLY 0x200
// the upgrade id's bits (VEH_UPGRADE_* or a CAR_* node), MI_UPGRADE_ID_SHIFT
// up. Real name unknown
#define MI_UPGRADE_ID_MASK 0x7c00 // real name unknown
// SetupVehicleUpgradeFlags' name prefixes, each table ended by a NULL. Real
// names unknown: Android has the literals
#define NUM_UPGRADE_PREFIXES 13    // real name unknown
#define NUM_REPLACEMENT_PREFIXES 8 // real name unknown

// Each run of member functions is in libGTASA's DWARF declaration order, the
// order of the original's copies of the inline bodies (cl 13 writes them out in
// definition order; the virtuals keep the vtable's order)
class CAtomicModelInfo : public CBaseModelInfo {
public:
  CAtomicModelInfo() {}
  CAtomicModelInfo *AsAtomicModelInfoPtr() override { return this; }
  void Init() override;
  RwObject *CreateInstance() override;
  RwObject *CreateInstance(RwMatrix *pMatrix) override;
  void DeleteRwObject() override;
  uint8 GetModelType() override { return MI_TYPE_ATOMIC; }
  int32 GetRwModelType() override { return rpATOMIC; }
  virtual void SetAtomic(RpAtomic *pAtomic);
  RpAtomic *GetAtomic() { return (RpAtomic *)m_pRwObject; }
  RpAtomic *GetAtomicFromDistance(float dist);
  uint32 GetWetRoadReflection() const {
    return m_flags & MI_WET_ROAD_REFLECTION;
  }
  void SetWetRoadReflection(uint32 useWetRoadReflection) {
    if (useWetRoadReflection)
      m_flags |= MI_WET_ROAD_REFLECTION;
    else
      m_flags &= ~MI_WET_ROAD_REFLECTION;
  }
  uint32 GetIsCodeGlass() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_CODEGLASS
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsCodeGlass(uint32 isGeneric) {
    if (isGeneric)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_CODEGLASS << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetIsArtistGlass() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_ARTISTGLASS
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsArtistGlass(uint32 isGeneric) {
    if (isGeneric)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_ARTISTGLASS << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetIsPlantFriendly() const { return m_flags & MI_PLANT_FRIENDLY; }
  void SetIsPlantFriendly(uint32 isPFriendly) {
    if (isPFriendly)
      m_flags |= MI_PLANT_FRIENDLY;
    else
      m_flags &= ~MI_PLANT_FRIENDLY;
  }
  uint32 GetIsTag() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_TAG
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsTag(uint32 isGeneric) {
    if (isGeneric)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_TAG << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetIsGarageDoor() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_GARAGEDOOR
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsGarageDoor(uint32 isGarageDoor) {
    if (isGarageDoor)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_GARAGEDOOR << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetIsTree() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_TREE
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsTree(uint32 isGeneric) {
    if (isGeneric)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_TREE << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetIsPalmTree() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_PALMTREE
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsPalmTree(uint32 isGeneric) {
    if (isGeneric)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_PALMTREE << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetDontCollideWithFlyer() const {
    return m_flags & MI_DONT_COLLIDE_WITH_FLYER;
  }
  void SetDontCollideWithFlyer(uint32 isGeneric) {
    if (isGeneric)
      m_flags |= MI_DONT_COLLIDE_WITH_FLYER;
    else
      m_flags &= ~MI_DONT_COLLIDE_WITH_FLYER;
  }
  uint32 GetIsAnyTree() const { return GetIsTree() || GetIsPalmTree(); }
  uint32 GetIsCrane() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_CRANE
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  // libGTASA's DWARF declares this (AtomicModelInfo.h:103); no libGTASA unit
  // defines it
  void SetIsCrane(uint32);
  uint32 GetIsDisplayInWetOnly() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_DISPLAY_WET_ONLY
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetIsDisplayInWetOnly(uint32 isDisplayWet) {
    if (isDisplayWet)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_DISPLAY_WET_ONLY << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetDoesNotProvideCover() const {
    return (m_flags & MI_ATOMIC_SPECIAL_MASK) == MI_ATOMIC_NO_COVER
                                                     << MI_ATOMIC_SPECIAL_SHIFT;
  }
  void SetDoesNotProvideCover(uint32 Arg) {
    if (Arg)
      m_flags = (m_flags & ~MI_ATOMIC_SPECIAL_MASK) |
                MI_ATOMIC_NO_COVER << MI_ATOMIC_SPECIAL_SHIFT;
  }
  uint32 GetIsUpgrade() const { return m_flags & MI_IS_UPGRADE; }
  uint32 GetIsReplacementUpgrade() const {
    return m_flags & MI_REPLACEMENT_UPGRADE;
  }
  uint32 GetUpgradeId() const {
    return (m_flags & MI_UPGRADE_ID_MASK) >> MI_UPGRADE_ID_SHIFT;
  }
  void SetupVehicleUpgradeFlags(const char *pName);
};

class CDamageAtomicModelInfo : public CAtomicModelInfo {
protected:
  RpAtomic *m_pDamageAtomic;
  static bool m_bCreateDamagedVersion;

public:
  static void SetCreateDamagedVersion(bool bDamaged) {
    m_bCreateDamagedVersion = bDamaged;
  }
  CDamageAtomicModelInfo() {}
  CDamageAtomicModelInfo *AsDamageAtomicModelInfoPtr() override { return this; }
  void Init() override;
  void SetDamagedAtomic(RpAtomic *pAtomic);
  // libGTASA's DWARF declares this (AtomicModelInfo.h:136); no libGTASA unit
  // defines it
  RpAtomic *GetDamagedAtomic();
  RwObject *CreateInstance() override;
  RwObject *CreateInstance(RwMatrix *pMatrix) override;
  void DeleteRwObject() override;
};
