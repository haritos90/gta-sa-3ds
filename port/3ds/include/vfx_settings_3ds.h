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
    // Enable heat-haze distortion quads behind fires, exhausts, and hot weather.
    PORT_VFX_HEAT_HAZE,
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
bool PortVfxGetHeatHaze();
void PortVfxSetHeatHaze(bool enabled);

// Top-screen 2D output super-resolution mode (0 = 400x240, 1 = 2x AA, 2 = 800x240 wide).
int PortVfxGetTop2DMode();
void PortVfxSetTop2DMode(int mode);

// Determine whether a vehicle atomic may run specular highlighting.
static inline bool PortVehicleAllowSpecMap(bool lighting, bool matfxEnv, bool stereoActive, bool scorched,
                                           bool noExtraPasses)
{
    return lighting && matfxEnv && !stereoActive && !scorched && !noExtraPasses;
}

// Scale and desaturate directional vehicle specular light to prevent sunset orange blowout.
static inline void PortVehicleSpecularTint(float r, float g, float b, float *outR, float *outG, float *outB)
{
    const float sr = r * 0.50f;
    const float sg = g * 0.50f;
    const float sb = b * 0.50f;
    const float lum = 0.299f * sr + 0.587f * sg + 0.114f * sb;
    const float neutral = 0.35f;
    float tr = sr * (1.0f - neutral) + lum * neutral;
    float tg = sg * (1.0f - neutral) + lum * neutral;
    float tb = sb * (1.0f - neutral) + lum * neutral;
    *outR = tr < 0.0f ? 0.0f : (tr > 0.55f ? 0.55f : tr);
    *outG = tg < 0.0f ? 0.0f : (tg > 0.55f ? 0.55f : tg);
    *outB = tb < 0.0f ? 0.0f : (tb > 0.55f ? 0.55f : tb);
}

// Track active Old 3DS limits and optional overrides for sky/fog cuts and mip filtering.
void PortVfxSetOldModelLimits(bool active);
bool PortVfxGetOldModelLimits();
// Track whether active game data uses PS2 models lacking PC stencil shadow meshes.
void PortVfxSetPs2DataSet(bool active);
bool PortVfxGetPs2DataSet();
bool PortVfxIsPs2Data();
void PortVfxSetSkyCutOverride(int mode);
int PortVfxGetSkyCutOverride();
bool PortVfxSkyCutActive();
bool PortVfxRenderPointLightFog();
bool PortVfxGetBilinearMip();
void PortVfxSetBilinearMip(bool bilinear);
// Override multi-caster shadow atlas mode (-1 = follow stencil toggle, 0 = off, 1 = on).
void PortVfxSetShadowAtlasOverride(int mode);
int PortVfxGetShadowAtlasOverride();
// Select multi-caster world shadows mode (0 = off, 1 = atlas, 2 = legacy stencil).
void PortVfxSetWorldShadowMode(int mode);
int PortVfxGetWorldShadowMode();
bool PortVfxUseShadowAtlas();
bool PortVfxUseLegacyStencilShadows();

bool PortVfxGetById(int id);
void PortVfxSetById(int id, bool enabled);
const char *PortVfxName(int id);

#endif
