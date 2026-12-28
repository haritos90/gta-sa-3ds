#pragma once

#include "../Core/dma.h"

class CEntity;

// Stubbed on PC as on Android: every function is empty or returns false.
class CBridge
{
public:
    // As Android has them; bridge.cpp defines them (969018-969040), though nothing on PC reads them.
    static UInt32 TimeOfBridgeBecomingOperational;
    static Int32 State;
    static Int32 OldState;
    static float OldLift;
    static CEntity *pLiftPart;
    static CEntity *pLiftRoad;
    static CEntity *pWeight;
    static float DefaultZLiftPart;
    static float DefaultZLiftRoad;
    static float DefaultZLiftWeight;

    static void Init();
    static void Update();
    static bool ShouldLightsBeFlashing();
    static bool ThisIsABridgeObjectMovingUp(UInt32 MI);
};
