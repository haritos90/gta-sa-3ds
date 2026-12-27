#ifndef GTASA_3DS_VFX_SETTINGS_H
#define GTASA_3DS_VFX_SETTINGS_H

// Runtime toggles for optional 3DS visual effects.
enum PortVfxEffect {
    PORT_VFX_BLOOM,
    PORT_VFX_REALTIME_SHADOW,
    PORT_VFX_FRAG_LIGHTING,
    PORT_VFX_STENCIL_SHADOWS,
    PORT_VFX_MATFX_ENV,
    PORT_VFX_HQ_TEXTURES,
    // Enable hardware four-weight GPU vertex-shader skinning for meshes.
    PORT_VFX_GPU_SKINNING,
    // Master toggle controlling all cast world, player, and stencil shadows.
    PORT_VFX_SHADOWS,
    // Filter the frame with the PlayStation 2 colour formula instead of the PC one.
    PORT_VFX_PS2_LIGHTING,
    PORT_VFX_COUNT,
};

// Values of the stored lighting choice.
enum PortLighting {
    PORT_LIGHTING_PC,
    PORT_LIGHTING_PS2,
    PORT_LIGHTING_COUNT,
};

// Any unknown value means the PC lighting.
static inline int PortLightingSanitize(int value)
{
    return value == PORT_LIGHTING_PS2 ? PORT_LIGHTING_PS2 : PORT_LIGHTING_PC;
}

bool PortVfxGetBloom();
void PortVfxSetBloom(bool enabled);
bool PortVfxGetRealTimeShadow();
void PortVfxSetRealTimeShadow(bool enabled);
bool PortVfxGetFragLighting();
void PortVfxSetFragLighting(bool enabled);
bool PortVfxGetStencilShadows();
void PortVfxSetStencilShadows(bool enabled);
bool PortVfxGetMatFxEnv();
void PortVfxSetMatFxEnv(bool enabled);
bool PortVfxGetHqTextures();
void PortVfxSetHqTextures(bool enabled);
bool PortVfxGetGpuSkinning();
void PortVfxSetGpuSkinning(bool enabled);
bool PortVfxGetShadows();
void PortVfxSetShadows(bool enabled);
bool PortVfxGetPs2Lighting();
void PortVfxSetPs2Lighting(bool enabled);

// Top-screen 2D output super-resolution mode (0 = 400x240, 1 = 2x AA, 2 = 800x240 wide).
int PortVfxGetTop2DMode();
void PortVfxSetTop2DMode(int mode);

// Determine whether a vehicle atomic may run specular highlighting.
static inline bool PortVehicleAllowSpecMap(bool lighting, bool matfxEnv, bool stereoActive, bool scorched,
                                           bool noExtraPasses)
{
    return lighting && matfxEnv && !stereoActive && !scorched && !noExtraPasses;
}

// Track active Old 3DS limits and optional overrides for sky/fog cuts and mip filtering.
void PortVfxSetOldModelLimits(bool active);
bool PortVfxGetOldModelLimits();
void PortVfxSetSkyCutOverride(int mode);
int PortVfxGetSkyCutOverride();
bool PortVfxSkyCutActive();
bool PortVfxRenderPointLightFog();
bool PortVfxGetBilinearMip();
void PortVfxSetBilinearMip(bool bilinear);
// Override multi-caster shadow atlas mode (-1 = follow stencil toggle, 0 = off, 1 = on).
void PortVfxSetShadowAtlasOverride(int mode);
int PortVfxGetShadowAtlasOverride();
bool PortVfxUseShadowAtlas();
bool PortVfxUseLegacyStencilShadows();

bool PortVfxGetById(int id);
void PortVfxSetById(int id, bool enabled);
const char *PortVfxName(int id);

#endif
