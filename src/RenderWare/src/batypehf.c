#include <rwcore.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/batypehf.c#1 $";

void _rwObjectHasFrameSetFrame(void *object, RwFrame *frame) {
  RwObjectHasFrame *ohf = (RwObjectHasFrame *)object;

  if (rwObjectGetParent(object)) {
    rwLinkListRemoveLLLink(&ohf->lFrame);
  }

  rwObjectSetParent(object, frame);

  if (frame) {
    rwLinkListAddLLLink(&frame->objectList, &ohf->lFrame);
    RwFrameUpdateObjects(frame);
  }
}

void _rwObjectHasFrameReleaseFrame(void *object) {
  RwObjectHasFrame *ohf = (RwObjectHasFrame *)object;

  if (rwObjectGetParent(object)) {
    rwLinkListRemoveLLLink(&ohf->lFrame);
  }
}
