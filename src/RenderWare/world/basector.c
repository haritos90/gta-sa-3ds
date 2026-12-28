#include <rpworld.h>
#include <rwcore.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/world/basector.c#1 $";

/* Reversed from this binary, with the RW36 SDK's headers for the types; names
 * from the SDK's basector.obj */

static RwModuleInfo sectorModule;

/* The SDK's, declared in rpworld.h (sizeof(RpWorldSector) is the original's
 * 0x88): the file's .data (8d736c) */
RwPluginRegistry sectorTKList = {
    sizeof(RpWorldSector), sizeof(RpWorldSector), 0, 0, NULL, NULL};

void *_rpSectorOpen(void *instance, RwInt32 offset, RwInt32 size) {
  sectorModule.numInstances++;

  return instance;
}

void *_rpSectorClose(void *instance, RwInt32 offset, RwInt32 size) {
  sectorModule.numInstances--;

  return instance;
}

RpWorldSector *RpWorldSectorRender(RpWorldSector *worldSector) {
  return ((RpWorld *)RWSRCGLOBAL(curWorld))->renderCallBack(worldSector);
}

const RpWorldSector *RpWorldSectorForAllMeshes(const RpWorldSector *sector,
                                               RpMeshCallBack fpCallBack,
                                               void *pData) {
  if (sector->mesh) {
    if (_rpMeshHeaderForAllMeshes(sector->mesh, fpCallBack, pData)) {
      return sector;
    }
  }

  return NULL;
}

RwInt32 RpWorldSectorRegisterPlugin(RwInt32 size, RwUInt32 pluginID,
                                    RwPluginObjectConstructor constructCB,
                                    RwPluginObjectDestructor destructCB,
                                    RwPluginObjectCopy copyCB) {
  return _rwPluginRegistryAddPlugin(&sectorTKList, size, pluginID, constructCB,
                                    destructCB, copyCB);
}

RwInt32
RpWorldSectorRegisterPluginStream(RwUInt32 pluginID,
                                  RwPluginDataChunkReadCallBack readCB,
                                  RwPluginDataChunkWriteCallBack writeCB,
                                  RwPluginDataChunkGetSizeCallBack getSizeCB) {
  return _rwPluginRegistryAddPluginStream(&sectorTKList, pluginID, readCB,
                                          writeCB, getSizeCB);
}

RwInt32
RpWorldSectorSetStreamAlwaysCallBack(RwUInt32 pluginID,
                                     RwPluginDataChunkAlwaysCallBack alwaysCB) {
  return _rwPluginRegistryAddPlgnStrmlwysCB(&sectorTKList, pluginID, alwaysCB);
}

RwInt32
RpWorldSectorSetStreamRightsCallBack(RwUInt32 pluginID,
                                     RwPluginDataChunkRightsCallBack rightsCB) {
  return _rwPluginRegistryAddPlgnStrmRightsCB(&sectorTKList, pluginID,
                                              rightsCB);
}

RwInt32 RpWorldSectorGetPluginOffset(RwUInt32 pluginID) {
  return _rwPluginRegistryGetPluginOffset(&sectorTKList, pluginID);
}

RwBool RpWorldSectorValidatePlugins(const RpWorldSector *sector) {
  return TRUE;
}
