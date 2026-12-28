// The render queue's commands: RQCOMMAND(name, size) for each, in RQCommand's order. size is the bytes a
// command's data takes in the queue, -1 when it varies. Where the data holds pointers, the arm64 original counts 8
// bytes for each (sizeof(void *)), except in rqFree, rqCopy and rqVertexStateCreate, which keep armv7's numbers. The
// line of each entry is the original's (from the DWARF line table).




RQCOMMAND(rqVertexBufferSelect, sizeof(void *))
RQCOMMAND(rqVertexBufferCreate, sizeof(void *))
RQCOMMAND(rqVertexBufferUpdate, -1)
RQCOMMAND(rqVertexBufferCPU, -1)
RQCOMMAND(rqVertexBufferDelete, sizeof(void *))


RQCOMMAND(rqIndexBufferSelect, sizeof(void *))
RQCOMMAND(rqIndexBufferCreate, sizeof(void *))
RQCOMMAND(rqIndexBufferUpdate, -1)
RQCOMMAND(rqIndexBufferCPU, -1)
RQCOMMAND(rqIndexBufferDelete, sizeof(void *))


RQCOMMAND(rqVertexStateCreate, 152)
RQCOMMAND(rqVertexStateApply, sizeof(void *))
RQCOMMAND(rqVertexStateDelete, sizeof(void *))


RQCOMMAND(rqSetVertexDescription, 144)

RQCOMMAND(rqDrawIndexed, 8 + sizeof(void *))
RQCOMMAND(rqDrawNonIndexed, 12)

RQCOMMAND(rqBuildShader, 3 * sizeof(void *) + 4)
RQCOMMAND(rqSelectShader, -1)
RQCOMMAND(rqDeleteShader, sizeof(void *))





RQCOMMAND(rqInitTexture, sizeof(void *))
RQCOMMAND(rqTextureMipMode, sizeof(void *) + 4)
RQCOMMAND(rqTextureWrap, sizeof(void *) + 8)
RQCOMMAND(rqTextureMip, -1)
RQCOMMAND(rqTextureAniso, sizeof(void *) + 4)
RQCOMMAND(rqSelectTexture, sizeof(void *) + 4)
RQCOMMAND(rqDeleteTexture, sizeof(void *))


RQCOMMAND(rqTargetCreate, sizeof(void *))
RQCOMMAND(rqTargetSelect, sizeof(void *))
RQCOMMAND(rqTargetDelete, sizeof(void *))



RQCOMMAND(rqTargetViewport, 16)
RQCOMMAND(rqTargetClear, 28)
RQCOMMAND(rqTargetScissor, 16)


RQCOMMAND(rqEnableDepthRead, 4)
RQCOMMAND(rqEnableDepthWrite, 4)
RQCOMMAND(rqEnableBlend, 4)
RQCOMMAND(rqBlendFunc, 8)
RQCOMMAND(rqDepthFunc, 4)
// PC: the stencil test (RenderQueue.h): on or off; the comparison (an RQDepthFunc), its reference and mask; the
// three RQStencilOps (stencil fail, depth fail, pass); the write mask
RQCOMMAND(rqEnableStencil, 4)
RQCOMMAND(rqStencilFunc, 12)
RQCOMMAND(rqStencilOp, 12)
RQCOMMAND(rqStencilWriteMask, 4)
RQCOMMAND(rqSetCull, 4)
RQCOMMAND(rqDisableCull, 4)
RQCOMMAND(rqSetAlphaTest, 8)
RQCOMMAND(rqSetZBias, 4)
RQCOMMAND(rqSetWindingOrder, 4)
RQCOMMAND(rqColorWriteMask, 4)  // PC: the colour write mask (RenderQueue.h)
RQCOMMAND(rqAlphaToCoverage, 4)  // #5749: alpha to coverage (RenderQueue.h)

RQCOMMAND(rqFree, 4)
RQCOMMAND(rqCopy, 12)


RQCOMMAND(rqInit, 0)
RQCOMMAND(rqReadPixels, 20)
RQCOMMAND(rqSwapBuffers, 0)
RQCOMMAND(rqDebugMarker, 0)
RQCOMMAND(rqShutdown, 0)
RQCOMMAND(rqCleanup, 0)
// PC: the port's own
RQCOMMAND(rqTextureFromBackBuffer, sizeof(void *) + 32)
RQCOMMAND(rqSceneBegin, 4)  // #5816: the render scale
RQCOMMAND(rqSceneEnd, 0)
RQCOMMAND(rqScreenshot, 0)  // #5829: F12's
