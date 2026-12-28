#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"

RwBool PipelinePluginAttach();
const uint32 GetPipelineID(RpAtomic *pAtomic);
uint32 SetPipelineID(RpAtomic *pAtomic, uint32 pipelineID);
