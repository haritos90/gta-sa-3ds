#include "TempColModels.h"
#include "ColModel.h"
// for MIN_HORIZONTAL_ACCEL: the original's file works it out at startup
// (849450)
#include "../Core/Camera.h"

CColModel CTempColModels::ms_colModelBBox;
CColModel CTempColModels::ms_colModelCutObj[NUM_CUTOBJ_COLMODELS];
CColModel CTempColModels::ms_colModelPed1;
CColModel CTempColModels::ms_colModelPed2;
CColModel CTempColModels::ms_colModelDoor1;
CColModel CTempColModels::ms_colModelBumper1;
CColModel CTempColModels::ms_colModelPanel1;
CColModel CTempColModels::ms_colModelBonnet1;
CColModel CTempColModels::ms_colModelBoot1;
CColModel CTempColModels::ms_colModelWheel1;
CColModel CTempColModels::ms_colModelBodyPart1;
CColModel CTempColModels::ms_colModelBodyPart2;
CColModel CTempColModels::ms_colModelWeapon;

void CTempColModels::Shutdown() {
  ms_colModelBBox.RemoveCollisionVolumes();
  ms_colModelPed1.RemoveCollisionVolumes();
  ms_colModelPed2.RemoveCollisionVolumes();
  ms_colModelDoor1.RemoveCollisionVolumes();
  ms_colModelBumper1.RemoveCollisionVolumes();
  ms_colModelPanel1.RemoveCollisionVolumes();
  ms_colModelBonnet1.RemoveCollisionVolumes();
  ms_colModelBoot1.RemoveCollisionVolumes();
  ms_colModelWheel1.RemoveCollisionVolumes();
  ms_colModelBodyPart1.RemoveCollisionVolumes();
  ms_colModelBodyPart2.RemoveCollisionVolumes();
  ms_colModelWeapon.RemoveCollisionVolumes();

  for (UInt32 i = 0; i < NUM_CUTOBJ_COLMODELS; i++)
    ms_colModelCutObj[i].RemoveCollisionVolumes();
}
