#pragma once
// PC: PC's effectPipes.h (src/RenderWare/plugin/matfx), whose material data
// PC's rpmatfx.c builds, with the bump map's and dual pass's data from its D3D9
// header (effectPipesD3D9.h: the same as Android's effectPipesMBR.h's). Its
// functions are C's: rpmatfx.c calls into effectPipesMBR.cpp
#include "../../../../rwmbr_pc.h"
#include <rpcriter.h>
#include <rpmatfx.h>
extern "C" {
#include "plugin/matfx/effectPipes.h"
}
