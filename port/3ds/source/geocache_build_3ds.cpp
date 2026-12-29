// Persistent geometry cache capture and direct atomic reconstruction on New 3DS.
#include <3ds.h>

#include <rwcore.h>
#include <rpworld.h>
#include <rpskin.h>
#include <rpmatfx.h>
#include <rpuvanim.h>

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "counters_3ds.h"
#include "geocache.h"
#include "geocache_3ds.h"
#include "memory_3ds.h"
#include "pipeline_internal_3ds.h"
#include "render_3ds.h"
#include "rw_resources_3ds.h"
#include "ModelInfo/AtomicModelInfo.h"
#include "ModelInfo/BaseModelInfo.h"
#include "ModelInfo/ModelInfo.h"
#include "Pipes/MBR/CustomPipelinesCommon.h"
#include "Renderer/2DEffect.h"
#include "Renderer/MissingAssets.h"
#include "RwStuff/MemoryMgr.h"
#include "RwStuff/PipelinePlugin.h"
#include "RwStuff/TxdStore.h"
#include "RwStuff/VisibilityPlugins.h"
#include "texcache.h"

extern RwInt32 g_BreakablePlugin;

using namespace PortPipeInternal;

namespace {

void CopyCacheText(char *dst, size_t dstBytes, const char *src)
{
    memset(dst, 0, dstBytes);
    if (!src)
        return;
    for (size_t i = 0; i + 1 < dstBytes && src[i]; i++)
        dst[i] = src[i];
}

bool FillCacheEffect(const C2dEffect *fx, GeoCache::EffectRecord *rec)
{
    if (!fx)
        return false;
    memset(rec, 0, sizeof(*rec));
    rec->pos[0] = fx->m_posn.x;
    rec->pos[1] = fx->m_posn.y;
    rec->pos[2] = fx->m_posn.z;
    rec->type = fx->m_type;
    switch (fx->m_type) {
    case ET_LIGHT:
        rec->attr.light.color[0] = fx->attr.l.m_colour.red;
        rec->attr.light.color[1] = fx->attr.l.m_colour.green;
        rec->attr.light.color[2] = fx->attr.l.m_colour.blue;
        rec->attr.light.color[3] = fx->attr.l.m_colour.alpha;
        rec->attr.light.lodDistance = fx->attr.l.m_lodDistance;
        rec->attr.light.size = fx->attr.l.m_size;
        rec->attr.light.coronaSize = fx->attr.l.m_coronaSize;
        rec->attr.light.shadowSize = fx->attr.l.m_shadowSize;
        rec->attr.light.flags = fx->attr.l.m_flags;
        rec->attr.light.flashiness = fx->attr.l.m_flashiness;
        rec->attr.light.reflectionType = fx->attr.l.m_reflectionType;
        rec->attr.light.lensFlareType = fx->attr.l.m_lensFlareType;
        rec->attr.light.shadowAlpha = fx->attr.l.m_shadowAlpha;
        rec->attr.light.shadowDepth = fx->attr.l.m_shadowDepth;
        rec->attr.light.lightDirX = fx->attr.l.m_lightDirX;
        rec->attr.light.lightDirY = fx->attr.l.m_lightDirY;
        rec->attr.light.lightDirZ = fx->attr.l.m_lightDirZ;
        if (fx->attr.l.m_pCoronaTex)
            CopyCacheText(rec->attr.light.coronaTex, sizeof(rec->attr.light.coronaTex),
                          RwTextureGetName(fx->attr.l.m_pCoronaTex));
        if (fx->attr.l.m_pShadowTex)
            CopyCacheText(rec->attr.light.shadowTex, sizeof(rec->attr.light.shadowTex),
                          RwTextureGetName(fx->attr.l.m_pShadowTex));
        return true;
    case ET_PARTICLE:
        CopyCacheText(rec->attr.particle.name, sizeof(rec->attr.particle.name), fx->attr.p.m_name);
        return true;
    case ET_PEDQUEUE:
        rec->attr.pedQueue.queueDir[0] = fx->attr.q.m_queueDir.x;
        rec->attr.pedQueue.queueDir[1] = fx->attr.q.m_queueDir.y;
        rec->attr.pedQueue.queueDir[2] = fx->attr.q.m_queueDir.z;
        rec->attr.pedQueue.useDir[0] = fx->attr.q.m_useDir.x;
        rec->attr.pedQueue.useDir[1] = fx->attr.q.m_useDir.y;
        rec->attr.pedQueue.useDir[2] = fx->attr.q.m_useDir.z;
        rec->attr.pedQueue.forwardDir[0] = fx->attr.q.m_forwardDir.x;
        rec->attr.pedQueue.forwardDir[1] = fx->attr.q.m_forwardDir.y;
        rec->attr.pedQueue.forwardDir[2] = fx->attr.q.m_forwardDir.z;
        rec->attr.pedQueue.queueType = fx->attr.q.m_type;
        rec->attr.pedQueue.interest = fx->attr.q.m_interest;
        rec->attr.pedQueue.lookAt = fx->attr.q.m_lookAt;
        rec->attr.pedQueue.flags = fx->attr.q.m_flags;
        memcpy(rec->attr.pedQueue.scriptName, fx->attr.q.m_scriptName, sizeof(rec->attr.pedQueue.scriptName));
        return true;
    case ET_SUNGLARE:
        return true;
    case ET_INTERIOR:
        rec->attr.interior.interiorType = fx->attr.i.m_type;
        rec->attr.interior.group = fx->attr.i.m_group;
        rec->attr.interior.width = fx->attr.i.m_width;
        rec->attr.interior.depth = fx->attr.i.m_depth;
        rec->attr.interior.height = fx->attr.i.m_height;
        rec->attr.interior.door = fx->attr.i.m_door;
        rec->attr.interior.lDoorStart = fx->attr.i.m_lDoorStart;
        rec->attr.interior.lDoorEnd = fx->attr.i.m_lDoorEnd;
        rec->attr.interior.rDoorStart = fx->attr.i.m_rDoorStart;
        rec->attr.interior.rDoorEnd = fx->attr.i.m_rDoorEnd;
        rec->attr.interior.tDoorStart = fx->attr.i.m_tDoorStart;
        rec->attr.interior.tDoorEnd = fx->attr.i.m_tDoorEnd;
        rec->attr.interior.lWindowStart = fx->attr.i.m_lWindowStart;
        rec->attr.interior.lWindowEnd = fx->attr.i.m_lWindowEnd;
        rec->attr.interior.rWindowStart = fx->attr.i.m_rWindowStart;
        rec->attr.interior.rWindowEnd = fx->attr.i.m_rWindowEnd;
        rec->attr.interior.tWindowStart = fx->attr.i.m_tWindowStart;
        rec->attr.interior.tWindowEnd = fx->attr.i.m_tWindowEnd;
        memcpy(rec->attr.interior.noGoLeft, fx->attr.i.m_noGoLeft, 3);
        memcpy(rec->attr.interior.noGoBottom, fx->attr.i.m_noGoBottom, 3);
        memcpy(rec->attr.interior.noGoWidth, fx->attr.i.m_noGoWidth, 3);
        memcpy(rec->attr.interior.noGoDepth, fx->attr.i.m_noGoDepth, 3);
        rec->attr.interior.seed = fx->attr.i.m_seed;
        rec->attr.interior.status = fx->attr.i.m_status;
        rec->attr.interior.rot = fx->attr.i.m_rot;
        return true;
    case ET_ENTRYEXIT:
        rec->attr.entryExit.prot = fx->attr.e.prot;
        rec->attr.entryExit.wx = fx->attr.e.wx;
        rec->attr.entryExit.wy = fx->attr.e.wy;
        rec->attr.entryExit.spawnx = fx->attr.e.spawnx;
        rec->attr.entryExit.spawny = fx->attr.e.spawny;
        rec->attr.entryExit.spawnz = fx->attr.e.spawnz;
        rec->attr.entryExit.spawnrot = fx->attr.e.spawnrot;
        rec->attr.entryExit.areacode = fx->attr.e.areacode;
        rec->attr.entryExit.flags = fx->attr.e.flags;
        rec->attr.entryExit.extracol = fx->attr.e.extracol;
        memcpy(rec->attr.entryExit.title, fx->attr.e.cTitle, sizeof(rec->attr.entryExit.title));
        rec->attr.entryExit.openTime = fx->attr.e.openTime;
        rec->attr.entryExit.shutTime = fx->attr.e.shutTime;
        rec->attr.entryExit.extraFlags = fx->attr.e.extraFlags;
        return true;
    case ET_ROADSIGN:
        rec->attr.roadsign.width = fx->attr.rs.width;
        rec->attr.roadsign.height = fx->attr.rs.height;
        rec->attr.roadsign.rotX = fx->attr.rs.rotX;
        rec->attr.roadsign.rotY = fx->attr.rs.rotY;
        rec->attr.roadsign.rotZ = fx->attr.rs.rotZ;
        rec->attr.roadsign.flags = fx->attr.rs.flags;
        if (fx->attr.rs.textTabPtr) {
            rec->attr.roadsign.hasText = 1;
            memcpy(rec->attr.roadsign.text, fx->attr.rs.textTabPtr, sizeof(rec->attr.roadsign.text));
        }
        return true;
    case ET_TRIGGERPOINT:
        rec->attr.triggerPoint.index = fx->attr.t.Index;
        return true;
    case ET_COVERPOINT:
        rec->attr.coverPoint.dirX = fx->attr.c.DirOfCoverX;
        rec->attr.coverPoint.dirY = fx->attr.c.DirOfCoverY;
        rec->attr.coverPoint.usage = fx->attr.c.Usage;
        return true;
    case ET_ESCALATOR:
        rec->attr.escalator.coors1[0] = fx->attr.es.Coors1X;
        rec->attr.escalator.coors1[1] = fx->attr.es.Coors1Y;
        rec->attr.escalator.coors1[2] = fx->attr.es.Coors1Z;
        rec->attr.escalator.coors2[0] = fx->attr.es.Coors2X;
        rec->attr.escalator.coors2[1] = fx->attr.es.Coors2Y;
        rec->attr.escalator.coors2[2] = fx->attr.es.Coors2Z;
        rec->attr.escalator.coors3[0] = fx->attr.es.Coors3X;
        rec->attr.escalator.coors3[1] = fx->attr.es.Coors3Y;
        rec->attr.escalator.coors3[2] = fx->attr.es.Coors3Z;
        rec->attr.escalator.goingUp = fx->attr.es.bGoingUp ? 1 : 0;
        return true;
    default:
        return false;
    }
}

bool EncodeCachedPrimitive(GPU_Primitive_t primitive, uint8_t *outPrimitive)
{
    switch (primitive) {
    case GPU_TRIANGLES:
        *outPrimitive = GeoCache::PRIMITIVE_TRIANGLES;
        return true;
    case GPU_TRIANGLE_STRIP:
        *outPrimitive = GeoCache::PRIMITIVE_TRIANGLE_STRIP;
        return true;
    case GPU_TRIANGLE_FAN:
        *outPrimitive = GeoCache::PRIMITIVE_TRIANGLE_FAN;
        return true;
    default:
        return false;
    }
}

bool MapCachedPrimitive(uint8_t primitive, GPU_Primitive_t *outPrimitive, RwUInt32 *outMeshFlag)
{
    switch (primitive) {
    case GeoCache::PRIMITIVE_TRIANGLES:
        *outPrimitive = GPU_TRIANGLES;
        *outMeshFlag = 0;
        return true;
    case GeoCache::PRIMITIVE_TRIANGLE_STRIP:
        *outPrimitive = GPU_TRIANGLE_STRIP;
        *outMeshFlag = rpMESHHEADERTRISTRIP;
        return true;
    case GeoCache::PRIMITIVE_TRIANGLE_FAN:
        *outPrimitive = GPU_TRIANGLE_FAN;
        *outMeshFlag = rpMESHHEADERTRIFAN;
        return true;
    default:
        return false;
    }
}

bool ValidCachedEffectType(uint8_t type)
{
    switch (type) {
    case ET_LIGHT:
    case ET_PARTICLE:
    case ET_PEDQUEUE:
    case ET_SUNGLARE:
    case ET_INTERIOR:
    case ET_ENTRYEXIT:
    case ET_ROADSIGN:
    case ET_TRIGGERPOINT:
    case ET_COVERPOINT:
    case ET_ESCALATOR:
        return true;
    default:
        return false;
    }
}

bool BuildCachedEffects(RpGeometry *pGeom, const GeoCache::EntryView &view, uint32_t *outBytes)
{
    uint32_t count = view.effectCount;
    if (count == 0) {
        *outBytes = 0;
        return true;
    }
    if (g2dEffectPluginOffset <= 0)
        return false;

    uint32_t allocBytes = (uint32_t)(sizeof(uint32) + count * sizeof(C2dEffect));
    void *pBuffer = CMemoryMgr::Malloc(allocBytes, PORT_MEMORY_RETRIED);
    if (!pBuffer)
        return false;
    memset(pBuffer, 0, allocBytes);
    C2dEffect *effects = (C2dEffect *)((uint8 *)pBuffer + sizeof(uint32));

    bool pushedTxd = false;
    int32 particleSlot = CTxdStore::FindTxdSlot("particle");
    uint32_t extraTextBytes = 0;
    uint32_t builtCount = 0;

    for (uint32_t e = 0; e < count; e++) {
        GeoCache::EffectRecord rec;
        if (GeoCache::ReadEffect(view, e, &rec) != GeoCache::REASON_OK || !ValidCachedEffectType(rec.type))
            goto fail;
        C2dEffect &fx = effects[e];
        fx.m_posn.x = rec.pos[0];
        fx.m_posn.y = rec.pos[1];
        fx.m_posn.z = rec.pos[2];
        fx.m_type = rec.type;
        switch (rec.type) {
        case ET_LIGHT:
            fx.attr.l.m_colour.red = rec.attr.light.color[0];
            fx.attr.l.m_colour.green = rec.attr.light.color[1];
            fx.attr.l.m_colour.blue = rec.attr.light.color[2];
            fx.attr.l.m_colour.alpha = rec.attr.light.color[3];
            fx.attr.l.m_lodDistance = rec.attr.light.lodDistance;
            fx.attr.l.m_size = rec.attr.light.size;
            fx.attr.l.m_coronaSize = rec.attr.light.coronaSize;
            fx.attr.l.m_shadowSize = rec.attr.light.shadowSize;
            fx.attr.l.m_flags = rec.attr.light.flags;
            fx.attr.l.m_flashiness = rec.attr.light.flashiness;
            fx.attr.l.m_reflectionType = rec.attr.light.reflectionType;
            fx.attr.l.m_lensFlareType = rec.attr.light.lensFlareType;
            fx.attr.l.m_shadowAlpha = rec.attr.light.shadowAlpha;
            fx.attr.l.m_shadowDepth = rec.attr.light.shadowDepth;
            fx.attr.l.m_lightDirX = rec.attr.light.lightDirX;
            fx.attr.l.m_lightDirY = rec.attr.light.lightDirY;
            fx.attr.l.m_lightDirZ = rec.attr.light.lightDirZ;
            if ((rec.attr.light.coronaTex[0] || rec.attr.light.shadowTex[0]) && particleSlot >= 0) {
                if (!pushedTxd) {
                    CTxdStore::PushCurrentTxd();
                    CTxdStore::SetCurrentTxd(particleSlot);
                    pushedTxd = true;
                }
                if (rec.attr.light.coronaTex[0])
                    fx.attr.l.m_pCoronaTex = RwTextureRead(rec.attr.light.coronaTex, NULL);
                if (rec.attr.light.shadowTex[0])
                    fx.attr.l.m_pShadowTex = RwTextureRead(rec.attr.light.shadowTex, NULL);
            }
            break;
        case ET_PARTICLE:
            CopyCacheText(fx.attr.p.m_name, sizeof(fx.attr.p.m_name), rec.attr.particle.name);
            break;
        case ET_PEDQUEUE:
            fx.attr.q.m_queueDir.x = rec.attr.pedQueue.queueDir[0];
            fx.attr.q.m_queueDir.y = rec.attr.pedQueue.queueDir[1];
            fx.attr.q.m_queueDir.z = rec.attr.pedQueue.queueDir[2];
            fx.attr.q.m_useDir.x = rec.attr.pedQueue.useDir[0];
            fx.attr.q.m_useDir.y = rec.attr.pedQueue.useDir[1];
            fx.attr.q.m_useDir.z = rec.attr.pedQueue.useDir[2];
            fx.attr.q.m_forwardDir.x = rec.attr.pedQueue.forwardDir[0];
            fx.attr.q.m_forwardDir.y = rec.attr.pedQueue.forwardDir[1];
            fx.attr.q.m_forwardDir.z = rec.attr.pedQueue.forwardDir[2];
            fx.attr.q.m_type = rec.attr.pedQueue.queueType;
            fx.attr.q.m_interest = rec.attr.pedQueue.interest;
            fx.attr.q.m_lookAt = rec.attr.pedQueue.lookAt;
            fx.attr.q.m_flags = rec.attr.pedQueue.flags;
            memcpy(fx.attr.q.m_scriptName, rec.attr.pedQueue.scriptName, sizeof(fx.attr.q.m_scriptName));
            break;
        case ET_SUNGLARE:
            break;
        case ET_INTERIOR:
            fx.attr.i.m_type = rec.attr.interior.interiorType;
            fx.attr.i.m_group = rec.attr.interior.group;
            fx.attr.i.m_width = rec.attr.interior.width;
            fx.attr.i.m_depth = rec.attr.interior.depth;
            fx.attr.i.m_height = rec.attr.interior.height;
            fx.attr.i.m_door = rec.attr.interior.door;
            fx.attr.i.m_lDoorStart = rec.attr.interior.lDoorStart;
            fx.attr.i.m_lDoorEnd = rec.attr.interior.lDoorEnd;
            fx.attr.i.m_rDoorStart = rec.attr.interior.rDoorStart;
            fx.attr.i.m_rDoorEnd = rec.attr.interior.rDoorEnd;
            fx.attr.i.m_tDoorStart = rec.attr.interior.tDoorStart;
            fx.attr.i.m_tDoorEnd = rec.attr.interior.tDoorEnd;
            fx.attr.i.m_lWindowStart = rec.attr.interior.lWindowStart;
            fx.attr.i.m_lWindowEnd = rec.attr.interior.lWindowEnd;
            fx.attr.i.m_rWindowStart = rec.attr.interior.rWindowStart;
            fx.attr.i.m_rWindowEnd = rec.attr.interior.rWindowEnd;
            fx.attr.i.m_tWindowStart = rec.attr.interior.tWindowStart;
            fx.attr.i.m_tWindowEnd = rec.attr.interior.tWindowEnd;
            memcpy(fx.attr.i.m_noGoLeft, rec.attr.interior.noGoLeft, 3);
            memcpy(fx.attr.i.m_noGoBottom, rec.attr.interior.noGoBottom, 3);
            memcpy(fx.attr.i.m_noGoWidth, rec.attr.interior.noGoWidth, 3);
            memcpy(fx.attr.i.m_noGoDepth, rec.attr.interior.noGoDepth, 3);
            fx.attr.i.m_seed = rec.attr.interior.seed;
            fx.attr.i.m_status = rec.attr.interior.status;
            fx.attr.i.m_rot = rec.attr.interior.rot;
            break;
        case ET_ENTRYEXIT:
            fx.attr.e.prot = rec.attr.entryExit.prot;
            fx.attr.e.wx = rec.attr.entryExit.wx;
            fx.attr.e.wy = rec.attr.entryExit.wy;
            fx.attr.e.spawnx = rec.attr.entryExit.spawnx;
            fx.attr.e.spawny = rec.attr.entryExit.spawny;
            fx.attr.e.spawnz = rec.attr.entryExit.spawnz;
            fx.attr.e.spawnrot = rec.attr.entryExit.spawnrot;
            fx.attr.e.areacode = rec.attr.entryExit.areacode;
            fx.attr.e.flags = rec.attr.entryExit.flags;
            fx.attr.e.extracol = rec.attr.entryExit.extracol;
            memcpy(fx.attr.e.cTitle, rec.attr.entryExit.title, sizeof(fx.attr.e.cTitle));
            fx.attr.e.openTime = rec.attr.entryExit.openTime;
            fx.attr.e.shutTime = rec.attr.entryExit.shutTime;
            fx.attr.e.extraFlags = rec.attr.entryExit.extraFlags;
            break;
        case ET_ROADSIGN:
            fx.attr.rs.width = rec.attr.roadsign.width;
            fx.attr.rs.height = rec.attr.roadsign.height;
            fx.attr.rs.rotX = rec.attr.roadsign.rotX;
            fx.attr.rs.rotY = rec.attr.roadsign.rotY;
            fx.attr.rs.rotZ = rec.attr.roadsign.rotZ;
            fx.attr.rs.flags = rec.attr.roadsign.flags;
            if (rec.attr.roadsign.hasText) {
                char *text = (char *)CMemoryMgr::Malloc(sizeof(rec.attr.roadsign.text), PORT_MEMORY_RETRIED);
                if (!text)
                    goto fail;
                memcpy(text, rec.attr.roadsign.text, sizeof(rec.attr.roadsign.text));
                fx.attr.rs.textTabPtr = text;
                extraTextBytes += (uint32_t)sizeof(rec.attr.roadsign.text);
            }
            break;
        case ET_TRIGGERPOINT:
            fx.attr.t.Index = rec.attr.triggerPoint.index;
            break;
        case ET_COVERPOINT:
            fx.attr.c.DirOfCoverX = rec.attr.coverPoint.dirX;
            fx.attr.c.DirOfCoverY = rec.attr.coverPoint.dirY;
            fx.attr.c.Usage = rec.attr.coverPoint.usage;
            break;
        case ET_ESCALATOR:
            fx.attr.es.Coors1X = rec.attr.escalator.coors1[0];
            fx.attr.es.Coors1Y = rec.attr.escalator.coors1[1];
            fx.attr.es.Coors1Z = rec.attr.escalator.coors1[2];
            fx.attr.es.Coors2X = rec.attr.escalator.coors2[0];
            fx.attr.es.Coors2Y = rec.attr.escalator.coors2[1];
            fx.attr.es.Coors2Z = rec.attr.escalator.coors2[2];
            fx.attr.es.Coors3X = rec.attr.escalator.coors3[0];
            fx.attr.es.Coors3Y = rec.attr.escalator.coors3[1];
            fx.attr.es.Coors3Z = rec.attr.escalator.coors3[2];
            fx.attr.es.bGoingUp = rec.attr.escalator.goingUp != 0;
            break;
        }
        builtCount = e + 1;
    }

    if (pushedTxd)
        CTxdStore::PopCurrentTxd();
    *(uint32 *)pBuffer = count;
    *RWPLUGINOFFSET(void *, pGeom, g2dEffectPluginOffset) = pBuffer;
    *outBytes = allocBytes + extraTextBytes;
    return true;

fail:
    if (pushedTxd)
        CTxdStore::PopCurrentTxd();
    for (uint32_t j = 0; j < builtCount; j++)
        effects[j].Shutdown();
    CMemoryMgr::Free(pBuffer);
    return false;
}

struct ValidatedEntry {
    GeoCache::EntryView view;
    int vertexLayout;
    uint64_t vertBytes;
    RwUInt32 headerMeshFlags;
    RwInt32 totalTriangles;
};

bool ValidCachedEffectFloats(const GeoCache::EffectRecord &rec)
{
    for (int i = 0; i < 3; i++) {
        if (!isfinite(rec.pos[i]))
            return false;
    }
    switch (rec.type) {
    case GeoCache::EFFECT_LIGHT:
        return isfinite(rec.attr.light.lodDistance) && isfinite(rec.attr.light.size) &&
               isfinite(rec.attr.light.coronaSize) && isfinite(rec.attr.light.shadowSize);
    case GeoCache::EFFECT_PEDQUEUE:
        for (int i = 0; i < 3; i++) {
            if (!isfinite(rec.attr.pedQueue.queueDir[i]) || !isfinite(rec.attr.pedQueue.useDir[i]) ||
                !isfinite(rec.attr.pedQueue.forwardDir[i]))
                return false;
        }
        return true;
    case GeoCache::EFFECT_INTERIOR:
        return isfinite(rec.attr.interior.rot);
    case GeoCache::EFFECT_ENTRYEXIT:
        return isfinite(rec.attr.entryExit.prot) && isfinite(rec.attr.entryExit.wx) &&
               isfinite(rec.attr.entryExit.wy) && isfinite(rec.attr.entryExit.spawnx) &&
               isfinite(rec.attr.entryExit.spawny) && isfinite(rec.attr.entryExit.spawnz) &&
               isfinite(rec.attr.entryExit.spawnrot);
    case GeoCache::EFFECT_ROADSIGN:
        return isfinite(rec.attr.roadsign.width) && isfinite(rec.attr.roadsign.height) &&
               isfinite(rec.attr.roadsign.rotX) && isfinite(rec.attr.roadsign.rotY) &&
               isfinite(rec.attr.roadsign.rotZ);
    case GeoCache::EFFECT_COVERPOINT:
        return isfinite(rec.attr.coverPoint.dirX) && isfinite(rec.attr.coverPoint.dirY);
    case GeoCache::EFFECT_ESCALATOR:
        for (int i = 0; i < 3; i++) {
            if (!isfinite(rec.attr.escalator.coors1[i]) || !isfinite(rec.attr.escalator.coors2[i]) ||
                !isfinite(rec.attr.escalator.coors3[i]))
                return false;
        }
        return true;
    default:
        return true;
    }
}

// Shared validation used before queuing a captured entry and before reconstructing an atomic.
PortGeoCacheBuild ValidateCachedEntry(const uint8_t *buffer, uint32_t nativeBytes, ValidatedEntry *out,
                                      GeoCache::Group *stackGroups, uint32_t stackCapacity,
                                      GeoCache::Group **outGroups, GeoCache::Group **outHeapGroups)
{
    if (outGroups)
        *outGroups = NULL;
    if (outHeapGroups)
        *outHeapGroups = NULL;
    memset(out, 0, sizeof(*out));
    if (GeoCache::ParseEntry(buffer, nativeBytes, &out->view) != GeoCache::REASON_OK)
        return PORT_GEOCACHE_DAMAGED;
    const GeoCache::EntryInfo &info = out->view.info;
    for (int i = 0; i < 3; i++) {
        if (!isfinite(info.posOffset[i]) || !isfinite(info.posScale[i]) || !isfinite(info.boxMin[i]) ||
            !isfinite(info.boxMax[i]))
            return PORT_GEOCACHE_DAMAGED;
    }
    for (int i = 0; i < 2; i++) {
        if (!isfinite(info.uvOffset[i]) || !isfinite(info.uvScale[i]))
            return PORT_GEOCACHE_DAMAGED;
    }
    for (int i = 0; i < 4; i++) {
        if (!isfinite(info.sphere[i]))
            return PORT_GEOCACHE_DAMAGED;
    }
    if (info.sphere[3] < 0.0f)
        return PORT_GEOCACHE_DAMAGED;
    if (info.vertexCount == 0 || info.vertexCount > GeoCache::MAX_VERTICES || info.indexCount == 0 ||
        out->view.groupCount == 0 || out->view.groupCount > GeoCache::MAX_GROUPS)
        return PORT_GEOCACHE_DAMAGED;

    int vertexLayout = 0;
    if (info.flags & GeoCache::ENTRY_PACKED) {
        if (info.vertexStride == 24)
            vertexLayout = PORT_WORLD_LAYOUT_PACKED_24;
        else if (info.vertexStride == 20)
            vertexLayout = PORT_WORLD_LAYOUT_PACKED_20;
        else
            return PORT_GEOCACHE_DAMAGED;
    } else {
        if (info.vertexStride == 32)
            vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
        else
            return PORT_GEOCACHE_DAMAGED;
    }
    uint32_t expectedStride = 0;
    PortWorldLayoutBuffer(vertexLayout, NULL, NULL, &expectedStride, NULL);
    if (expectedStride != info.vertexStride)
        return PORT_GEOCACHE_DAMAGED;

    uint64_t expectedVertBytes = (uint64_t)info.vertexCount * info.vertexStride;
    uint64_t expectedBlockBytes = expectedVertBytes + (uint64_t)info.indexCount * sizeof(RwUInt16);
    if (expectedBlockBytes != out->view.blockBytes)
        return PORT_GEOCACHE_DAMAGED;
    if (info.vertexCount < GeoCache::MAX_VERTICES) {
        const uint8_t *indexBytes = out->view.block + expectedVertBytes;
        for (uint32_t i = 0; i < info.indexCount; i++) {
            uint16_t idx = 0;
            memcpy(&idx, indexBytes + (size_t)i * sizeof(uint16_t), sizeof(idx));
            if (idx >= info.vertexCount)
                return PORT_GEOCACHE_DAMAGED;
        }
    }

    GeoCache::Group *heapGroups = NULL;
    GeoCache::Group *groups = NULL;
    if (outGroups) {
        groups = stackGroups;
        if (out->view.groupCount > stackCapacity) {
            heapGroups = (GeoCache::Group *)PortMemoryMalloc((size_t)out->view.groupCount * sizeof(GeoCache::Group),
                                                             PORT_MEMORY_RETRIED);
            if (!heapGroups)
                return PORT_GEOCACHE_NO_MEMORY;
            groups = heapGroups;
        }
    }

    int64_t totalTriangles = 0;
    RwUInt32 headerMeshFlags = 0;
    for (uint32_t g = 0; g < out->view.groupCount; g++) {
        GeoCache::Group localGroup;
        GeoCache::Group *grp = groups ? &groups[g] : &localGroup;
        GeoCache::ReadGroup(out->view, g, grp);
        if (grp->indexCount == 0 || (uint64_t)grp->firstIndex + grp->indexCount > info.indexCount ||
            MissingAssetsIsStandIn(grp->texture) || !isfinite(grp->ambient) || !isfinite(grp->specular) ||
            !isfinite(grp->diffuse)) {
            free(heapGroups);
            return PORT_GEOCACHE_DAMAGED;
        }
        GPU_Primitive_t gpuPrim = GPU_TRIANGLES;
        RwUInt32 meshFlag = 0;
        if (!MapCachedPrimitive(grp->primitive, &gpuPrim, &meshFlag)) {
            free(heapGroups);
            return PORT_GEOCACHE_DAMAGED;
        }
        if (g == 0)
            headerMeshFlags = meshFlag;
        else if (meshFlag != headerMeshFlags) {
            free(heapGroups);
            return PORT_GEOCACHE_DAMAGED;
        }
        if (gpuPrim == GPU_TRIANGLES)
            totalTriangles += (int64_t)(grp->indexCount / 3);
        else if (grp->indexCount >= 3)
            totalTriangles += (int64_t)(grp->indexCount - 2);
        if (totalTriangles > INT32_MAX) {
            free(heapGroups);
            return PORT_GEOCACHE_DAMAGED;
        }
    }

    if (out->view.effectBytes != (uint64_t)out->view.effectCount * GeoCache::EFFECT_RECORD_BYTES) {
        free(heapGroups);
        return PORT_GEOCACHE_DAMAGED;
    }
    if (out->view.effectCount > 0 && g2dEffectPluginOffset <= 0) {
        free(heapGroups);
        return PORT_GEOCACHE_DAMAGED;
    }
    for (uint32_t e = 0; e < out->view.effectCount; e++) {
        GeoCache::EffectRecord rec;
        if (GeoCache::ReadEffect(out->view, e, &rec) != GeoCache::REASON_OK || !ValidCachedEffectType(rec.type) ||
            !ValidCachedEffectFloats(rec)) {
            free(heapGroups);
            return PORT_GEOCACHE_DAMAGED;
        }
    }

    out->vertexLayout = vertexLayout;
    out->vertBytes = expectedVertBytes;
    out->headerMeshFlags = headerMeshFlags;
    out->totalTriangles = (RwInt32)totalTriangles;
    if (outGroups)
        *outGroups = groups;
    if (outHeapGroups)
        *outHeapGroups = heapGroups;
    return PORT_GEOCACHE_BUILT;
}

}  // namespace

