#pragma once

#include "../Core/dma.h"

// the height above the given point that GivePlayerRemoteControlledCar looks for
// the ground from, and the remote-controlled car's cruise speed. Real names
// unknown: Android has the literals
#define REMOTE_CAR_GROUND_PROBE_HEIGHT 2.0f // real name unknown
#define REMOTE_CAR_CRUISE_SPEED 9           // real name unknown

class CVehicle;

class CRemote {
public:
  static void GivePlayerRemoteControlledCar(float CoorX, float CoorY,
                                            float CoorZ, float Orientation,
                                            uint16 nModelIndex);
  static void TakeRemoteControlledCarFromPlayer(bool bCreateExplosion);
  static void TakeRemoteControlOfCar(CVehicle *pVehicle);
};
