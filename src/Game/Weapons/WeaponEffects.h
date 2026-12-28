// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rwcore.h>

#include "../Core/dma.h"
#include "../Maths/Vector.h"

// gCrossHair's crosshairs, one per player, and how long (milliseconds) ClearCrossHair leaves one showing. Real names
// unknown: Android has the literals
#define NUM_CROSSHAIRS 2  // real name unknown
#define CROSSHAIR_CLEAR_TIME 400  // real name unknown

// from the DWARF (Weapons/WeaponEffects.h:23): CWeaponEffects::m_type, the crosshair's kind (on foot, or a
// flying vehicle's lock-on)
enum
{
    TARGET_STANDARD,
    TARGET_FLIGHT,
};

class CWeaponEffects
{
public:
    bool m_bRender;
    uint32 clearTargetTimer;
    CVector m_vecTargetPos;
    uint8 m_red;
    uint8 m_green;
    uint8 m_blue;
    uint8 m_alpha;
    float m_fScale;
    float m_fRotate;
    float m_fRadius;
    float m_bLockedOn;
    uint8 m_type;
    CWeaponEffects();
    ~CWeaponEffects();
    static void Init();
    static void Shutdown();
    static bool8 IsLockedOn(Int32 Index);
    static void MarkTarget(Int32 Index, CVector vecTargetPos, uint8 red, uint8 green, uint8 blue, uint8 alpha,
                           float fScale, uint8 type);
    static void ClearCrossHair(Int32 Index);
    static void ClearCrossHairs();
    static void ClearCrossHairImmediately(Int32 Index);
    static void ClearAllCrosshairs();
    static void Render();
};

extern CWeaponEffects gCrossHair[NUM_CROSSHAIRS];