namespace PortPipeInternal {

void CaptureAtomicGeoCache(const RxPipelineNode *self, RpAtomic *atomic, RpGeometry *geometry, const RpSkin *skin,
                           RwInt32 numMorphTargets, const InstanceSource &source, const RwResEntry *entry)
{
    int32 modelIndex = CVisibilityPlugins::GetModelInfoIndex(atomic);
    if (!PortGeoCacheShouldCapture(modelIndex))
        return;

    u64 startTicks = svcGetSystemTick();
    CBaseModelInfo *mi = CModelInfo::GetModelInfo(modelIndex);
    if (!mi || mi->GetRwModelType() != rpATOMIC) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    CAtomicModelInfo *ami = mi->AsAtomicModelInfoPtr();
    if (!ami || ami->GetIsUpgrade() || mi->AsDamageAtomicModelInfoPtr() != NULL) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    if (source.skinned || skin != NULL || numMorphTargets != 1 || source.positionsEnd != NULL) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    const RpMeshHeader *header = source.meshHeader;
    const GeometryInstance *instance = (const GeometryInstance *)(entry + 1);
    if ((geometry->flags & rpGEOMETRYNATIVE) || !header || (header->flags & rpMESHHEADERUNINDEXED) ||
        !instance->vertices || !instance->indices || instance->numVertices == 0 ||
        instance->numVertices > GeoCache::MAX_VERTICES || header->numMeshes == 0 ||
        header->numMeshes > GeoCache::MAX_GROUPS || instance->numMeshes != header->numMeshes) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    if (g_BreakablePlugin > 0 && *RWPLUGINOFFSET(void *, geometry, g_BreakablePlugin) != NULL) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    const NodeData *node = (const NodeData *)self->privateData;
    if ((node && node->callback != NULL) || RpMatFXAtomicQueryEffects(atomic) != 0) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    // Short of memory now, the model is captured on a later load that has its night colours.
    if (PortPipeNightColoursLost(geometry))
        return;
    const MeshInstance *meshes = (const MeshInstance *)(instance + 1);
    uint32_t totalIndices = 0;
    for (RwUInt16 g = 0; g < instance->numMeshes; g++) {
        RpMaterial *mat = meshes[g].material;
        uint8_t encodedPrim = 0;
        if (!mat || meshes[g].numIndices == 0 || RpMatFXMaterialGetEffects(mat) != rpMATFXEFFECTNULL ||
            (CBMATFX_GET_PASS_CFG(mat) & CBMATFX_PASS_BITS) != 0 || RpMaterialUVAnimExists(mat) ||
            !EncodeCachedPrimitive(meshes[g].primitive, &encodedPrim)) {
            PortGeoCacheExcludeModel(modelIndex);
            return;
        }
        // A stand-in lasts until its file loads again, so the model stays open for capture.
        if (mat->texture && MissingAssetsIsStandIn(mat->texture->name))
            return;
        totalIndices += meshes[g].numIndices;
    }
    if (totalIndices == 0) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    uint32_t effectCount = RpGeometryGetNum2dEffects(geometry);
    if (effectCount > (1u << 16)) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }
    for (uint32_t e = 0; e < effectCount; e++) {
        GeoCache::EffectRecord check;
        if (!FillCacheEffect(RpGeometryGet2dEffect(geometry, e), &check)) {
            PortGeoCacheExcludeModel(modelIndex);
            return;
        }
    }

