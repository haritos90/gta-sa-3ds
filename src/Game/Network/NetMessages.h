// NetMessages.cpp's functions that other units call. Android declares these
// where it calls them; this is their home, with NetMessages.cpp's signatures.
#pragma once

#include "../Core/dma.h"

class CAutomobile;

void ApplyPanelDamageToCar(UInt32 PanelDamage, CAutomobile *pVeh,
                           bool bDontSpawnStuff);
