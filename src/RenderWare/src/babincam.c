#include <rwcore.h>

#include <string.h>

#include "bacamera.h"
#include "plcore/baerr.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/babincam.c#1 $";

/* rwStreamCamera (RwCameraChunkInfo) and the functions' declarations come from
 * rwcore.h. RwMemRealToFloat32, RwMemLittleEndian32, RwMemNative32 and
 * RwMemFloat32ToReal are empty macros on PC, so they leave nothing in the code
 */

RwInt32
RwCameraRegisterPluginStream(RwUInt32 pluginID,
                             RwPluginDataChunkReadCallBack readCB,
                             RwPluginDataChunkWriteCallBack writeCB,
                             RwPluginDataChunkGetSizeCallBack getSizeCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPluginStream(&cameraTKList, pluginID, readCB,
                                          writeCB, getSizeCB);

  return plug;
}

RwInt32
RwCameraSetStreamAlwaysCallBack(RwUInt32 pluginID,
                                RwPluginDataChunkAlwaysCallBack alwaysCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPlgnStrmlwysCB(&cameraTKList, pluginID, alwaysCB);

  return plug;
}

RwUInt32 RwCameraStreamGetSize(const RwCamera *camera) {
  RwUInt32 size;

  size = sizeof(rwStreamCamera) + rwCHUNKHEADERSIZE;
  size += rwCHUNKHEADERSIZE + _rwPluginRegistryGetSize(&cameraTKList, camera);

  return size;
}

const RwCamera *RwCameraStreamWrite(const RwCamera *camera, RwStream *stream) {
  rwStreamCamera cam;
  const RwV2d *v2d;
  RwCameraProjection projection;

  if (!RwStreamWriteChunkHeader(stream, rwID_CAMERA,
                                RwCameraStreamGetSize(camera))) {
    return NULL;
  }

  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT, sizeof(rwStreamCamera))) {
    return NULL;
  }

  v2d = &camera->viewWindow;
  cam.viewWindow = *v2d;

  v2d = &camera->viewOffset;
  cam.viewOffset = *v2d;

  cam.nearPlane = RwCameraGetNearClipPlane(camera);
  cam.farPlane = RwCameraGetFarClipPlane(camera);
  cam.fogPlane = RwCameraGetFogDistance(camera);
  projection = camera->projectionType;
  cam.projection = projection;

  RwMemRealToFloat32(&cam.viewWindow, sizeof(cam.viewWindow));
  RwMemRealToFloat32(&cam.viewOffset, sizeof(cam.viewOffset));
  RwMemRealToFloat32(&cam.nearPlane, sizeof(cam.nearPlane));
  RwMemRealToFloat32(&cam.farPlane, sizeof(cam.farPlane));
  RwMemRealToFloat32(&cam.fogPlane, sizeof(cam.fogPlane));

  RwMemLittleEndian32(&cam, sizeof(cam));

  if (!RwStreamWrite(stream, &cam, sizeof(cam))) {
    return NULL;
  }

  if (!_rwPluginRegistryWriteDataChunks(&cameraTKList, stream, camera)) {
    return NULL;
  }

  return camera;
}

RwCamera *RwCameraStreamRead(RwStream *stream) {
  RwCamera *camera;
  rwStreamCamera cam;
  RwUInt32 size, version;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, &version)) {
    return NULL;
  }

  if ((version >= rwLIBRARYBASEVERSION) &&
      (version <= rwLIBRARYCURRENTVERSION)) {
    memset(&cam, 0, sizeof(cam));
    /* reads the whole chunk into cam, past its end if the chunk is bigger than
     * rwStreamCamera (RwCameraChunkInfoRead reads sizeof and skips the rest) */
    if (RwStreamRead(stream, &cam, size) != size) {
      return NULL;
    }

    RwMemNative32(&cam, sizeof(cam));
    RwMemFloat32ToReal(&cam.viewWindow, sizeof(cam.viewWindow));
    RwMemFloat32ToReal(&cam.viewOffset, sizeof(cam.viewOffset));
    RwMemFloat32ToReal(&cam.nearPlane, sizeof(cam.nearPlane));
    RwMemFloat32ToReal(&cam.farPlane, sizeof(cam.farPlane));
    RwMemFloat32ToReal(&cam.fogPlane, sizeof(cam.fogPlane));

    camera = RwCameraCreate();
    if (!camera) {
      return NULL;
    }

    if (!_rwPluginRegistryReadDataChunks(&cameraTKList, stream, camera)) {
      return NULL;
    }

    RwCameraSetViewWindow(camera, &cam.viewWindow);
    RwCameraSetViewOffset(camera, &cam.viewOffset);
    RwCameraSetNearClipPlane(camera, cam.nearPlane);
    RwCameraSetFarClipPlane(camera, cam.farPlane);
    camera->fogPlane = cam.fogPlane;
    RwCameraSetProjection(camera, (RwCameraProjection)cam.projection);

    return camera;
  } else {
    RWERRORCORE((E_RW_BADVERSION));
    return NULL;
  }
}

RwCameraChunkInfo *RwCameraChunkInfoRead(RwStream *stream,
                                         RwCameraChunkInfo *cameraChunkInfo,
                                         RwInt32 *bytesRead) {
  RwUInt32 size, readSize;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, NULL)) {
    return NULL;
  }

  readSize = sizeof(RwCameraChunkInfo);
  memset(cameraChunkInfo, 0, readSize);
  if (RwStreamRead(stream, cameraChunkInfo, readSize) != readSize) {
    return NULL;
  }

  *bytesRead = size + rwCHUNKHEADERSIZE;

  RwStreamSkip(stream, size - readSize);

  RwMemNative32(cameraChunkInfo, sizeof(RwCameraChunkInfo));
  RwMemFloat32ToReal(&cameraChunkInfo->viewWindow,
                     sizeof(cameraChunkInfo->viewWindow));
  RwMemFloat32ToReal(&cameraChunkInfo->viewOffset,
                     sizeof(cameraChunkInfo->viewOffset));
  RwMemFloat32ToReal(&cameraChunkInfo->nearPlane,
                     sizeof(cameraChunkInfo->nearPlane));
  RwMemFloat32ToReal(&cameraChunkInfo->farPlane,
                     sizeof(cameraChunkInfo->farPlane));
  RwMemFloat32ToReal(&cameraChunkInfo->fogPlane,
                     sizeof(cameraChunkInfo->fogPlane));

  return cameraChunkInfo;
}