    uint32_t vertexStride = 0;
    PortWorldLayoutBuffer(instance->vertexLayout, NULL, NULL, &vertexStride, NULL);
    if (vertexStride < 12 || vertexStride > 64) {
        PortGeoCacheExcludeModel(modelIndex);
        return;
    }

    GeoCache::EntryInfo info;
    memset(&info, 0, sizeof(info));
    if (instance->normals)
        info.flags |= GeoCache::ENTRY_NORMALS;
    if (source.night)
        info.flags |= GeoCache::ENTRY_NIGHT_COLOURS;
    if (source.texCoords1)
        info.flags |= GeoCache::ENTRY_SECOND_UV;
    if (instance->pack.packed)
        info.flags |= GeoCache::ENTRY_PACKED;
    info.geometryFlags = PortGeoCacheEffectiveGeometryFlags(geometry, geometry->flags);
    info.pipeline = GetPipelineID(atomic);
    info.vertexCount = instance->numVertices;
    info.vertexStride = vertexStride;
    info.indexCount = totalIndices;
    const RwSphere &sphere = geometry->morphTarget[0].boundingSphere;
    info.sphere[0] = sphere.center.x;
    info.sphere[1] = sphere.center.y;
    info.sphere[2] = sphere.center.z;
    info.sphere[3] = sphere.radius;
    if (source.positions && source.numVertices > 0) {
        info.boxMin[0] = info.boxMax[0] = source.positions[0].x;
        info.boxMin[1] = info.boxMax[1] = source.positions[0].y;
        info.boxMin[2] = info.boxMax[2] = source.positions[0].z;
        for (RwUInt32 v = 1; v < source.numVertices; v++) {
            const RwV3d &p = source.positions[v];
            if (p.x < info.boxMin[0])
                info.boxMin[0] = p.x;
            if (p.x > info.boxMax[0])
                info.boxMax[0] = p.x;
            if (p.y < info.boxMin[1])
                info.boxMin[1] = p.y;
            if (p.y > info.boxMax[1])
                info.boxMax[1] = p.y;
            if (p.z < info.boxMin[2])
                info.boxMin[2] = p.z;
            if (p.z > info.boxMax[2])
                info.boxMax[2] = p.z;
        }
    }
    for (int i = 0; i < 3; i++) {
        info.posOffset[i] = instance->pack.posOffset[i];
        info.posScale[i] = instance->pack.posScale[i];
    }
    for (int i = 0; i < 2; i++) {
        info.uvOffset[i] = instance->pack.uvOffset[i];
        info.uvScale[i] = instance->pack.uvScale[i];
    }

