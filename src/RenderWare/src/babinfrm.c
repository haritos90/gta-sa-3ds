#include <rwcore.h>

#include "baframe.h"
#include "plcore/baerr.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/babinfrm.c#1 $";

/* how near orthonormal a streamed frame's matrix has to be to lose its identity
 * flag */
#define rwFRAMESTREAMORTHONORMALTOLERANCE                                      \
  ((RwReal)0.01) /* real name unknown                                          \
                  */

/* rwFrameList and the functions' declarations come from rwcore.h.
 * RwMemRealToFloat32, RwMemLittleEndian32, RwMemNative32 and RwMemFloat32ToReal
 * are empty macros on PC, so they leave nothing in the code. The SDK's
 * babinfrm.obj (rwcore.lib) has RwFrameListSetAutoUpdate (filed under
 * p2define.cpp in config/functions.csv) and the _rwFrameListDirtyListUpdate
 * flag that Android doesn't have */

typedef struct _rwStreamFrame rwStreamFrame;

struct _rwStreamFrame {
  RwV3d right;
  RwV3d up;
  RwV3d at;
  RwV3d pos;
  RwInt32 parentIndex;
  RwUInt32 data;
};

typedef struct _rwStreamFrameList rwStreamFrameList;

struct _rwStreamFrameList {
  RwInt32 numFrames;
};

static RwBool _rwFrameListDirtyListUpdate = TRUE;

void RwFrameListSetAutoUpdate(RwBool flag) {
  _rwFrameListDirtyListUpdate = flag;
}

RwInt32
RwFrameRegisterPluginStream(RwUInt32 pluginID,
                            RwPluginDataChunkReadCallBack readCB,
                            RwPluginDataChunkWriteCallBack writeCB,
                            RwPluginDataChunkGetSizeCallBack getSizeCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPluginStream(&frameTKList, pluginID, readCB,
                                          writeCB, getSizeCB);

  return plug;
}

RwInt32
RwFrameSetStreamAlwaysCallBack(RwUInt32 pluginID,
                               RwPluginDataChunkAlwaysCallBack alwaysCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPlgnStrmlwysCB(&frameTKList, pluginID, alwaysCB);

  return plug;
}

/* Android's rwFrameListMakeBreadthFirst; the SDK's object and the asm call it
 * breadthFirst */
static RwBool breadthFirst(RwFrame ***frameListPos, RwFrame *frame) {
  if (frame) {
    **frameListPos = frame;
    (*frameListPos)++;

    breadthFirst(frameListPos, frame->next);

    breadthFirst(frameListPos, frame->child);
  }

  return TRUE;
}

rwFrameList *_rwFrameListInitialize(rwFrameList *frameList, RwFrame *frame) {
  RwInt32 numFrames;
  RwFrame **fppFrames;
  RwFrame **fppCur;

  numFrames = RwFrameCount(frame);

  fppFrames = (RwFrame **)RwMalloc(sizeof(RwFrame *) * numFrames,
                                   rwMEMHINTDUR_GLOBAL | rwID_FRAMELIST);
  if (!fppFrames) {
    RWERRORCORE((E_RW_NOMEM, sizeof(RwFrame *) * numFrames));
    return NULL;
  }

  /* PC's lists the root and then its children's hierarchy, without the root's
   * siblings that Android's rwFrameListMakeBreadthFirst(&fppCur, frame) would
   * take. cl inlines this one level of breadthFirst itself */
  fppCur = fppFrames;
  if (frame) {
    *fppCur = frame;
    fppCur++;

    breadthFirst(&fppCur, frame->child);
  }

  frameList->frames = fppFrames;
  frameList->numFrames = numFrames;

  return frameList;
}

RwBool _rwFrameListFindFrame(const rwFrameList *frameList, const RwFrame *frame,
                             RwInt32 *npIndex) {
  RwInt32 i;

  for (i = 0; i < frameList->numFrames; i++) {
    if (frameList->frames[i] == frame) {
      *npIndex = i;
      return TRUE;
    }
  }

  return FALSE;
}

/* PC's leaves frames as it is, where Android sets it to NULL */
rwFrameList *_rwFrameListDeinitialize(rwFrameList *frameList) {
  if (frameList->numFrames) {
    RwFree(frameList->frames);
  }

  return frameList;
}

static RwUInt32 FrameListStreamGetSizeActual(const rwFrameList *frameList) {
  RwUInt32 size;

  size = sizeof(rwStreamFrameList);
  size += frameList->numFrames * sizeof(rwStreamFrame);

  return size;
}

RwUInt32 _rwFrameListStreamGetSize(const rwFrameList *frameList) {
  RwUInt32 size;
  RwInt32 i;

  size = FrameListStreamGetSizeActual(frameList) + rwCHUNKHEADERSIZE;

  for (i = 0; i < frameList->numFrames; i++) {
    RwFrame *frame = frameList->frames[i];

    size += rwCHUNKHEADERSIZE + _rwPluginRegistryGetSize(&frameTKList, frame);
  }

  return size;
}

