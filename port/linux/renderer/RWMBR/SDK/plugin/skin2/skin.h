#pragma once
// PC: PC's skin.h (src/RenderWare/plugin/skin2), whose RpSkin and
// _rpSkinGlobals PC's rpskin.c builds, with its D3D9 platform structs
// (skind3d9.h: the same fields as Android's and more). Its functions are C's:
// rpskin.c and skind3d9plain.c call into skinmbr.cpp
#include "../../../../rwmbr_pc.h"
#include <rphanim.h>
#include <rpskin.h>
extern "C" {
#include "plugin/skin2/skin.h"
}