    uint32_t groupCount = instance->numMeshes;
    GeoCache::Group stackGroups[32];
    GeoCache::Group *heapGroups = NULL;
    GeoCache::Group *groups = stackGroups;
    if (groupCount > 32) {
        heapGroups = (GeoCache::Group *)malloc((size_t)groupCount * sizeof(GeoCache::Group));
        if (!heapGroups)
            return;
        groups = heapGroups;
    }
    const bool hasAlphaOverride = PortGeoCacheHasAlphaOverride(geometry);
    for (uint32_t g = 0; g < groupCount; g++) {
        GeoCache::Group &dst = groups[g];
        RpMaterial *mat = meshes[g].material;
        memset(&dst, 0, sizeof(dst));
        dst.firstIndex = meshes[g].firstIndex;
        dst.indexCount = meshes[g].numIndices;
        if (!EncodeCachedPrimitive(meshes[g].primitive, &dst.primitive)) {
            PortGeoCacheExcludeModel(modelIndex);
            free(heapGroups);
            return;
        }
        dst.vertexAlpha = meshes[g].vertexAlpha ? 1 : 0;
        dst.color[0] = mat->color.red;
        dst.color[1] = mat->color.green;
        dst.color[2] = mat->color.blue;
        uint8_t alpha = mat->color.alpha;
        if (hasAlphaOverride) {
            for (RwInt32 m = 0; m < geometry->matList.numMaterials; m++) {
                if (geometry->matList.materials[m] == mat) {
                    alpha = PortGeoCacheEffectiveMaterialAlpha(geometry, m, alpha);
                    break;
                }
            }
        }
        dst.color[3] = alpha;
        dst.ambient = mat->surfaceProps.ambient;
        dst.specular = mat->surfaceProps.specular;
        dst.diffuse = mat->surfaceProps.diffuse;
        if (mat->texture) {
            dst.materialFlags = mat->texture->filterAddressing;
            CopyCacheText(dst.texture, sizeof(dst.texture), mat->texture->name);
            CopyCacheText(dst.mask, sizeof(dst.mask), mat->texture->mask);
        }
    }