const rwFrameList *_rwFrameListStreamWrite(const rwFrameList *frameList,
                                           RwStream *stream) {
  rwStreamFrameList fl;
  RwInt32 i;

  if (!RwStreamWriteChunkHeader(stream, rwID_FRAMELIST,
                                _rwFrameListStreamGetSize(frameList))) {
    return NULL;
  }

  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT,
                                FrameListStreamGetSizeActual(frameList))) {
    return NULL;
  }

  fl.numFrames = frameList->numFrames;

  RwMemLittleEndian32(&fl, sizeof(fl));

  if (!RwStreamWrite(stream, &fl, sizeof(fl))) {
    return NULL;
  }

  for (i = 0; i < frameList->numFrames; i++) {
    rwStreamFrame f;
    RwFrame *frame = frameList->frames[i];
    RwFrame *parent;
    RwMatrix *mat;

    mat = &frame->modelling;

    f.right = mat->right;
    f.up = mat->up;
    f.at = mat->at;
    f.pos = mat->pos;

    parent = RwFrameGetParent(frame);
    if (!parent || !_rwFrameListFindFrame(frameList, parent, &f.parentIndex)) {
      f.parentIndex = -1;
    }

    RwMemRealToFloat32(&f.right, sizeof(f.right));
    RwMemRealToFloat32(&f.up, sizeof(f.up));
    RwMemRealToFloat32(&f.at, sizeof(f.at));
    RwMemRealToFloat32(&f.pos, sizeof(f.pos));
    f.data = rwMatrixGetFlags(mat);
    RwMemLittleEndian32(&f, sizeof(f));

    if (!RwStreamWrite(stream, &f, sizeof(f))) {
      return NULL;
    }
  }

  for (i = 0; i < frameList->numFrames; i++) {
    RwFrame *frame = frameList->frames[i];

    if (!_rwPluginRegistryWriteDataChunks(&frameTKList, stream, frame)) {
      return NULL;
    }
  }

  return frameList;
}

rwFrameList *_rwFrameListStreamRead(RwStream *stream, rwFrameList *frameList) {
  rwStreamFrameList fl;
  RwInt32 i;
  RwUInt32 size;
  RwUInt32 version;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, &version)) {
    return NULL;
  }

  if ((version >= rwLIBRARYBASEVERSION) &&
      (version <= rwLIBRARYCURRENTVERSION)) {
    if (RwStreamRead(stream, &fl, sizeof(fl)) != sizeof(fl)) {
      return NULL;
    }

    RwMemNative32(&fl, sizeof(fl));

    frameList->numFrames = fl.numFrames;

    frameList->frames = (RwFrame **)RwMalloc(
        sizeof(RwFrame *) * fl.numFrames, rwMEMHINTDUR_EVENT | rwID_FRAMELIST);
    if (!frameList->frames) {
      RWERRORCORE((E_RW_NOMEM, sizeof(RwFrame *) * fl.numFrames));
      return NULL;
    }

    for (i = 0; i < fl.numFrames; i++) {
      rwStreamFrame f;
      RwFrame *frame;
      RwMatrix *mat;

      if (RwStreamRead(stream, &f, sizeof(f)) != sizeof(f)) {
        RwFree(frameList->frames);
        return NULL;
      }

      RwMemNative32(&f, sizeof(f));
      RwMemFloat32ToReal(&f.right, sizeof(f.right));
      RwMemFloat32ToReal(&f.up, sizeof(f.up));
      RwMemFloat32ToReal(&f.at, sizeof(f.at));
      RwMemFloat32ToReal(&f.pos, sizeof(f.pos));

      frame = RwFrameCreate();
      if (!frame) {
        RwFree(frameList->frames);
        return NULL;
      }

      mat = &frame->modelling;
      mat->right = f.right;
      mat->up = f.up;
      mat->at = f.at;
      mat->pos = f.pos;

      if (rwMatrixIsOrthonormalPositive(mat,
                                        rwFRAMESTREAMORTHONORMALTOLERANCE)) {
        rwMatrixSetFlags(mat,
                         rwMatrixGetFlags(mat) & ~rwMATRIXINTERNALIDENTITY);
      } else {
        rwMatrixSetFlags(mat,
                         rwMatrixGetFlags(mat) &
                             ~(rwMATRIXINTERNALIDENTITY | rwMATRIXTYPEMASK));
      }

      frameList->frames[i] = frame;

      if (f.parentIndex >= 0) {
        if (_rwFrameListDirtyListUpdate) {
          RwFrameAddChild(frameList->frames[f.parentIndex], frame);
        } else {
          RwFrameAddChildNoUpdate(frameList->frames[f.parentIndex], frame);
        }
      }
    }

    for (i = 0; i < fl.numFrames; i++) {
      RwFrame *frame = frameList->frames[i];

      if (!_rwPluginRegistryReadDataChunks(&frameTKList, stream, frame)) {
        RwFrameDestroyHierarchy(frameList->frames[0]);
        RwFree(frameList->frames);
        return NULL;
      }
    }

    return frameList;
  } else {
    RWERRORCORE((E_RW_BADVERSION));
    return NULL;
  }
}
