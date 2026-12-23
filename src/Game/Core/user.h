#pragma once

#include "dma.h"
#include "../Control/onsctime.h"

class CVehicle;
class CZone;

// the frames a zone's name counts down from once the player is in it (CPlaceName::Timer). Real name unknown: Android
// has the literal
#define PLACE_NAME_TIMER_FRAMES 250  // real name unknown

class CPlaceName
{
    CZone *pNavZone;
    UInt16 Timer;
public:
    CPlaceName();
    void Init();
    GxtChar *GetForMap(float x, float y);
#ifdef PLATFORM_3DS
    // Name of the district the player is in, or NULL when there is none.
    GxtChar *GetCurrentName();
#endif
    void Process();
    void ProcessAfterFrontEndShutDown();
    void Display();
};

class CCurrentVehicle
{
    CVehicle *pCurrentVehicle;
public:
    CCurrentVehicle();
    void Init();
    void Process();
    void Display();
};

class CUserDisplay
{
public:
    static CPlaceName PlaceName;
    static COnscreenTimer OnscnTimer;
    static CCurrentVehicle CurrentVehicle;
    static void Init();
    static void Process();
};
