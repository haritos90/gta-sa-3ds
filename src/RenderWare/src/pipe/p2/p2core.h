#pragma once

#include <rwcore.h>

/* functions and globals (defined in p2core.c) that other files use, not in the
 * SDK's headers */
extern RxHeap *_rxHeapGlobal;
RxPipelineNode *PipelineNodeDestroy(RxPipelineNode *node, RxPipeline *pipeline);
