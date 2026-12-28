#include <rpworld.h>
#include <rwcore.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@@@(#)$Id: //RenderWare/dev/rwsdk/world/pipe/p2/d3d9/d3d9usage.c#8 $";

/* The D3D9 geometry and world sector usage flags (the SDK's
   world/pipe/p2/d3d9/d3d9usage.c, rpworld.lib's d3d9usage.obj, which has the
   game's bytes). Android's driver is OpenGL, so only RenderWare's names carry
   over: the names of functions and globals here are the SDK object's symbols,
   and the bodies come from the asm */

static RwModuleInfo _RpUsageFlagsModule;
static RwInt32 _rpD3D9GeometryUsageFlagOffset;
/* Set to 0: the original's .bss has it after _rpD3D9GeometryUsageFlagOffset
   (c926ec), which VC6 gives only to a static with an initialiser (symptom
   2026-11-19-2241) */
static RwInt32 _rpD3D9WorldSectorUsageFlagOffset = 0;

#define D3D9USAGEFLAGS(object, offset)                                         \
  (*(RwUInt32 *)(((RwUInt8 *)(object)) + (offset)))

static void *_rpD3D9UsageFlagConst(void *object, RwInt32 offsetInObject,
                                   RwInt32 sizeInObject __RWUNUSED__) {
  D3D9USAGEFLAGS(object, offsetInObject) = 0;

  return object;
}

static void *_rpD3D9UsageFlagDest(void *object, RwInt32 offsetInObject,
                                  RwInt32 sizeInObject __RWUNUSED__) {
  D3D9USAGEFLAGS(object, offsetInObject) = 0;

  return object;
}

static void *_rpD3D9UsageFlagCopy(void *dstObject, const void *srcObject,
                                  RwInt32 offsetInObject,
                                  RwInt32 sizeInObject __RWUNUSED__) {
  D3D9USAGEFLAGS(dstObject, offsetInObject) =
      D3D9USAGEFLAGS(srcObject, offsetInObject);

  return dstObject;
}

static void *_rpD3D9UsageFlagOpen(void *instance, RwInt32 offset __RWUNUSED__,
                                  RwInt32 size __RWUNUSED__) {
  _RpUsageFlagsModule.numInstances++;

  return instance;
}

static void *_rpD3D9UsageFlagClose(void *instance, RwInt32 offset __RWUNUSED__,
                                   RwInt32 size __RWUNUSED__) {
  _RpUsageFlagsModule.numInstances--;

  return instance;
}

/* 0x50f, the plugin ID all three registrations use */
#define D3D9USAGEFLAGSPLUGINID rwID_RXWORLDDEVICEMODULE

RwBool _rpD3D9UsageFlagPluginAttach(void) {
  if (RwEngineRegisterPlugin(0, D3D9USAGEFLAGSPLUGINID, _rpD3D9UsageFlagOpen,
                             _rpD3D9UsageFlagClose) < 0) {
    return FALSE;
  }

  _rpD3D9GeometryUsageFlagOffset = RpGeometryRegisterPlugin(
      sizeof(RwUInt32), D3D9USAGEFLAGSPLUGINID, _rpD3D9UsageFlagConst,
      _rpD3D9UsageFlagDest, _rpD3D9UsageFlagCopy);
  if (_rpD3D9GeometryUsageFlagOffset < 0) {
    return FALSE;
  }

  _rpD3D9WorldSectorUsageFlagOffset = RpWorldSectorRegisterPlugin(
      sizeof(RwUInt32), D3D9USAGEFLAGSPLUGINID, _rpD3D9UsageFlagConst,
      _rpD3D9UsageFlagDest, _rpD3D9UsageFlagCopy);

  return (_rpD3D9WorldSectorUsageFlagOffset >= 0);
}

void RpD3D9GeometrySetUsageFlags(RpGeometry *geometry,
                                 RpD3D9GeometryUsageFlag flags) {
  D3D9USAGEFLAGS(geometry, _rpD3D9GeometryUsageFlagOffset) = flags;
}

RpD3D9GeometryUsageFlag
RpD3D9GeometryGetUsageFlags(const RpGeometry *geometry) {
  return (RpD3D9GeometryUsageFlag)D3D9USAGEFLAGS(
      geometry, _rpD3D9GeometryUsageFlagOffset);
}

void RpD3D9WorldSectorSetUsageFlags(RpWorldSector *sector,
                                    RpD3D9WorldSectorUsageFlag flags) {
  D3D9USAGEFLAGS(sector, _rpD3D9WorldSectorUsageFlagOffset) = flags;
}

RpD3D9WorldSectorUsageFlag
RpD3D9WorldSectorGetUsageFlags(const RpWorldSector *sector) {
  return (RpD3D9WorldSectorUsageFlag)D3D9USAGEFLAGS(
      sector, _rpD3D9WorldSectorUsageFlagOffset);
}