    uint32_t effectBytes = effectCount * GeoCache::EFFECT_RECORD_BYTES;
    uint8_t stackEffects[8 * GeoCache::EFFECT_RECORD_BYTES];
    uint8_t *heapEffects = NULL;
    uint8_t *effectData = NULL;
    if (effectBytes > 0) {
        if (effectCount <= 8) {
            effectData = stackEffects;
        } else {
            heapEffects = (uint8_t *)malloc(effectBytes);
            if (!heapEffects) {
                free(heapGroups);
                return;
            }
            effectData = heapEffects;
        }
        for (uint32_t e = 0; e < effectCount; e++) {
            GeoCache::EffectRecord rec;
            FillCacheEffect(RpGeometryGet2dEffect(geometry, e), &rec);
            GeoCache::WriteEffect(rec, effectData + (size_t)e * GeoCache::EFFECT_RECORD_BYTES);
        }
    }

    TexCache::Buffer *buf = PortGeoCacheAllocBuffer();
    if (buf && GeoCache::BuildEntry(info, groups, groupCount, effectData, effectBytes, effectCount, instance->vertices,
                                    instance->indices, buf) == GeoCache::REASON_OK) {
        ValidatedEntry validated;
        PortGeoCacheBuild check =
            ValidateCachedEntry(buf->Data(), (uint32_t)buf->Size(), &validated, NULL, 0u, NULL, NULL);
        if (check == PORT_GEOCACHE_BUILT) {
            PortGeoCacheEnqueue(modelIndex, buf);
            buf = NULL;
        } else if (check == PORT_GEOCACHE_DAMAGED) {
            PortGeoCacheExcludeModel(modelIndex);
        }
    }
    PortGeoCacheFreeBuffer(buf);
    free(heapEffects);
    free(heapGroups);

