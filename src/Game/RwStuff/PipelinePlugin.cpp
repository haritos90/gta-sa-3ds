#include "PipelinePlugin.h"

#define rwID_PIPELINEPLUGIN 0x0253F2F3

static RwInt32 gPluginOffset = -1;

static void *PipelineConstructor(void *atomic, RwInt32 offset, RwInt32 size) {
  if (gPluginOffset > 0) {
    uint32 *pipelineID = (uint32 *)((RwUInt8 *)atomic + gPluginOffset);
    *pipelineID = 0;
  }

  return atomic;
}

static void *PipelineCopy(void *pDst, const void *pSrc, RwInt32 offset,
                          RwInt32 size) {
  *(uint32 *)((RwUInt8 *)pDst + gPluginOffset) =
      *(const uint32 *)((const RwUInt8 *)pSrc + gPluginOffset);
  return pDst;
}

static RwStream *PipelineStreamRead(RwStream *pStream, RwInt32 len, void *pData,
                                    RwInt32 offset, RwInt32 size) {
  char *pipelineID = (char *)pData + gPluginOffset;

  RwStreamRead(pStream, pipelineID, len);

  return pStream;
}

// unlike Android's, this build's gives the ID's size whatever it holds, and
// there's no write callback
static RwInt32 PipelineStreamGetSize(const void *pData, RwInt32 offset,
                                     RwInt32 size) {
  return sizeof(uint32);
}

RwBool PipelinePluginAttach() {
  gPluginOffset =
      RpAtomicRegisterPlugin(sizeof(uint32), rwID_PIPELINEPLUGIN,
                             PipelineConstructor, NULL, PipelineCopy);

  if (gPluginOffset != -1) {
    if (RpAtomicRegisterPluginStream(rwID_PIPELINEPLUGIN, PipelineStreamRead,
                                     NULL, PipelineStreamGetSize) < 0) {
      gPluginOffset = -1;
    }
  }

  return gPluginOffset != -1;
}

const uint32 GetPipelineID(RpAtomic *pAtomic) {
  uint32 pipelineID = *(uint32 *)((RwUInt8 *)pAtomic + gPluginOffset);
  return pipelineID;
}

uint32 SetPipelineID(RpAtomic *pAtomic, uint32 pipelineID) {
  *(uint32 *)((RwUInt8 *)pAtomic + gPluginOffset) = pipelineID;
  return pipelineID;
}
