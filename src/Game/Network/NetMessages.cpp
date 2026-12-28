#include <stddef.h>

#include "../Animation/AnimBlendAssociation.h"
#include "../Control/phones.h"
#include "../Peds/Ped.h"
#include "../Task/TaskAnims.h"
#include "../Task/TaskAttack.h"
#include "../Task/TaskBasic.h"
#include "../Task/TaskCar.h"
#include "../Task/TaskCarAccessories.h"
#include "../Task/TaskCollisionResponse.h"
#include "../Task/TaskEmergencyServices.h"
#include "../Task/TaskJumpFall.h"
#include "../Task/TaskPolice.h"
#include "../Task/TaskSecondary.h"
#include "../Vehicles/Automobile.h"

// The animation callbacks a network message can name, by index (0 is none)
#define NUM_CB_FUNCTIONS 45 // name ours, not the original's (unconfirmed)

CAnimBlendAssocationCallback CBArray[NUM_CB_FUNCTIONS] = {
    nullptr,
    PhonePutDownCB,
    PhonePickUpCB,
    CPed::FinishJumpCB,
    CPed::RestoreHeadingRateCB,
    CDefaultAnimCallback::DefaultAnimCB,
    CTaskSimpleAnim::FinishRunAnimCB,
    CTaskSimpleThrowProjectile::FinishAnimThrowProjectileCB,
    CTaskSimpleBeKickedOnGround::FinishAnimBeKickedOnGroundCB,
    CTaskSimpleBeHitWhileMoving::FinishAnimBeHitWhileMovingCB,
    CTaskSimpleBeHit::FinishAnimBeHitCB,
    CTaskSimpleGetUp::FinishAnimGetUpCB,
    CTaskSimpleFall::FinishAnimFallCB,
    CTaskSimpleJump::FinishAnimLaunchCB,
    CTaskSimpleDie::FinishAnimDieCB,
    CTaskSimpleSitDown::FinishAnimSitDownCB,
    CTaskSimpleStandUp::FinishAnimStandUpCB,
    CTaskSimpleTurn180::FinishAnimTurn180CB,
    CTaskSimpleCarDrive::FinishAnimCloseDoorRollingCB,
    CTaskSimpleCarAlign::FinishAnimCarAlignCB,
    CTaskSimpleCarOpenDoorFromOutside::FinishAnimCarOpenDoorFromOutsideCB,
    CTaskSimpleCarOpenLockedDoorFromOutside::
        FinishAnimCarOpenLockedDoorFromOutsideCB,
    CTaskSimplePickUpBike::FinishAnimPickUpBikeCB,
    CTaskSimpleCarCloseDoorFromInside::FinishAnimCarCloseDoorFromInsideCB,
    CTaskSimpleCarCloseDoorFromOutside::FinishAnimCarCloseDoorFromOutsideCB,
    CTaskSimpleCarGetIn::FinishAnimCarGetInCB,
    CTaskSimpleCarShuffle::FinishAnimCarShuffleCB,
    CTaskSimpleCarGetOut::FinishAnimCarGetOutCB,
    CTaskSimpleCarJumpOut::FinishAnimCarJumpOutCB,
    CTaskSimpleCarSlowDragPedOut::FinishAnimCarSlowDragPedOutCB,
    CTaskSimpleCarSlowBeDraggedOut::FinishAnimCarSlowBeDraggedOutCB,
    CTaskSimpleBikeJacked::FinishAnimBikeHitCB,
    CTaskSimpleHitHead::FinishAnimHitHeadCB,
    CTaskSimpleEvasiveStep::FinishAnimEvasiveStepCB,
    CTaskSimpleEvasiveDive::FinishAnimEvasiveDiveCB,
    CTaskSimpleGiveCPR::FinishGiveCPRAnimCB,
    CTaskSimpleArrestPed::FinishAnimArrestPedCB,
    CTaskSimpleShakeFist::FinishAnimShakeFistCB,
    CTaskSimpleInAir::DeleteInAirAnimCB,
    CTaskSimpleLand::FinishAnimLandCB,
    CTaskSimpleFight::FinishMeleeAnimCB,
    CTaskSimpleHoldEntity::FinishAnimHoldEntityCB,
    CTaskSimpleUseGun::FinishGunAnimCB,
    nullptr,
    nullptr,
};

UInt8 FindCBFunctionID(CAnimBlendAssocationCallback F) {
  Int32 C;

  for (C = 0; C < NUM_CB_FUNCTIONS; C++) {
    if (F == CBArray[C])
      return C;
  }

  return 0;
}

CAnimBlendAssocationCallback FindCBFunction(UInt8 ID) { return CBArray[ID]; }