    u64 elapsedTicks = svcGetSystemTick() - startTicks;
    uint32_t us = (uint32_t)((elapsedTicks * 1000000ull + SYSCLOCK_ARM11 / 2) / SYSCLOCK_ARM11);
    PortGeoCacheRecordMainUs(us);
}

}  // namespace PortPipeInternal

PortGeoCacheBuild PortGeoCacheBuildAtomic(int modelIndex, const uint8_t *buffer, uint32_t bufferBytes,
                                          uint32_t *outHeapBytes, uint32_t *outBlockBytes)
{
    uint32_t nativeBytes = 0;
    uint32_t nativeCrc = 0;
    if (!buffer || bufferBytes < GeoCache::ENTRY_HEADER_BYTES ||
        !PortGeoCacheGetEntryMeta(modelIndex, &nativeBytes, &nativeCrc))
        return PORT_GEOCACHE_DAMAGED;
    (void)nativeCrc;
    if (nativeBytes < GeoCache::ENTRY_HEADER_BYTES || nativeBytes > bufferBytes)
        return PORT_GEOCACHE_DAMAGED;

    CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(modelIndex);
    if (!pModelInfo || pModelInfo->GetRwModelType() != rpATOMIC)
        return PORT_GEOCACHE_DAMAGED;
    CAtomicModelInfo *pAtomicModelInfo = pModelInfo->AsAtomicModelInfoPtr();
    if (!pAtomicModelInfo || pAtomicModelInfo->GetIsUpgrade() || pModelInfo->AsDamageAtomicModelInfoPtr() != NULL)
        return PORT_GEOCACHE_DAMAGED;

    // Validate header, magic, counts, and bounds on stream-in without per-load CRC32 hashing.
    GeoCache::Group stackGroups[32];
    GeoCache::Group *heapGroups = NULL;
    GeoCache::Group *groups = NULL;
    ValidatedEntry validated;
    PortGeoCacheBuild validStatus =
        ValidateCachedEntry(buffer, nativeBytes, &validated, stackGroups, 32u, &groups, &heapGroups);
    if (validStatus != PORT_GEOCACHE_BUILT)
        return validStatus;
    const GeoCache::EntryView &view = validated.view;
    const GeoCache::EntryInfo &info = view.info;
    int vertexLayout = validated.vertexLayout;
    uint64_t expectedVertBytes = validated.vertBytes;
    RwUInt32 headerMeshFlags = validated.headerMeshFlags;
    RwInt32 totalTriangles = validated.totalTriangles;

    // The entry is checked by now, so only a lack of memory can stop the build.
    RwUInt8 *storage = (RwUInt8 *)linearAlloc(view.blockBytes);
    if (!storage && PortRenderReleaseDeferred())
        storage = (RwUInt8 *)linearAlloc(view.blockBytes);
    if (!storage) {
        PortMemoryLinearShortfall(view.blockBytes);
        free(heapGroups);
        return PORT_GEOCACHE_NO_MEMORY;
    }
    memcpy(storage, view.block, view.blockBytes);
    PortGpuFlush(storage, view.blockBytes);

    RwUInt32 geomFlags = (RwUInt32)info.geometryFlags & ~(RwUInt32)rpGEOMETRYNATIVE;
    RpGeometry *pGeom = RpGeometryCreate(0, 0, geomFlags);
    if (!pGeom) {
        linearFree(storage);
        free(heapGroups);
        return PORT_GEOCACHE_NO_MEMORY;
    }
    pGeom->numVertices = (RwInt32)info.vertexCount;
    pGeom->numTriangles = totalTriangles;
    pGeom->morphTarget[0].boundingSphere.center.x = info.sphere[0];
    pGeom->morphTarget[0].boundingSphere.center.y = info.sphere[1];
    pGeom->morphTarget[0].boundingSphere.center.z = info.sphere[2];
    pGeom->morphTarget[0].boundingSphere.radius = info.sphere[3];

    if ((info.flags & GeoCache::ENTRY_NIGHT_COLOURS) != 0)
        PortPipeMarkGeoCacheNightColours(pGeom);

    for (uint32_t g = 0; g < view.groupCount; g++) {
        const GeoCache::Group &grp = groups[g];
        RpMaterial *mat = RpMaterialCreate();
        if (!mat) {
            RpGeometryDestroy(pGeom);
            linearFree(storage);
            free(heapGroups);
            return PORT_GEOCACHE_NO_MEMORY;
        }
        mat->color.red = grp.color[0];
        mat->color.green = grp.color[1];
        mat->color.blue = grp.color[2];
        mat->color.alpha = grp.color[3];
        mat->surfaceProps.ambient = grp.ambient;
        mat->surfaceProps.specular = grp.specular;
        mat->surfaceProps.diffuse = grp.diffuse;
        if (grp.texture[0])
            mat->texture = RwTextureRead(grp.texture, grp.mask[0] ? grp.mask : NULL);
        RwInt32 matIdx = _rpMaterialListAppendMaterial(&pGeom->matList, mat);
        RpMaterialDestroy(mat);
        if (matIdx < 0) {
            RpGeometryDestroy(pGeom);
            linearFree(storage);
            free(heapGroups);
            return PORT_GEOCACHE_NO_MEMORY;
        }
    }

    RwUInt32 meshHeaderBytes = (RwUInt32)(sizeof(RpMeshHeader) + view.groupCount * sizeof(RpMesh));
    RpMeshHeader *meshHeader = _rpMeshHeaderCreate(meshHeaderBytes);
    if (!meshHeader) {
        RpGeometryDestroy(pGeom);
        linearFree(storage);
        free(heapGroups);
        return PORT_GEOCACHE_NO_MEMORY;
    }
    RwUInt16 serial = (RwUInt16)_rpMeshGetNextSerialNumber();
    if (serial == 0)
        serial = (RwUInt16)_rpMeshGetNextSerialNumber();
    if (serial == 0)
        serial = 1;
    meshHeader->flags = headerMeshFlags;
    meshHeader->numMeshes = (RwUInt16)view.groupCount;
    meshHeader->serialNum = serial;
    meshHeader->totalIndicesInMesh = info.indexCount;
    meshHeader->firstMeshOffset = 0;
    RpMesh *rpMeshes = (RpMesh *)(meshHeader + 1);
    for (uint32_t g = 0; g < view.groupCount; g++) {
        rpMeshes[g].material = pGeom->matList.materials[g];
        rpMeshes[g].numIndices = (RwInt32)groups[g].indexCount;
        rpMeshes[g].indices = NULL;
    }
    pGeom->mesh = meshHeader;

    uint32_t effectHeapBytes = 0;
    if (!BuildCachedEffects(pGeom, view, &effectHeapBytes)) {
        RpGeometryDestroy(pGeom);
        linearFree(storage);
        free(heapGroups);
        return PORT_GEOCACHE_NO_MEMORY;
    }

    RpAtomic *pAtomic = RpAtomicCreate();
    RwFrame *pFrame = pAtomic ? RwFrameCreate() : NULL;
    RwInt32 instanceBytes = (RwInt32)(sizeof(GeometryInstance) + view.groupCount * sizeof(MeshInstance));
    // Pin GeoCache entries so RwResources never evicts a shell geometry without CPU vertices.
    RwResEntry *entry =
        (pAtomic && pFrame)
            ? PortRwResourcesAllocatePinnedResEntry(pGeom, &pGeom->repEntry, instanceBytes, DestroyInstance)
            : NULL;
    if (!entry) {
        if (pFrame)
            RwFrameDestroy(pFrame);
        if (pAtomic)
            RpAtomicDestroy(pAtomic);
        RpGeometryDestroy(pGeom);
        linearFree(storage);
        free(heapGroups);
        return PORT_GEOCACHE_NO_MEMORY;
    }

    GeometryInstance *inst = (GeometryInstance *)(entry + 1);
    memset(inst, 0, (size_t)instanceBytes);
    inst->storage = storage;
    inst->bytes = view.blockBytes;
    inst->vertices = storage;
    inst->indices = (RwUInt16 *)(storage + expectedVertBytes);
    inst->vertexPhysAddr = osConvertVirtToPhys(inst->vertices);
    inst->indicesPhysAddr = info.indexCount ? osConvertVirtToPhys(inst->indices) : 0;
    inst->numVertices = info.vertexCount;
    inst->serialNumber = serial;
    inst->numMeshes = (RwUInt16)view.groupCount;
    inst->normals = (info.flags & GeoCache::ENTRY_NORMALS) != 0;
    inst->hasMatFxEnv = false;
    inst->hasNightColours = (info.flags & GeoCache::ENTRY_NIGHT_COLOURS) != 0;
    inst->isSkinned = false;
    inst->vertexLayout = vertexLayout;
    if (info.flags & GeoCache::ENTRY_PACKED) {
        inst->pack.packed = true;
        for (int i = 0; i < 3; i++) {
            inst->pack.posOffset[i] = info.posOffset[i];
            inst->pack.posScale[i] = info.posScale[i];
        }
        for (int i = 0; i < 2; i++) {
            inst->pack.uvOffset[i] = info.uvOffset[i];
            inst->pack.uvScale[i] = info.uvScale[i];
        }
    } else {
        PortWorldPackIdentity(&inst->pack);
    }

    MeshInstance *meshes = (MeshInstance *)(inst + 1);
    for (uint32_t g = 0; g < view.groupCount; g++) {
        GPU_Primitive_t groupPrim = GPU_TRIANGLES;
        RwUInt32 unusedFlag = 0;
        MapCachedPrimitive(groups[g].primitive, &groupPrim, &unusedFlag);
        meshes[g].material = pGeom->matList.materials[g];
        meshes[g].firstIndex = groups[g].firstIndex;
        meshes[g].numIndices = groups[g].indexCount;
        meshes[g].primitive = groupPrim;
        meshes[g].vertexAlpha = groups[g].vertexAlpha != 0;
    }
    free(heapGroups);

    // PortRwResourcesAllocatePinnedResEntry already attached repEntry; record linear storage ownership now.
    pGeom->lockedSinceLastInst = 0;
    PortRenderGeometryAlloc(view.blockBytes);

    SetPipelineID(pAtomic, info.pipeline);
    RpAtomicSetGeometry(pAtomic, pGeom, 0);
    RpGeometryDestroy(pGeom);
    RpAtomicSetFrame(pAtomic, pFrame);
    CVisibilityPlugins::SetAtomicRenderCallback(pAtomic, NULL);
    pAtomicModelInfo->SetAtomic(pAtomic);
    CVisibilityPlugins::SetModelInfoIndex(pAtomic, modelIndex);

    uint32_t heapBytes = (uint32_t)(sizeof(RpAtomic) + sizeof(RpGeometry) + sizeof(RpMorphTarget) + sizeof(RwFrame) +
                                    meshHeaderBytes + view.groupCount * (sizeof(RpMaterial *) + sizeof(RpMaterial)) +
                                    effectHeapBytes);
    if (outHeapBytes)
        *outHeapBytes = heapBytes;
    if (outBlockBytes)
        *outBlockBytes = view.blockBytes;
    return PORT_GEOCACHE_BUILT;
}
