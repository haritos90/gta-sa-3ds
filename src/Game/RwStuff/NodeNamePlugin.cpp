#include <rwcore.h>
#include <string.h>

#define rwID_NODENAMEPLUGIN 0x0253F2FE

// a frame's name in the plugin, terminator included (name ours, not the
// original's (unconfirmed))
#define NODE_NAME_SIZE 24

static RwInt32 gPluginOffset;

static void *NodeNameConstructor(void *frame, RwInt32 offset, RwInt32 size) {
  if (gPluginOffset > 0) {
    char *pExtData = (char *)frame + gPluginOffset;

    pExtData[0] = '\0';
  }

  return frame;
}

static void *NodeNameDestructor(void *frame, RwInt32 offset, RwInt32 size) {
  return frame;
}

static void *NodeNameCopy(void *pDst, const void *pSrc, RwInt32 offset,
                          RwInt32 size) {
  strncpy((char *)pDst + gPluginOffset, (const char *)pSrc + gPluginOffset,
          NODE_NAME_SIZE - 1);
  return pDst;
}

static RwStream *NodeNameStreamWrite(RwStream *pStream, RwInt32 len,
                                     const void *pData, RwInt32 offset,
                                     RwInt32 size) {
  char *pExtData = (char *)pData + gPluginOffset;

  RwStreamWrite(pStream, pExtData, len);

  return pStream;
}

static RwStream *NodeNameStreamRead(RwStream *pStream, RwInt32 len, void *pData,
                                    RwInt32 offset, RwInt32 size) {
  char *pExtData = (char *)pData + gPluginOffset;

  RwStreamRead(pStream, pExtData, len);

  pExtData[len] = '\0';

  return pStream;
}

static RwInt32 NodeNameStreamGetSize(const void *pData, RwInt32 offset,
                                     RwInt32 size) {
  char *pExtData = (char *)pData + gPluginOffset;

  if (pExtData) {
    return (RwInt32)rwstrlen(pExtData);
  }

  return 0;
}

RwBool NodeNamePluginAttach() {
  gPluginOffset = RwFrameRegisterPlugin(NODE_NAME_SIZE, rwID_NODENAMEPLUGIN,
                                        NodeNameConstructor, NodeNameDestructor,
                                        NodeNameCopy);

  RwFrameRegisterPluginStream(rwID_NODENAMEPLUGIN, NodeNameStreamRead,
                              NodeNameStreamWrite, NodeNameStreamGetSize);

  return gPluginOffset != -1;
}

void SetFrameNodeName(RwFrame *pFrame, const char *pName) {
  char *pExtData = (char *)pFrame + gPluginOffset;

  if (gPluginOffset > 0) {
    strncpy(pExtData, pName, NODE_NAME_SIZE - 1);
    pExtData[NODE_NAME_SIZE - 1] = '\0';
  }
}

// libGTASA reads gPluginOffset on the declaration's line at the initialiser's
// column (131:19), the one column of a macro, and has the epilogue on the
// closing brace (two returns): an r15c splice of this form gives every row
const char *GetFrameNodeName(RwFrame *pFrame) {
  char *pExtData = RWPLUGINOFFSET(char, pFrame, gPluginOffset);

  if (gPluginOffset > 0)
    return pExtData;
  return nullptr;
}