// a panel's status's place in m_Panels, and its status in a m_Panels
#define PANEL_SHIFT(Panel) ((Panel) * DT_PANEL_STATUS_BITS) // real name unknown
#define PANEL_STATUS(Panels, Panel)                                            \
  (((Panels) >> PANEL_SHIFT(Panel)) & DT_PANEL_STATUS_MASK) // real name unknown

// PanelDamage is a CDamageManager::m_Panels: a 4-bit status per panel (ePanels)
// at bit 4 * panel. Copy each panel's status that differs and let the car show
// it; the rear panels have no SetPanelDamage. Comparing the masked words, as
// Android's source has it, gives and/and/cmp for every panel, where this asm
// tests (m_Panels ^ PanelDamage) for all but the first: comparing the panels'
// shifted-down statuses gives that.
void ApplyPanelDamageToCar(UInt32 PanelDamage, CAutomobile *pVeh,
                           bool bDontSpawnStuff) {
  UInt32 Mask;

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(FRONT_LEFT_PANEL);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, FRONT_LEFT_PANEL) !=
      PANEL_STATUS(PanelDamage, FRONT_LEFT_PANEL)) {
    pVeh->Damage.m_Panels = (pVeh->Damage.m_Panels & ~Mask) |
                            (PANEL_STATUS(PanelDamage, FRONT_LEFT_PANEL)
                             << PANEL_SHIFT(FRONT_LEFT_PANEL));
    pVeh->SetPanelDamage(FRONT_LEFT_PANEL, bDontSpawnStuff);
  }

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(FRONT_RIGHT_PANEL);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, FRONT_RIGHT_PANEL) !=
      PANEL_STATUS(PanelDamage, FRONT_RIGHT_PANEL)) {
    pVeh->Damage.m_Panels = (pVeh->Damage.m_Panels & ~Mask) |
                            (PANEL_STATUS(PanelDamage, FRONT_RIGHT_PANEL)
                             << PANEL_SHIFT(FRONT_RIGHT_PANEL));
    pVeh->SetPanelDamage(FRONT_RIGHT_PANEL, bDontSpawnStuff);
  }

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(REAR_LEFT_PANEL);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, REAR_LEFT_PANEL) !=
      PANEL_STATUS(PanelDamage, REAR_LEFT_PANEL)) {
    pVeh->Damage.m_Panels = (pVeh->Damage.m_Panels & ~Mask) |
                            (PANEL_STATUS(PanelDamage, REAR_LEFT_PANEL)
                             << PANEL_SHIFT(REAR_LEFT_PANEL));
  }

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(REAR_RIGHT_PANEL);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, REAR_RIGHT_PANEL) !=
      PANEL_STATUS(PanelDamage, REAR_RIGHT_PANEL)) {
    pVeh->Damage.m_Panels = (pVeh->Damage.m_Panels & ~Mask) |
                            (PANEL_STATUS(PanelDamage, REAR_RIGHT_PANEL)
                             << PANEL_SHIFT(REAR_RIGHT_PANEL));
  }

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(WINDSCREEN_PANEL);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, WINDSCREEN_PANEL) !=
      PANEL_STATUS(PanelDamage, WINDSCREEN_PANEL)) {
    pVeh->Damage.m_Panels = (pVeh->Damage.m_Panels & ~Mask) |
                            (PANEL_STATUS(PanelDamage, WINDSCREEN_PANEL)
                             << PANEL_SHIFT(WINDSCREEN_PANEL));
    pVeh->SetPanelDamage(WINDSCREEN_PANEL, bDontSpawnStuff);
  }

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(FRONT_BUMPER);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, FRONT_BUMPER) !=
      PANEL_STATUS(PanelDamage, FRONT_BUMPER)) {
    pVeh->Damage.m_Panels =
        (pVeh->Damage.m_Panels & ~Mask) |
        (PANEL_STATUS(PanelDamage, FRONT_BUMPER) << PANEL_SHIFT(FRONT_BUMPER));
    pVeh->SetBumperDamage(FRONT_BUMPER, bDontSpawnStuff);
  }

  Mask = DT_PANEL_STATUS_MASK << PANEL_SHIFT(REAR_BUMPER);
  if (PANEL_STATUS(pVeh->Damage.m_Panels, REAR_BUMPER) !=
      PANEL_STATUS(PanelDamage, REAR_BUMPER)) {
    pVeh->Damage.m_Panels =
        (pVeh->Damage.m_Panels & ~Mask) |
        (PANEL_STATUS(PanelDamage, REAR_BUMPER) << PANEL_SHIFT(REAR_BUMPER));
    pVeh->SetBumperDamage(REAR_BUMPER, bDontSpawnStuff);
  }
}
