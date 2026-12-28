// PC: RWMBR's palette quantiser is RenderWare 3.6's public one on PC
// (rwcore.h's RwPalQuant, driver/common/palquant.c)
#pragma once

#include "../../os/mbr/ostypes.h"

using rwPalQuant = RwPalQuant;

#define _rwPalQuantInit RwPalQuantInit
#define _rwPalQuantAddImage RwPalQuantAddImage
#define _rwPalQuantResolvePalette RwPalQuantResolvePalette
#define _rwPalQuantMatchImage RwPalQuantMatchImage
#define _rwPalQuantTerm RwPalQuantTerm
