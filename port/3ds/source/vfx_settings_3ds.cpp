// Runtime visual effects toggle state and lookup names.
#include "vfx_settings_3ds.h"

#include "data_root_3ds.h"
#include "wide_aa_3ds.h"

#include <stddef.h>

namespace {

bool vfxEnabled[PORT_VFX_COUNT] = {
    true, true, true, false, true, false, true, true, false, true,
};

const char *const vfxNames[PORT_VFX_COUNT] = {
    "bloom", "shadow", "fraglight", "stencil", "matfx", "hqtex", "gpuskin", "shadows", "ps2light", "heathaze",
};

int top2dMode = PORT_TOP_2D_NORMAL;
bool oldModelLimits = false;
bool ps2DataSet = false;
int skyCutOverride = -1;
bool bilinearMip = false;
int shadowAtlasOverride = -1;

bool AllEffectsOff()
{
    return !vfxEnabled[PORT_VFX_BLOOM] && !vfxEnabled[PORT_VFX_REALTIME_SHADOW] &&
           !vfxEnabled[PORT_VFX_FRAG_LIGHTING] && !vfxEnabled[PORT_VFX_MATFX_ENV] &&
           !vfxEnabled[PORT_VFX_SHADOWS];
}

}  // namespace

void PortVfxSetStereoActive(bool active) { (void)active; }

bool PortVfxGetBloom() { return vfxEnabled[PORT_VFX_BLOOM]; }
void PortVfxSetBloom(bool enabled) { vfxEnabled[PORT_VFX_BLOOM] = enabled; }

bool PortVfxGetRealTimeShadow() { return vfxEnabled[PORT_VFX_SHADOWS] && vfxEnabled[PORT_VFX_REALTIME_SHADOW]; }
void PortVfxSetRealTimeShadow(bool enabled) { vfxEnabled[PORT_VFX_REALTIME_SHADOW] = enabled; }

bool PortVfxGetFragLighting() { return vfxEnabled[PORT_VFX_FRAG_LIGHTING]; }
void PortVfxSetFragLighting(bool enabled) { vfxEnabled[PORT_VFX_FRAG_LIGHTING] = enabled; }

bool PortVfxGetStencilShadows() { return vfxEnabled[PORT_VFX_SHADOWS] && vfxEnabled[PORT_VFX_STENCIL_SHADOWS]; }
void PortVfxSetStencilShadows(bool enabled) { vfxEnabled[PORT_VFX_STENCIL_SHADOWS] = enabled; }

bool PortVfxGetMatFxEnv() { return vfxEnabled[PORT_VFX_MATFX_ENV]; }
void PortVfxSetMatFxEnv(bool enabled) { vfxEnabled[PORT_VFX_MATFX_ENV] = enabled; }

bool PortVfxGetHqTextures() { return vfxEnabled[PORT_VFX_HQ_TEXTURES]; }
void PortVfxSetHqTextures(bool enabled) { vfxEnabled[PORT_VFX_HQ_TEXTURES] = enabled; }

bool PortVfxGetGpuSkinning() { return vfxEnabled[PORT_VFX_GPU_SKINNING]; }
void PortVfxSetGpuSkinning(bool enabled) { vfxEnabled[PORT_VFX_GPU_SKINNING] = enabled; }

bool PortVfxGetShadows() { return vfxEnabled[PORT_VFX_SHADOWS]; }
void PortVfxSetShadows(bool enabled) { vfxEnabled[PORT_VFX_SHADOWS] = enabled; }

bool PortVfxGetPs2Lighting() { return vfxEnabled[PORT_VFX_PS2_LIGHTING]; }
void PortVfxSetPs2Lighting(bool enabled) { vfxEnabled[PORT_VFX_PS2_LIGHTING] = enabled; }

bool PortVfxGetHeatHaze() { return vfxEnabled[PORT_VFX_HEAT_HAZE]; }
void PortVfxSetHeatHaze(bool enabled) { vfxEnabled[PORT_VFX_HEAT_HAZE] = enabled; }

int PortVfxGetTop2DMode() { return top2dMode; }
void PortVfxSetTop2DMode(int mode) { top2dMode = PortTop2DSanitizeMode(mode); }

void PortVfxSetOldModelLimits(bool active) { oldModelLimits = active; }
bool PortVfxGetOldModelLimits() { return oldModelLimits; }

void PortVfxSetPs2DataSet(bool active) { ps2DataSet = active; }
bool PortVfxGetPs2DataSet() { return ps2DataSet; }
bool PortVfxIsPs2Data() { return ps2DataSet || PortDataIsPs2(); }

void PortVfxSetSkyCutOverride(int mode) { skyCutOverride = mode < 0 ? -1 : (mode != 0 ? 1 : 0); }
int PortVfxGetSkyCutOverride() { return skyCutOverride; }

bool PortVfxSkyCutActive() { return skyCutOverride >= 0 ? skyCutOverride != 0 : oldModelLimits; }

bool PortVfxRenderPointLightFog() { return !AllEffectsOff() && !PortVfxSkyCutActive(); }

bool PortVfxGetBilinearMip() { return bilinearMip; }
void PortVfxSetBilinearMip(bool bilinear) { bilinearMip = bilinear; }

void PortVfxSetShadowAtlasOverride(int mode) { shadowAtlasOverride = mode < 0 ? -1 : (mode != 0 ? 1 : 0); }
int PortVfxGetShadowAtlasOverride() { return shadowAtlasOverride; }

void PortVfxSetWorldShadowMode(int mode)
{
    if (mode == 2 && PortVfxIsPs2Data())
        mode = 1;
    if (mode == 2) {
        vfxEnabled[PORT_VFX_STENCIL_SHADOWS] = true;
        shadowAtlasOverride = 0;
    } else if (mode == 1) {
        vfxEnabled[PORT_VFX_STENCIL_SHADOWS] = true;
        shadowAtlasOverride = -1;
    } else {
        vfxEnabled[PORT_VFX_STENCIL_SHADOWS] = false;
        shadowAtlasOverride = -1;
    }
}

int PortVfxGetWorldShadowMode()
{
    if (shadowAtlasOverride == 1)
        return 1;
    if (!vfxEnabled[PORT_VFX_STENCIL_SHADOWS])
        return 0;
    if (shadowAtlasOverride == 0)
        return PortVfxIsPs2Data() ? 1 : 2;
    return 1;
}

bool PortVfxUseShadowAtlas()
{
    if (!vfxEnabled[PORT_VFX_SHADOWS])
        return false;
    if (PortVfxIsPs2Data())
        return shadowAtlasOverride == 1 || vfxEnabled[PORT_VFX_STENCIL_SHADOWS];
    if (shadowAtlasOverride >= 0)
        return shadowAtlasOverride != 0;
    return vfxEnabled[PORT_VFX_STENCIL_SHADOWS];
}

bool PortVfxUseLegacyStencilShadows()
{
    if (PortVfxIsPs2Data())
        return false;
    return PortVfxGetStencilShadows() && !PortVfxUseShadowAtlas();
}

bool PortVfxGetById(int id)
{
    return id >= 0 && id < PORT_VFX_COUNT ? vfxEnabled[id] : false;
}

void PortVfxSetById(int id, bool enabled)
{
    if (id >= 0 && id < PORT_VFX_COUNT)
        vfxEnabled[id] = enabled;
}

const char *PortVfxName(int id)
{
    return id >= 0 && id < PORT_VFX_COUNT ? vfxNames[id] : NULL;
}
