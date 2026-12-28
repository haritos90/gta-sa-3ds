#include "PostEffects.h"
#ifdef PLATFORM_3DS
#include <sys/stat.h>
#include <3ds/gpu/enums.h>
#include "command_parts_3ds.h"
#include "fx_fill_3ds.h"
#include "heat_haze_3ds.h"
#include "paths_public_3ds.h"
#include "raster_texels_3ds.h"
#include "render_hooks_3ds.h"
#include "render_post_3ds.h"
#include "repeatable_3ds.h"
#include "stencil_shadow_3ds.h"
#include "vfx_settings_3ds.h"
#endif
#include "../RwStuff/handy.h"
#include "../RwStuff/lights.h"
#include "../RwStuff/setup.h"
#include "../skeleton/skeleton.h"
#include "../Core/Timer.h"
#include "../Peds/Ped.h"
#include "../Pipes/MBR/CustomBuildingDNPipeline.h"
#include "../Vehicles/WaterLevel.h"
#include "weather.h"
#include "color.h"
#include "clouds.h"
#include "Sprite.h"
#include "../Core/TimeCycle.h"
// specialfx.h isn't in the unit's precompiled header (precompiled_vtimer.h): its line is where the original's run has
// CSpecialFX::TriggerCameraFlash's copy (700c60), after CTimeCycle::GetHighLightMinIntensity
#include "specialfx.h"

#include "../Pipes/CustomBuildingRenderer.h"
#include "../Core/player.h"
#include "../Core/Camera.h"
#include "../Effects/fx.h"
#include "../Maths/Maths.h"
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include <stdio.h>
#include "../Core/General.h"
// the original's file works out Camera.h and handlingMgr.h's constants at startup (854750-8547f0, #383)
#include "../Vehicles/handlingMgr.h"

#include "zonecull.h"
#include "../Animation/CutsceneMgr.h"
#include "../Core/Debug.h"
#include "../Core/FileMgr.h"
#include "../Core/Game.h"
#include "../Effects/fxManager.h"
#include "../FrontEnd/Frontend.h"
#include "../jpeg/jpeg.h"
#include "../Peds/PlayerPed.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../Vehicles/Automobile.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Weapons/Weapon.h"

#include "../Core/Globals.h"

// the globals set at startup (their static initialisers)
float CPostEffects::m_fNightVisionSwitchOnFXCount = m_fNightVisionSwitchOnFXTime;
Int32 CPostEffects::m_HeatHazeFXScanSizeX = SCALE_HUD_X(24.0f);
Int32 CPostEffects::m_HeatHazeFXScanSizeY = SCALE_HUD_Y(24.0f);
Int32 CPostEffects::m_HeatHazeFXRenderSizeX = SCALE_HUD_X(24.0f);
Int32 CPostEffects::m_HeatHazeFXRenderSizeY = SCALE_HUD_Y(24.0f);
Int32 CPostEffects::m_RadiosityPixelsX = RsGlobal.screenWidth;
Int32 CPostEffects::m_RadiosityPixelsY = RsGlobal.screenHeight;

// The globals with values, Android's (PostEffects.cpp:75-183) in the original's .data order (8d5088-8d5208). The others
// are .bss, defined further down. Their initial values are tuning, named by the members they set
bool CPostEffects::m_bSeamRemover = true;
Int32 CPostEffects::m_SeamRemoverMode = 1;
Int32 CPostEffects::m_SeamRemoverShiftBottomRight = 1;
int32 CPostEffects::m_grainStrength = 64;
int32 CPostEffects::m_hilightStrength = 128;
int32 CPostEffects::m_hilightScale = 3;
int32 CPostEffects::m_hilightOffset = 2;
float CPostEffects::m_VisionFXDayNightBalance = 1.0f;
int32 CPostEffects::m_NightVisionGrainStrength = 48;
RwRGBA CPostEffects::m_NightVisionMainCol = {0, 130, 0, 255};
float CPostEffects::m_fNightVisionSwitchOnFXTime = 50.0f;
int32 CPostEffects::m_InfraredVisionGrainStrength = 64;
float CPostEffects::m_fInfraredVisionFilterRadius = 0.003f;
RwRGBAReal CPostEffects::m_fInfraredVisionHeatObjectCol = {1.0f, 0.0f, 0.0f, 1.0f};
RwRGBA CPostEffects::m_InfraredVisionCol = {110, 40, 60, 255};
RwRGBA CPostEffects::m_InfraredVisionMainCol = {100, 0, 200, 255};
int CPostEffects::m_HeatHazeFXHourOfDayStart = 10;
int CPostEffects::m_HeatHazeFXHourOfDayEnd = 19;
float CPostEffects::m_fHeatHazeFXFadeSpeed = 0.05f;
float CPostEffects::m_fHeatHazeFXInsideBuildingFadeSpeed = 0.5f;
Int32 CPostEffects::m_HeatHazeFXTypeLast = -1;
Int32 CPostEffects::m_HeatHazeFXIntensity = 150;
Int32 CPostEffects::m_HeatHazeFXSpeedMin = 6;
Int32 CPostEffects::m_HeatHazeFXSpeedMax = 10;
Int32 CPostEffects::m_DarknessFilterAlphaDefault = 170;
Int32 CPostEffects::m_DarknessFilterRadiosityIntensityLimit = 45;
// an RwRGBA, as the other colours: the original sets it up with no initialiser of its own
RwRGBA CPostEffects::m_CCTVcol = {0, 0, 0, 64};
bool CPostEffects::m_bSpeedFX = true;
Int32 CPostEffects::m_SpeedFXAlpha = 36;
bool CPostEffects::m_bSpeedFXUserFlag = true;
bool CPostEffects::m_bSpeedFXUserFlagCurrentFrame = true;
bool CPostEffects::m_bRadiosityLinearFilter = true;
bool CPostEffects::m_bRadiosityStripCopyMode = true;
Int32 CPostEffects::m_RadiosityFilterPasses = 2;
Int32 CPostEffects::m_RadiosityRenderPasses = 1;
Int32 CPostEffects::m_RadiosityIntensityLimit = 220;
Int32 CPostEffects::m_RadiosityIntensity = 35;
Int32 CPostEffects::m_RadiosityFilterUCorrection = 2;
Int32 CPostEffects::m_RadiosityFilterVCorrection = 2;
int32 CPostEffects::m_smokeyStrength = 128;
int32 CPostEffects::m_smokeyDistance = 75;
int32 CPostEffects::m_waterStrength = 64;
float CPostEffects::m_xoffset = 4.0f;
float CPostEffects::m_yoffset = 24.0f;
float CPostEffects::m_waterSpeed = 0.0015f;
float CPostEffects::m_waterFreq = 0.04f;
RwRGBA CPostEffects::m_waterCol = {64, 64, 64, 64};
bool CPostEffects::m_bWaterDepthDarkness = true;
float CPostEffects::m_fWaterFullDarknessDepth = 90.0f;
float CPostEffects::m_fWaterFXStartUnderWaterness = 0.535f;
int32 CPostEffects::m_colourLeftUOffset = 8;
int32 CPostEffects::m_colourRightUOffset = 8;
int32 CPostEffects::m_colourTopVOffset = 8;
int32 CPostEffects::m_colourBottomVOffset = 8;
float CPostEffects::m_colour1Multiplier = 1.0f;
float CPostEffects::m_colour2Multiplier = 1.0f;
float CPostEffects::SCREEN_EXTRA_MULT_CHANGE_RATE = 0.0005f;
float CPostEffects::SCREEN_EXTRA_MULT_BASE_CAP = 0.35f;
float CPostEffects::SCREEN_EXTRA_MULT_BASE_MULT = 1.0f;

// The file's .bss, from c3f860: the plain globals defined last to first (ms_imf to fDayNightBalanceParamOld),
// then the ones with an initialiser in the order they're defined (m_bSeamRemoverSeamSearchMode to gfFogRadius), the way
// cl lays out globals with an initialiser after the others (docs/decompiling.md, "The order of a file's .bss"), then
// the header constants and the globals set at startup. The members are Android's, in Android's order, with PC's
// ms_imf, m_pGrainRaster and pRasterFrontBuffer. Android has no initialisers on them; the `= 0`s stand for what the PC
// binary shows and neither binary can spell out. Nothing on PC reads m_defScreenXPosn, m_defScreenYPosn, the seam
// remover's three or m_pDmaPkt.
CPostEffects::imf CPostEffects::ms_imf;
bool CPostEffects::m_bSeamRemoverSeamSearchMode = false;
bool CPostEffects::m_bSeamRemoverDebugMode = false;
Int32 CPostEffects::m_SeamRemoverShiftTopLeft = 0;
RwRaster *CPostEffects::m_pGrainRaster = NULL;
bool CPostEffects::m_bGrainEnable = false;
bool CPostEffects::m_bHilightEnable = false;
bool CPostEffects::m_hilightMblur = false;
bool CPostEffects::m_bInCutscene = false;
bool CPostEffects::m_bNightVision = false;
bool CPostEffects::m_bInfraredVision = false;
bool CPostEffects::m_bHeatHazeFX = false;
bool CPostEffects::m_bHeatHazeMaskModeTest = false;
Int32 CPostEffects::m_HeatHazeFXType = 0;
Int32 CPostEffects::m_HeatHazeFXRandomShift = 0;
bool CPostEffects::m_bDarknessFilter = false;
bool CPostEffects::m_bCCTV = false;
bool CPostEffects::m_bFog = false;
bool CPostEffects::m_bSpeedFXTestMode = false;
float CPostEffects::m_fSpeedFXManualSpeedCurrentFrame = 0.0f;
bool CPostEffects::m_bRadiosity = false;
bool CPostEffects::m_bRadiosityDebug = false;
bool CPostEffects::m_bRadiosityBypassTimeCycleIntensityLimit = false;
bool CPostEffects::m_bDisableAllPostEffect = false;
bool CPostEffects::m_bSavePhotoFromScript = false;
bool CPostEffects::m_bRainEnable = false;
bool CPostEffects::m_smokeyEnable = false;
bool CPostEffects::m_waterEnable = false;
RwUInt128 *CPostEffects::m_pDmaPkt = NULL;
int32 CPostEffects::m_defScreenXPosn;
int32 CPostEffects::m_defScreenYPosn;
RwRaster *CPostEffects::pRasterFrontBuffer = NULL;
#ifdef PLATFORM_3DS
static bool s_frontBufferCopiedThisFrame;
static bool s_stencilDirtyThisFrame;

static void CaptureFrontBuffer(RwRaster *frontBuffer)
{
    if (s_frontBufferCopiedThisFrame || !frontBuffer)
        return;
    RwCameraEndUpdate(Scene.camera);
    RwRasterPushContext(frontBuffer);
    RwRasterRenderFast(RwCameraGetRaster(Scene.camera), 0, 0);
    RwRasterPopContext();
    RsCameraBeginUpdate(Scene.camera);
    s_frontBufferCopiedThisFrame = true;
}
#endif

// the filters' screen quad: two triangles. Real names unknown: Android has the literals
#define PE_QUAD_NUM_VERTICES 4  // real name unknown
#define PE_QUAD_NUM_INDICES 6  // real name unknown
static RwIm2DVertex pe_vertex[PE_QUAD_NUM_VERTICES];
static RwImVertexIndex pe_index[PE_QUAD_NUM_INDICES] = {0, 1, 2, 0, 2, 3};
// real name unknown: pe_index's six indices once more, right after it (8d5180, inside the asm's unk_8d5174), which
// nothing reads; only an external definition keeps an unread global in the object
RwImVertexIndex pe_indexCopy[PE_QUAD_NUM_INDICES] = {0, 1, 2, 0, 2, 3};

bool CPostEffects::m_bColorEnable = true;

// PS2 Visuals (#5791): the PS2's numbers, from the user's PS2 decompilation (gtasa-ps2-matching, PAL v1.03) and its
// disc's STREAM.INI. The PS2 draws at 640x448 (DEFAULT_SCREEN_WIDTH and DEFAULT_SCREEN_HEIGHT there): its pixel sizes
// are scaled from those to the screen's
#define PS2_SCREEN_WIDTH 640.0f   // real name unknown: the PS2's DEFAULT_SCREEN_WIDTH
#define PS2_SCREEN_HEIGHT 448.0f  // real name unknown: the PS2's DEFAULT_SCREEN_HEIGHT
// the PS2's STREAM.INI pe_ lines (PC's stream.ini has 0.0005, 0.35, 0.5, 16 for the offsets and no pe_bRadiosity)
#define PS2_STREAM_INI_LIGHT_CHANGE_RATE 0.0008f  // pe_lightchangerate
#define PS2_STREAM_INI_LIGHTING_BASE_CAP 0.35f    // pe_lightingbasecap
#define PS2_STREAM_INI_LIGHTING_BASE_MULT 0.4f    // pe_lightingbasemult
#define PS2_STREAM_INI_COLOUR_OFFSET 8            // pe_leftx, pe_topy, pe_rightx and pe_bottomy, in 16ths of a pixel
// the PS2's members' values where PC's differ (its PostEffects.cpp's .data): the grains are bit masks of the noise
#define PS2_NIGHT_VISION_GRAIN_STRENGTH 16     // m_NightVisionGrainStrength (PC's 48)
#define PS2_INFRARED_VISION_GRAIN_STRENGTH 24  // m_InfraredVisionGrainStrength (PC's 64)
#define PS2_SPEED_FX_ALPHA 48                  // m_SpeedFXAlpha (PC's 36): the GS's FIX 24 of 128
#define PS2_WATER_X_OFFSET 6.0f                // m_xoffset (PC's 4, ramped up from 0): pixels of 640
// the PS2's grain texture, 64x64 (its GRAIN_RASTER_SIZE; PC's is 256), tiled 5 times across and 7 down: a texel is
// 2x1 of its pixels (0x0051A9xx's sprite: UVs to width/2 and 448)
#define PS2_GRAIN_RASTER_SIZE 64
#define PS2_GRAIN_REPEATS_X (PS2_SCREEN_WIDTH / 2.0f / PS2_GRAIN_RASTER_SIZE)
#define PS2_GRAIN_REPEATS_Y (PS2_SCREEN_HEIGHT / PS2_GRAIN_RASTER_SIZE)
// the PS2 runs at 25 fps (PAL): its frames in one of CTimer's time steps (1/50 s), and its frame in milliseconds, for
// what it did once a frame (the rain's grain coming in, new noise, the speed blur's shake)
#define PS2_FRAMES_PER_TIME_STEP 0.5f
#define PS2_FRAME_MS 40

#ifndef PLATFORM_3DS
static RwRaster *ps2GrainRaster;    // PS2Grain's texture, made the first time
static RwRaster *ps2ScratchRaster;  // PS2Radiosity's, the front buffer's size, made when needed
#endif

static void PS2DestroyRasters()
{
#ifndef PLATFORM_3DS
    if (ps2GrainRaster)
        RwRasterDestroy(ps2GrainRaster);
    if (ps2ScratchRaster)
        RwRasterDestroy(ps2ScratchRaster);
    ps2GrainRaster = NULL;
    ps2ScratchRaster = NULL;
#endif
}

struct fxSpeedSettings
{
    float fSpeedThreshHold;
    int nLoops;
    int nShift;
    int nShake;
};

#define NUM_FX_SPEED_VARS 7  // real name unknown: FX_SPEED_VARS' speed bands
fxSpeedSettings FX_SPEED_VARS[NUM_FX_SPEED_VARS] = {
    {0.6f, 1, 4, 0},  {0.7f, 2, 4, 0},  {0.8f, 3, 4, 0}, {0.9f, 3, 4, 0},
    {0.93f, 4, 4, 1}, {0.96f, 4, 4, 2}, {1.0f, 5, 4, 3},
};

bool TEST_SPEEDFX_OLD_VALUES = true;

// Android's is m_DarknessFilterAlphaDefault, worked out at startup; the original's .data has 170 here, last
Int32 CPostEffects::m_DarknessFilterAlpha = 170;

static Int32 hpX[NUM_HEAT_HAZE_PARTICLES];
static Int32 hpY[NUM_HEAT_HAZE_PARTICLES];
static Int32 hpS[NUM_HEAT_HAZE_PARTICLES];
// each heat haze particle's rise left over from the frames before, under a pixel (HeatHazeFX, #4956)
static float hpYFraction[NUM_HEAT_HAZE_PARTICLES];

static float fDayNightBalanceParamOld;

// with an initialiser, after pRasterFrontBuffer (see the file's .bss above): the original has gfFogAngle first
static float gfFogAngle = 0.0f;
// real name unknown: an unread dword between the two (c402e0); only an external definition keeps it in the object
int32 postEffectsUnreferencedWord = 0;
static float gfFogRadius = 0.0f;

// Maths.h's DEGTORAD: libGTASA's row 5839:28 puts the multiply and the divide in one column (and 5854:28 the divide of
// Fog's negated angle) (was written out, `(...) * 3.1415927f / 180.0f`)

// The float literals left bare in this file are tuning (forces, speeds, distances, times, scales) and arithmetic, most
// used once with no meaning beyond it. Android's PostEffects.cpp has 64 of their 64 values as literals too, and no name
// is known for them, so they stay numbers (#4452).
// Its ints are Android's literals too: the members' starting strengths, alphas, hours and offsets (named where they're
// defined), colour channels with full alpha and the colour lifts clamped to 255 (night and infrared vision's 64 grey,
// the water's 184, the night vision's 8 a pass), the heat haze types' settings, the grain's reseed every 100 pixels,
// the infrared's 4 passes, a 16-bit camera raster having no stencil, and the temp buffers' 6 indices and 4 vertices a
// quad

// inlined into SetupBackBufferVertex, its one caller; its own copy (700c90) sits among the file's inline copies, so the
// original probably defined it in the class
RwRaster *CPostEffects::RasterCreatePostEffects(RwRect rect)
{
    return RwRasterCreate(rect.w, rect.h, RwRasterGetDepth(RwCameraGetRaster(Scene.camera)), rwRASTERTYPECAMERATEXTURE);
}

// PC's front buffer is the camera raster's size rounded up to the next power of two, where Android's is 64x64. The
// quotients divide by rect.w and rect.h, not by w and h: cl converts each once and divides by its stack copy, as the
// original does, where dividing by the float locals makes it take one reciprocal of each and multiply
void CPostEffects::SetupBackBufferVertex()
{
    RwRect rect;
    RwInt32 logWidth, logHeight;

    rect.w = RwRasterGetWidth(RwCameraGetRaster(Scene.camera));
    rect.h = RwRasterGetHeight(RwCameraGetRaster(Scene.camera));
    logWidth = (RwUInt32)(log((float)rect.w) / log(2.0f));
    rect.w = (RwUInt32)pow(2.0f, (float)(logWidth + 1));
    logHeight = (RwUInt32)(log((float)rect.h) / log(2.0f));
    rect.h = (RwUInt32)pow(2.0f, (float)(logHeight + 1));

    if (pRasterFrontBuffer &&
        (rect.w != RwRasterGetWidth(pRasterFrontBuffer) || rect.h != RwRasterGetHeight(pRasterFrontBuffer)))
    {
        RwRasterDestroy(pRasterFrontBuffer);
        pRasterFrontBuffer = NULL;
    }

    if (!pRasterFrontBuffer)
    {
        rect.x = 0;
        rect.y = 0;
        pRasterFrontBuffer = RasterCreatePostEffects(rect);
        if (!pRasterFrontBuffer)
        {
            printf("Error subrastering\n");
            RwRasterDestroy(pRasterFrontBuffer);
            pRasterFrontBuffer = NULL;
        }
    }

    RwReal w = rect.w;
    RwReal h = rect.h;
    RwReal u, v, U, V;
#ifdef PLATFORM_3DS
    // Omit the 0.5-texel D3D9 UV offset because PICA200 centers pixels at +0.5.
    V = 1.0f;
    v = 0.0f;
    U = 1.0f;
    u = 0.0f;
#else
    V = (0.5f + h) / rect.h;
    v = 0.5f / rect.h;
    U = (w + 0.5f) / rect.w;
    u = 0.5f / rect.w;
#endif
    RwReal zero = 0.0f;

    RwIm2DVertexSetScreenX(&pe_vertex[0], zero);
    RwIm2DVertexSetScreenY(&pe_vertex[0], zero);
    RwIm2DVertexSetScreenZ(&pe_vertex[0], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&pe_vertex[0], 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetU(&pe_vertex[0], u, 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetV(&pe_vertex[0], v, 1.0f / RwCameraGetNearClipPlane(Scene.camera));

    RwIm2DVertexSetScreenX(&pe_vertex[1], zero);
    RwIm2DVertexSetScreenY(&pe_vertex[1], h);
    RwIm2DVertexSetScreenZ(&pe_vertex[1], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&pe_vertex[1], 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetU(&pe_vertex[1], u, 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetV(&pe_vertex[1], V, 1.0f / RwCameraGetNearClipPlane(Scene.camera));

    RwIm2DVertexSetScreenX(&pe_vertex[2], w);
    RwIm2DVertexSetScreenY(&pe_vertex[2], h);
    RwIm2DVertexSetScreenZ(&pe_vertex[2], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&pe_vertex[2], 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetU(&pe_vertex[2], U, 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetV(&pe_vertex[2], V, 1.0f / RwCameraGetNearClipPlane(Scene.camera));

    RwIm2DVertexSetScreenX(&pe_vertex[3], w);
    RwIm2DVertexSetScreenY(&pe_vertex[3], zero);
    RwIm2DVertexSetScreenZ(&pe_vertex[3], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&pe_vertex[3], 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetU(&pe_vertex[3], U, 1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetV(&pe_vertex[3], v, 1.0f / RwCameraGetNearClipPlane(Scene.camera));

    if (pRasterFrontBuffer)
    {
        ImmediateModeFilterStuffInitialize();
        HeatHazeFXInit();
    }
}

void CPostEffects::Initialise()
{
    SetupBackBufferVertex();
    // 32 bits a pixel: each of the 4 bytes gets its own random value
    m_pGrainRaster = RwRasterCreate(GRAIN_RASTER_SIZE, GRAIN_RASTER_SIZE, GRAIN_RASTER_DEPTH,
                                    rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
    if (m_pGrainRaster)
    {
        RwUInt8 *pPixels = RwRasterLock(m_pGrainRaster, 0, rwRASTERLOCKWRITE);
        for (Int32 i = 0; i < GRAIN_RASTER_SIZE * GRAIN_RASTER_SIZE * GRAIN_PIXEL_BYTES; i += GRAIN_PIXEL_BYTES)
            pPixels[i] = pPixels[i + 1] = pPixels[i + 2] = pPixels[i + 3] = rand();
        RwRasterUnlock(m_pGrainRaster);
    }
}

void CPostEffects::Update()
{
    m_bRainEnable = CWeather::Rain > 0.0f;
    if (!pRasterFrontBuffer)
        SetupBackBufferVertex();
}

void CPostEffects::DoScreenModeDependentInitializations()
{
    ImmediateModeFilterStuffInitialize();
    HeatHazeFXInit();
}

// ms_imf.quad's corners are its subscripts (a strip of 4 vertices); the colours are full or grey channels
void CPostEffects::ImmediateModeFilterStuffInitialize()
{
    RwUInt8 r, g, b, a;

    ms_imf.screenZ = RwIm2DGetNearScreenZ();
    ms_imf.recipCameraZ = 1.0f / RwCameraGetNearClipPlane(Scene.camera);
    ms_imf.uMinTri = 0.0f;
    ms_imf.uMaxTri = 2.0f;
    ms_imf.vMinTri = 0.0f;
    ms_imf.vMaxTri = 2.0f;
    ms_imf.pRasterDrawBuffer = pRasterFrontBuffer;
    ms_imf.sizeDrawBufferX = RwRasterGetWidth(ms_imf.pRasterDrawBuffer);
    ms_imf.sizeDrawBufferY = RwRasterGetHeight(ms_imf.pRasterDrawBuffer);

    RwReal fScreenSizeX = (RwReal)ms_imf.sizeDrawBufferX;
    RwReal fScreenSizeY = (RwReal)ms_imf.sizeDrawBufferY;
    Int32 iScreenSizeX;
    Int32 iScreenSizeY;

    RwIm2DVertexSetScreenX(&ms_imf.triangle[0], 0.0f);
    RwIm2DVertexSetScreenY(&ms_imf.triangle[0], 0.0f);
    RwIm2DVertexSetScreenZ(&ms_imf.triangle[0], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.triangle[0], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.triangle[0], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.triangle[0], ms_imf.recipCameraZ);

    RwIm2DVertexSetScreenX(&ms_imf.triangle[1], 2.0f * fScreenSizeX);
    RwIm2DVertexSetScreenY(&ms_imf.triangle[1], 0.0f);
    RwIm2DVertexSetScreenZ(&ms_imf.triangle[1], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.triangle[1], 2.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.triangle[1], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.triangle[1], ms_imf.recipCameraZ);

    RwIm2DVertexSetScreenX(&ms_imf.triangle[2], 0.0f);
    RwIm2DVertexSetScreenY(&ms_imf.triangle[2], 2.0f * fScreenSizeY);
    RwIm2DVertexSetScreenZ(&ms_imf.triangle[2], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.triangle[2], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.triangle[2], 2.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.triangle[2], ms_imf.recipCameraZ);

    r = 0;
    g = 200;
    b = 0;
    a = 255;

    RwIm2DVertexSetScreenX(&ms_imf.quad[0], 0.0f);
    RwIm2DVertexSetScreenY(&ms_imf.quad[0], 0.0f);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[0], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.quad[0], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[0], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.quad[0], ms_imf.recipCameraZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[0], r, g, b, a);

    RwIm2DVertexSetScreenX(&ms_imf.quad[1], 0.0f);
    RwIm2DVertexSetScreenY(&ms_imf.quad[1], 0.0f);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[1], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.quad[1], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[1], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.quad[1], ms_imf.recipCameraZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[1], r, g, b, a);

    RwIm2DVertexSetScreenX(&ms_imf.quad[2], 0.0f);
    RwIm2DVertexSetScreenY(&ms_imf.quad[2], 0.0f);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[2], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.quad[2], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[2], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.quad[2], ms_imf.recipCameraZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[2], r, g, b, a);

    RwIm2DVertexSetScreenX(&ms_imf.quad[3], 0.0f);
    RwIm2DVertexSetScreenY(&ms_imf.quad[3], 0.0f);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[3], ms_imf.screenZ);
    RwIm2DVertexSetU(&ms_imf.quad[3], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[3], 0.0f, ms_imf.recipCameraZ);
    RwIm2DVertexSetRecipCameraZ(&ms_imf.quad[3], ms_imf.recipCameraZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[3], r, g, b, a);

    DrawQuadSetDefaultUVs();

    RwRaster *pRaster = RwCameraGetRaster(Scene.camera);
    iScreenSizeX = RwRasterGetWidth(pRaster);
    iScreenSizeY = RwRasterGetHeight(pRaster);
    RwInt32 logWidth, logHeight;
    RwInt32 w;
    RwInt32 h;
    logWidth = (RwUInt32)(log((float)iScreenSizeX) / log(2.0f));
    logHeight = (RwUInt32)(log((float)iScreenSizeY) / log(2.0f));
    w = (RwUInt32)pow(2.0f, (float)(logWidth + 1));
    h = (RwUInt32)pow(2.0f, (float)(logHeight + 1));

    ms_imf.fFrontBufferU1 = 0.0f;
    ms_imf.fFrontBufferV1 = 0.0f;
    ms_imf.fFrontBufferU2 = (float)RsGlobal.screenWidth / (float)w;
    ms_imf.fFrontBufferV2 = (float)RsGlobal.screenHeight / (float)h;
}

void CPostEffects::ImmediateModeRenderStatesStore()
{
    RwRenderStateGet(rwRENDERSTATESRCBLEND, &ms_imf.blendSrc);
    RwRenderStateGet(rwRENDERSTATEDESTBLEND, &ms_imf.blendDst);
    RwRenderStateGet(rwRENDERSTATEFOGENABLE, &ms_imf.bFog);
    RwRenderStateGet(rwRENDERSTATECULLMODE, &ms_imf.cullMode);
    RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &ms_imf.bZTest);
    RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &ms_imf.bZWrite);
    RwRenderStateGet(rwRENDERSTATESHADEMODE, &ms_imf.shadeMode);
    RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &ms_imf.bVertexAlpha);
    RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &ms_imf.textureAddress);
    RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &ms_imf.textureFilter);
}

void CPostEffects::ImmediateModeRenderStatesSet()
{
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEGOURAUD);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSCLAMP);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERNEAREST);
}

void CPostEffects::ImmediateModeRenderStatesReStore()
{
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)ms_imf.blendSrc);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)ms_imf.blendDst);
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)ms_imf.bFog);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)ms_imf.cullMode);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)ms_imf.bZTest);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)ms_imf.bZWrite);
    RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)ms_imf.shadeMode);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)ms_imf.bVertexAlpha);
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)ms_imf.textureAddress);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)ms_imf.textureFilter);
}

void CPostEffects::DrawQuad(RwReal xPos, RwReal yPos, RwReal xSize, RwReal ySize, RwUInt8 r, RwUInt8 g, RwUInt8 b,
                            RwUInt8 a, RwRaster *pRaster)
{
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRaster);

    RwIm2DVertexSetScreenX(&ms_imf.quad[0], xPos);
    RwIm2DVertexSetScreenY(&ms_imf.quad[0], yPos);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[0], ms_imf.screenZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[0], r, g, b, a);

    RwIm2DVertexSetScreenX(&ms_imf.quad[1], xPos + xSize);
    RwIm2DVertexSetScreenY(&ms_imf.quad[1], yPos);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[1], ms_imf.screenZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[1], r, g, b, a);

    RwIm2DVertexSetScreenX(&ms_imf.quad[2], xPos);
    RwIm2DVertexSetScreenY(&ms_imf.quad[2], yPos + ySize);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[2], ms_imf.screenZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[2], r, g, b, a);

    RwIm2DVertexSetScreenX(&ms_imf.quad[3], xPos + xSize);
    RwIm2DVertexSetScreenY(&ms_imf.quad[3], yPos + ySize);
    RwIm2DVertexSetScreenZ(&ms_imf.quad[3], ms_imf.screenZ);
    RwIm2DVertexSetIntRGBA(&ms_imf.quad[3], r, g, b, a);

    RwIm2DRenderPrimitive_BUGFIX(rwPRIMTYPETRISTRIP, ms_imf.quad, PE_QUAD_NUM_VERTICES);
}

void CPostEffects::DrawQuadSetUVs(RwReal u1, RwReal v1, RwReal u2, RwReal v2, RwReal u3, RwReal v3, RwReal u4,
                                  RwReal v4)
{
    RwIm2DVertexSetU(&ms_imf.quad[0], u1, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[0], v1, ms_imf.recipCameraZ);
    RwIm2DVertexSetU(&ms_imf.quad[1], u2, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[1], v2, ms_imf.recipCameraZ);
    RwIm2DVertexSetU(&ms_imf.quad[2], u4, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[2], v4, ms_imf.recipCameraZ);
    RwIm2DVertexSetU(&ms_imf.quad[3], u3, ms_imf.recipCameraZ);
    RwIm2DVertexSetV(&ms_imf.quad[3], v3, ms_imf.recipCameraZ);
}

void CPostEffects::DrawQuadSetPixelUVs(RwReal u1, RwReal v1, RwReal u2, RwReal v2, RwReal u3, RwReal v3, RwReal u4,
                                       RwReal v4)
{
    RwReal oosx = 1.0f / ms_imf.sizeDrawBufferX;
    RwReal oosy = 1.0f / ms_imf.sizeDrawBufferY;
    DrawQuadSetUVs(u1 * oosx, v1 * oosy, u2 * oosx, v2 * oosy, u3 * oosx, v3 * oosy, u4 * oosx, v4 * oosy);
}

void CPostEffects::DrawQuadSetDefaultUVs()
{
    DrawQuadSetUVs(0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
}

void CPostEffects::Close()
{
    PS2DestroyRasters();  // #5791's
    RwRasterDestroy(m_pGrainRaster);
    if (pRasterFrontBuffer)
    {
        RwRasterDestroy(pRasterFrontBuffer);
        pRasterFrontBuffer = NULL;
    }
}

void CPostEffects::ScriptResetForEffects()
{
    m_bNightVision = false;
    m_bInfraredVision = false;
    m_bHeatHazeFX = false;
    m_bDarknessFilter = false;
    m_bCCTV = false;
    CWaterLevel::ScriptWaterFogToggle(true);
}

void CPostEffects::ScriptNightVisionSwitch(bool n)
{
    if (n != false)
    {
        m_bNightVision = true;
        m_bInfraredVision = false;
    }
    else
        m_bNightVision = false;
}

void CPostEffects::ScriptInfraredVisionSwitch(bool n)
{
    if (n != false)
    {
        m_bInfraredVision = true;
        m_bNightVision = false;
    }
    else
        m_bInfraredVision = false;
}

void CPostEffects::ScriptHeatHazeFXSwitch(bool n)
{
    m_bHeatHazeFX = n;
}

void CPostEffects::ScriptDarknessFilterSwitch(bool n, Int32 alpha)
{
    m_bDarknessFilter = n;
    if (alpha == -1)
        m_DarknessFilterAlpha = m_DarknessFilterAlphaDefault;
    else
    {
        if (alpha < 0)
            alpha = 0;
        else if (alpha > 255)
            alpha = 255;
        m_DarknessFilterAlpha = alpha;
    }
}

void CPostEffects::ScriptCCTVSwitch(bool n)
{
    m_bCCTV = n;
}

void CPostEffects::Render()
{
    if (m_bDisableAllPostEffect)
        return;

    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSCLAMP);
    static float extraMultiplierLocal = SCREEN_EXTRA_MULT_BASE_CAP;
    static Int32 currentStrength;
    static float gfWaterGreen;

#ifdef PLATFORM_3DS
    // Route stereo front-buffer effects per eye to avoid cross-eye ghosting.
    bool stereoActive = PortRenderStereoActive();
    bool bloomActive = (m_bRadiosity || (PortVfxGetBloom() && !m_bNightVision && !m_bInfraredVision)) &&
                       !m_bDarknessFilter;
    bool waterActive = m_waterEnable || CWeather::UnderWaterness >= GetWaterFXStartUnderWaterness();
    bool needPerEyeFrontBuffer = (m_bDarknessFilter && !m_bNightVision && !m_bInfraredVision) || waterActive;
    if (!needPerEyeFrontBuffer && (m_bNightVision || m_bInfraredVision) &&
        !CCutsceneMgr::IsCutsceneRunning() && !CCutsceneMgr::IsCutsceneProcessing())
        needPerEyeFrontBuffer = true;
    // Skip heat haze underwater because opaque ripple strips overwrite the whole screen.
    bool heatHazeActive =
        !waterActive && PortVfxGetHeatHaze() && (m_bHeatHazeFX || CWeather::HeatHaze > 0.0f || g_fxMan.m_foundHeatHazeInfo);
    bool speedFxActive = false;
    if (stereoActive && m_bSpeedFX && m_bSpeedFXUserFlag && m_bSpeedFXUserFlagCurrentFrame)
    {
        if (m_bSpeedFXTestMode || m_fSpeedFXManualSpeedCurrentFrame >= FX_SPEED_VARS[0].fSpeedThreshHold)
        {
            speedFxActive = true;
        }
        else if (!CCutsceneMgr::IsCutsceneRunning())
        {
            CVehicle *pSpeedVeh = FindPlayerVehicle();
            if (pSpeedVeh)
            {
                Int32 vType = pSpeedVeh->GetVehicleType();
                if (vType != VEHICLE_TYPE_PLANE && vType != VEHICLE_TYPE_HELI && vType != VEHICLE_TYPE_BOAT &&
                    vType != VEHICLE_TYPE_TRAIN)
                {
                    if (FindPlayerSpeed().Magnitude() >= FX_SPEED_VARS[0].fSpeedThreshHold)
                        speedFxActive = true;
                    else if (vType == VEHICLE_TYPE_CAR)
                    {
                        CAutomobile *pCar = (CAutomobile *)pSpeedVeh;
                        if ((pSpeedVeh->hFlagsLocal & HF_NOS_INSTALLED) && pCar->m_fTyreTemp < 0.0f &&
                            DotProduct(pCar->m_vecMoveSpeed, pCar->GetMatrix().GetForward()) > 0.2f)
                            speedFxActive = true;
                    }
                }
            }
        }
    }
    bool cctvTinted = m_bCCTV && (m_CCTVcol.red | m_CCTVcol.green | m_CCTVcol.blue) != 0;
    bool perEyePost =
        stereoActive && (needPerEyeFrontBuffer || heatHazeActive || speedFxActive || cctvTinted);
    int eyeCount = perEyePost ? 2 : 1;
    // Track shared stencil writes across legacy stencil shadows and per-eye heat-haze passes.
    s_stencilDirtyThisFrame = !stereoActive && PortVfxUseLegacyStencilShadows();

    unsigned int savedRandSeed = 0;
    float savedExtraMultiplierLocal = extraMultiplierLocal;
    Int32 savedCurrentStrength = currentStrength;
    float savedWaterGreen = gfWaterGreen;
    float savedNightVisionCount = m_fNightVisionSwitchOnFXCount;
    float savedSpeedManual = m_fSpeedFXManualSpeedCurrentFrame;
    bool savedSpeedUserFlag = m_bSpeedFXUserFlagCurrentFrame;
    float savedFogAngle = gfFogAngle;
    float savedFogRadius = gfFogRadius;
    Int32 savedHeatHazeTypeLast = m_HeatHazeFXTypeLast;
    Int32 savedHeatHazeIntensity = m_HeatHazeFXIntensity;
    Int32 savedHeatHazeRandomShift = m_HeatHazeFXRandomShift;
    Int32 savedHeatHazeSpeedMin = m_HeatHazeFXSpeedMin;
    Int32 savedHeatHazeSpeedMax = m_HeatHazeFXSpeedMax;
    Int32 savedHeatHazeScanX = m_HeatHazeFXScanSizeX;
    Int32 savedHeatHazeScanY = m_HeatHazeFXScanSizeY;
    Int32 savedHeatHazeRenderX = m_HeatHazeFXRenderSizeX;
    Int32 savedHeatHazeRenderY = m_HeatHazeFXRenderSizeY;
    bool savedHeatHazeMaskTest = m_bHeatHazeMaskModeTest;
    bool8 savedFoundHeatHazeInfo = g_fxMan.m_foundHeatHazeInfo;
    Int32 savedHpX[NUM_HEAT_HAZE_PARTICLES];
    Int32 savedHpY[NUM_HEAT_HAZE_PARTICLES];
    Int32 savedHpS[NUM_HEAT_HAZE_PARTICLES];
    float savedHpYFraction[NUM_HEAT_HAZE_PARTICLES];
    if (perEyePost)
    {
        savedRandSeed = gtasa_rand_seed();
        memcpy(savedHpX, hpX, sizeof(hpX));
        memcpy(savedHpY, hpY, sizeof(hpY));
        memcpy(savedHpS, hpS, sizeof(hpS));
        memcpy(savedHpYFraction, hpYFraction, sizeof(hpYFraction));
    }

    for (int eye = 0; eye < eyeCount; eye++)
    {
        if (perEyePost)
        {
            if (eye == 1)
            {
                CGeneral::SetRandomSeed(savedRandSeed);
                extraMultiplierLocal = savedExtraMultiplierLocal;
                currentStrength = savedCurrentStrength;
                gfWaterGreen = savedWaterGreen;
                m_fNightVisionSwitchOnFXCount = savedNightVisionCount;
                m_fSpeedFXManualSpeedCurrentFrame = savedSpeedManual;
                m_bSpeedFXUserFlagCurrentFrame = savedSpeedUserFlag;
                gfFogAngle = savedFogAngle;
                gfFogRadius = savedFogRadius;
                m_HeatHazeFXTypeLast = savedHeatHazeTypeLast;
                m_HeatHazeFXIntensity = savedHeatHazeIntensity;
                m_HeatHazeFXRandomShift = savedHeatHazeRandomShift;
                m_HeatHazeFXSpeedMin = savedHeatHazeSpeedMin;
                m_HeatHazeFXSpeedMax = savedHeatHazeSpeedMax;
                m_HeatHazeFXScanSizeX = savedHeatHazeScanX;
                m_HeatHazeFXScanSizeY = savedHeatHazeScanY;
                m_HeatHazeFXRenderSizeX = savedHeatHazeRenderX;
                m_HeatHazeFXRenderSizeY = savedHeatHazeRenderY;
                m_bHeatHazeMaskModeTest = savedHeatHazeMaskTest;
                g_fxMan.m_foundHeatHazeInfo = savedFoundHeatHazeInfo;
                memcpy(hpX, savedHpX, sizeof(hpX));
                memcpy(hpY, savedHpY, sizeof(hpY));
                memcpy(hpS, savedHpS, sizeof(hpS));
                memcpy(hpYFraction, savedHpYFraction, sizeof(hpYFraction));
            }
            if (!PortRenderPostBeginEye(eye))
            {
                if (eye == 0)
                {
                    perEyePost = false;
                    eyeCount = 1;
                }
                else
                    break;
            }
        }
        bool grainUpdate = (eye == 0);
        s_frontBufferCopiedThisFrame = false;
        RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSCLAMP);
#else
    RwCameraEndUpdate(Scene.camera);
    RwRasterPushContext(pRasterFrontBuffer);
    RwRasterRenderFast(RwCameraGetRaster(Scene.camera), 0, 0);
    RwRasterPopContext();
    RsCameraBeginUpdate(Scene.camera);
    bool grainUpdate = true;
#endif

    float extraMultiplier = 1.0f;
    float multiplier;
    // PS2 Visuals (#5791): the PS2's effects, below and in the PS2 functions after UnderWaterRipple, with the PS2's
    // stream.ini's pe_ lines (PS2_STREAM_INI_*) for PC's
#ifdef PLATFORM_3DS
    const bool8 bPS2 = false;
#else
    const bool8 bPS2 = GetPS2Visuals();
#endif
    const float lightChangeRate = bPS2 ? PS2_STREAM_INI_LIGHT_CHANGE_RATE : SCREEN_EXTRA_MULT_CHANGE_RATE;
    const float lightingBaseCap = bPS2 ? PS2_STREAM_INI_LIGHTING_BASE_CAP : SCREEN_EXTRA_MULT_BASE_CAP;
    const float lightingBaseMult = bPS2 ? PS2_STREAM_INI_LIGHTING_BASE_MULT : SCREEN_EXTRA_MULT_BASE_MULT;

    if (m_bFog)
    {
        Fog();
#ifdef PLATFORM_3DS
        s_frontBufferCopiedThisFrame = false;
#else
        if (bPS2)
            PS2CopyFrame(pRasterFrontBuffer);  // the PS2's fog comes before the colour filter, which sees it
#endif
    }

    // RV: libGTASA declares col and col2 as CRGBAs (DWARF lines 2632 and 2636; Android's CRGBA col(...) and col2(...)
    // from the PostFx colours); declared so, each calls PC's out-of-line CRGBA::CRGBA(r, g, b, a) (7170c0), and PC's
    // function makes no such call, so PC's source didn't have them
    RwRGBA col;
    RwRGBA col2;
    col.red = CTimeCycle::GetPostFx1Red();
    col.green = CTimeCycle::GetPostFx1Green();
    col.blue = CTimeCycle::GetPostFx1Blue();
    col.alpha = CTimeCycle::GetPostFx1Alpha();
    col2.red = CTimeCycle::GetPostFx2Red();
    col2.green = CTimeCycle::GetPostFx2Green();
    col2.blue = CTimeCycle::GetPostFx2Blue();
    col2.alpha = CTimeCycle::GetPostFx2Alpha();
    // RV: libGTASA declares unused CRGBA fogcol (DWARF line 2640); declared, it calls PC's out-of-line
    // CRGBA::CRGBA(r, g, b, a) (7170c0), and PC's code here makes no such call, so PC's source didn't have it

    if (m_bNightVision)
    {
        col.red = 64;
        col.green = 64;
        col.blue = 64;
        col2.red = 64;
        col2.green = 64;
        col2.blue = 64;
    }
    if (m_bInfraredVision)
    {
        col.red = 64;
        col.green = 64;
        col.blue = 64;
        col2.red = 64;
        col2.green = 64;
        col2.blue = 64;
    }

    col.red *= gfLaRiotsLightMult;
    col.green *= gfLaRiotsLightMult;
    col.blue *= gfLaRiotsLightMult;

#ifdef PLATFORM_3DS
    // The PS2 formula scales the whole frame by these colours, not only what PC adds to it:
    // - PC's brightening of a dark place would make that frame up to twice as bright
    const RwRGBA ps2Col = col;
    const RwRGBA ps2Col2 = col2;
#endif

    if (FindPlayerPed())
    {
        float extraMultiplierChangeRate = lightChangeRate * CTimer::GetTimeStep();
        if (CMaths::Abs(FindPlayerPed()->GetLightingFromCol(false) - extraMultiplierLocal) <
            extraMultiplierChangeRate)
            extraMultiplierLocal = FindPlayerPed()->GetLightingFromCol(false);
        else if (FindPlayerPed()->GetLightingFromCol(false) > extraMultiplierLocal)
            extraMultiplierLocal += extraMultiplierChangeRate;
        else
            extraMultiplierLocal -= extraMultiplierChangeRate;

        if (extraMultiplierLocal > lightingBaseCap)
            extraMultiplierLocal = lightingBaseCap;
        extraMultiplier = lightingBaseMult * (1.0f - extraMultiplierLocal / lightingBaseCap) + 1.0f;
    }

    multiplier = m_colour1Multiplier * extraMultiplier;
    col.red = MAX(MIN(multiplier * col.red, 255.0f), 0.0f);
    col.green = MAX(MIN(multiplier * col.green, 255.0f), 0.0f);
    col.blue = MAX(MIN(multiplier * col.blue, 255.0f), 0.0f);
    multiplier = m_colour2Multiplier * extraMultiplier;
    col2.red = MAX(MIN(multiplier * col2.red, 255.0f), 0.0f);
    col2.green = MAX(MIN(multiplier * col2.green, 255.0f), 0.0f);
    col2.blue = MAX(MIN(multiplier * col2.blue, 255.0f), 0.0f);

    col.red = MAX(MIN(col.red, 255.0f), 0.0f);
    col.green = MAX(MIN(col.green, 255.0f), 0.0f);
    col.blue = MAX(MIN(col.blue, 255.0f), 0.0f);
    col2.red = MAX(MIN(col2.red, 255.0f), 0.0f);
    col2.green = MAX(MIN(col2.green, 255.0f), 0.0f);
    col2.blue = MAX(MIN(col2.blue, 255.0f), 0.0f);

#ifdef PLATFORM_3DS
    if (m_bColorEnable)
    {
        if (PortVfxGetPs2Lighting())
            ColourFilterPS2(ps2Col, ps2Col2);
        else
            ColourFilter(col, col2);
        s_frontBufferCopiedThisFrame = false;
    }
#else
    // the PS2's colour filter runs on every frame (#5791): PC's could be turned off (m_bColorEnable, which nothing
    // clears)
    if (m_bColorEnable || bPS2)
    {
        ColourFilter(col, col2);
    }
#endif

    if (m_bDarknessFilter && !m_bNightVision && !m_bInfraredVision)
    {
#ifdef PLATFORM_3DS
        if (eye == 0)
            CaptureFrontBuffer(pRasterFrontBuffer);
#endif
        DarknessFilter(m_DarknessFilterAlpha);
        Radiosity(m_DarknessFilterRadiosityIntensityLimit, 0, 2, 255);
#ifdef PLATFORM_3DS
        s_frontBufferCopiedThisFrame = false;
#endif
    }

    if (m_bSpeedFXTestMode)
        SpeedFXManualSpeedForThisFrame(1.0f);

    if (m_bSpeedFX && m_bSpeedFXUserFlag && m_bSpeedFXUserFlagCurrentFrame)
    {
        CVehicle *pVehicle = FindPlayerVehicle();
        bool bUseSpeedFX = true;

        if (m_fSpeedFXManualSpeedCurrentFrame == 0.0f)
        {
            if (pVehicle)
            {
                Int32 vehicleType = pVehicle->GetVehicleType();
                if (vehicleType == VEHICLE_TYPE_PLANE || vehicleType == VEHICLE_TYPE_HELI ||
                    vehicleType == VEHICLE_TYPE_BOAT || vehicleType == VEHICLE_TYPE_TRAIN)
                    bUseSpeedFX = false;
                else if (vehicleType == VEHICLE_TYPE_CAR)
                {
                    CAutomobile *pCar = (CAutomobile *)pVehicle;
                    if ((pVehicle->hFlagsLocal & HF_NOS_INSTALLED) && pCar->m_fTyreTemp < 0.0)
                    {
                        float fFwdSpeed = DotProduct(pCar->m_vecMoveSpeed, pCar->GetMatrix().GetForward());
                        if (fFwdSpeed > 0.2f)
                        {
                            fFwdSpeed = fFwdSpeed * (pCar->GetGasPedal() + 1.0f) * 2.0f;
                            if (fFwdSpeed > 1.0f)
                                fFwdSpeed = 1.0f;
                            SpeedFXManualSpeedForThisFrame(fFwdSpeed);
                            goto manualSpeed;
                        }
                    }
                }
            }
            else
                bUseSpeedFX = false;
            if (CCutsceneMgr::IsCutsceneRunning())
                bUseSpeedFX = false;
            if (bUseSpeedFX)
            {
                SpeedFX(FindPlayerSpeed().Magnitude());
#ifdef PLATFORM_3DS
                s_frontBufferCopiedThisFrame = false;
#endif
            }
        }
        else
        {
        manualSpeed:
            SpeedFX(m_fSpeedFXManualSpeedCurrentFrame);
#ifdef PLATFORM_3DS
            s_frontBufferCopiedThisFrame = false;
#endif
        }
    }

    m_fSpeedFXManualSpeedCurrentFrame = 0.0f;
    m_bSpeedFXUserFlagCurrentFrame = true;
    m_bInCutscene = false;
    if (CCutsceneMgr::IsCutsceneRunning() || CCutsceneMgr::IsCutsceneProcessing())
        m_bInCutscene = true;

    if (m_bNightVision)
    {
        if (!m_bInCutscene)
        {
            NightVision(m_NightVisionMainCol);
#ifdef PLATFORM_3DS
            Grain(m_NightVisionGrainStrength, grainUpdate);
            s_frontBufferCopiedThisFrame = false;
#else
            Grain(bPS2 ? PS2_NIGHT_VISION_GRAIN_STRENGTH : m_NightVisionGrainStrength, true);
#endif
        }
    }
    else
        m_fNightVisionSwitchOnFXCount = m_fNightVisionSwitchOnFXTime;

    if (m_bInfraredVision && !m_bInCutscene)
    {
        InfraredVision(m_InfraredVisionCol, m_InfraredVisionMainCol);
#ifdef PLATFORM_3DS
        Grain(m_InfraredVisionGrainStrength, grainUpdate);
        s_frontBufferCopiedThisFrame = false;
    }

    bool heatHazeDone = false;
    // Run heat haze before bloom on land so both passes share one copy.
    if (!waterActive && bloomActive && heatHazeActive)
    {
        if (m_bHeatHazeFX)
            HeatHazeFX(1.0f, false);
        else if (CWeather::HeatHaze > 0.0f)
            HeatHazeFX(CWeather::HeatHazeFXControl, false);
        else if (g_fxMan.m_foundHeatHazeInfo)
            HeatHazeFX(1.0f, true);
        heatHazeDone = true;
    }

    if (bloomActive)
#else
        Grain(bPS2 ? PS2_INFRARED_VISION_GRAIN_STRENGTH : m_InfraredVisionGrainStrength, true);
    }

    // the PS2's stream.ini turns it on (pe_bRadiosity 1), PC's doesn't
    if ((m_bRadiosity || bPS2) && !m_bDarknessFilter)
#endif
    {
#ifdef PLATFORM_3DS
        if (eye == 0)
            CaptureFrontBuffer(pRasterFrontBuffer);
#endif
        if (!m_bRadiosityBypassTimeCycleIntensityLimit)
            Radiosity(CTimeCycle::GetHighLightMinIntensity(), m_RadiosityFilterPasses, m_RadiosityRenderPasses,
                      m_RadiosityIntensity);
        else
            Radiosity(m_RadiosityIntensityLimit, m_RadiosityFilterPasses, m_RadiosityRenderPasses,
                      m_RadiosityIntensity);
#ifdef PLATFORM_3DS
        s_frontBufferCopiedThisFrame = false;
#endif
    }

    if (m_bRainEnable || currentStrength)
    {
        // a step a frame, as on PC, at the PS2's 25 a second with PS2 Visuals (#5791: its rain's grain came in and
        // went at its frame rate, 2.4 times slower than at 60 fps)
        static float ps2Steps;
        Int32 steps = 1;
        if (bPS2)
        {
            ps2Steps += CTimer::GetTimeStep() * PS2_FRAMES_PER_TIME_STEP;
            steps = (Int32)ps2Steps;
            ps2Steps -= steps;
        }
        for (; steps > 0; steps--)
        {
            if (currentStrength < CWeather::Rain * 128.0f)
                currentStrength++;
            if (currentStrength > CWeather::Rain * 128.0f)
                currentStrength--;
        }
        currentStrength = currentStrength < 0 ? 0 : currentStrength;
        if (!CCullZones::CamNoRain() && !CCullZones::PlayerNoRain() && CWeather::UnderWaterness <= 0.0f &&
            CGame::currArea == AREA_MAIN_MAP && TheCamera.GetPosition().z <= WEATHER_NO_RAIN_HEIGHT)
            Grain(currentStrength / 4, grainUpdate);
    }

    if (m_bGrainEnable)
        Grain(m_grainStrength, grainUpdate);

#ifdef PLATFORM_3DS
    if (!heatHazeDone && heatHazeActive)
#else
    if (m_bHeatHazeFX || CWeather::HeatHaze > 0.0f || g_fxMan.m_foundHeatHazeInfo ||
        CWeather::UnderWaterness >= GetWaterFXStartUnderWaterness())
#endif
    {
        if (m_bHeatHazeFX)
            HeatHazeFX(1.0f, false);
        else if (CWeather::UnderWaterness >= GetWaterFXStartUnderWaterness())
            HeatHazeFX(1.0f, false);
        else if (CWeather::HeatHaze > 0.0f)
            HeatHazeFX(CWeather::HeatHazeFXControl, false);
        else if (g_fxMan.m_foundHeatHazeInfo)
            HeatHazeFX(1.0f, true);
#ifdef PLATFORM_3DS
        if (!waterActive)
            s_frontBufferCopiedThisFrame = false;
#endif
    }

    float fWaterGreenMax = 24.0f;

    if (m_waterEnable || CWeather::UnderWaterness >= GetWaterFXStartUnderWaterness())
    {
        float fDarknessMult = 1.0f;

        if (m_bWaterDepthDarkness)
        {
            float fCurrentDepth = CWeather::WaterDepth;
            if (fCurrentDepth > m_fWaterFullDarknessDepth)
                fCurrentDepth = m_fWaterFullDarknessDepth;

            fDarknessMult = 1.0f - fCurrentDepth / m_fWaterFullDarknessDepth;
        }

        RwRGBA col;
        float fXoffsetFactor = 1.0f;
        Int32 r = m_waterCol.red;
        Int32 g = m_waterCol.green;
        Int32 b = m_waterCol.blue;

        Int32 plusR = 184;
        Int32 plusG = 184 + gfWaterGreen;
        Int32 plusB = 184;
        // the PS2's (#5791): no lift of 184 and no green, the water's grey (64) as a modulation of 128 (half), made
        // brighter by its strength (the GS blend Cs * (1 + 32/128), 0x0051B1xx's ALPHA_1), so the ripple darkens the
        // frame to 0.63 of itself at the surface; its x offset is 6 of 640 at once, not ramped up
        if (bPS2)
            plusR = plusG = plusB = 0;

        r += plusR;
        if (r > 255)
            r = 255;
        g += plusG;
        if (g > 255)
            g = 255;
        b += plusB;
        if (b > 255)
            b = 255;

        col.red = (float)r * fDarknessMult;
        col.green = (float)g * fDarknessMult;
        col.blue = (float)b * fDarknessMult;

        gfWaterGreen += CTimer::GetTimeStep();
        if (gfWaterGreen > fWaterGreenMax)
            gfWaterGreen = fWaterGreenMax;

        fXoffsetFactor = gfWaterGreen / fWaterGreenMax;
        float xoffset = m_xoffset * fXoffsetFactor * HUD_MULT_X;
        if (bPS2)
        {
            float scale = 2.0f * (1.0f + m_waterStrength / 256.0f);
            col.red = MIN(r * fDarknessMult * scale, 255.0f);
            col.green = MIN(g * fDarknessMult * scale, 255.0f);
            col.blue = MIN(b * fDarknessMult * scale, 255.0f);
            xoffset = PS2_WATER_X_OFFSET * SCREEN_WIDTH / PS2_SCREEN_WIDTH;
            PS2CopyFrame(pRasterFrontBuffer);  // the PS2's ripple reads the frame as the effects before left it
        }

        // Fix from SilentPatch (MIT, by Silent): the ripple has as many waves on the screen at every resolution.
        // UnderWaterRipple's sine runs over the screen's rows in pixels, so at a higher resolution the same frequency
        // made more, finer waves; the frequency is scaled down by the screen's height against 480
        UnderWaterRipple(col, xoffset,
                         m_yoffset * HUD_MULT_Y, m_waterStrength, m_waterSpeed,
                         m_waterFreq / (SCREEN_HEIGHT / DEFAULT_SCREEN_HEIGHT));
#ifdef PLATFORM_3DS
        s_frontBufferCopiedThisFrame = false;
#endif
    }
    else
        gfWaterGreen = 0.0f;

    if (m_bCCTV)
        CCTV();

#ifdef PLATFORM_3DS
    }
    if (perEyePost)
        PortRenderPostEnd();
#endif

    static bool8 m_SavePhotoInGallery;
    static bool8 done_wait_one_frame;
    if (CWeapon::ms_bTakePhoto && FrontEndMenuManager.m_bActivateSaveMenu)
    {
        CWeapon::ms_bTakePhoto = false;
        m_bSavePhotoFromScript = false;
    }
    if (done_wait_one_frame == false)
    {
        if (CWeapon::ms_bTakePhoto)
        {
            if (FrontEndMenuManager.m_PrefsSavePhotosToGallery)
                m_SavePhotoInGallery = true;
            done_wait_one_frame = true;
        }
    }
    else if (CWeapon::ms_bTakePhoto)
    {
        done_wait_one_frame = false;
        CTimer::Suspend();
        if (m_SavePhotoInGallery)
        {
            CVisibilityPlugins::RenderWeaponPedsForPC();
            CVisibilityPlugins::ResetWeaponPedsForPC();
            // (fix) no photo written when the user's folder isn't there: PC wrote it into the current folder's Gallery,
            // the game's (CFileMgr::SetDirMyDocuments)
            if (CFileMgr::SetDirMyDocuments())
            {
#ifdef PLATFORM_3DS
                // Resume from the last free photo index to avoid rescanning older shots.
                static uint32 s_nextPhotoIndex = 1;
                uint32 file_count = s_nextPhotoIndex;
                sprintf(gString, "Gallery\\gallery%u.jpg", file_count);
                struct stat st;
                while (PortStatPath(gString, &st))
                {
                    file_count++;
                    sprintf(gString, "Gallery\\gallery%u.jpg", file_count);
                }
                s_nextPhotoIndex = file_count;
#else
                uint32 file_count = 1;
                sprintf(gString, "Gallery\\gallery%d.jpg", file_count);
                // the file is opened in the `while` test, as libGTASA has it: fp's declaration line (DWARF 3106) has no
                // code, and both of the loop's fopen calls sit on the test's row (3107:18, the test at :5)
                FILE *fp;
                while ((fp = fopen(gString, "r")))
                {
                    file_count++;
                    sprintf(gString, "Gallery\\gallery%d.jpg", file_count);
                    fclose(fp);
                }
#endif
                JPegCompressScreenToFile(TheCamera, gString);
            }
            CFileMgr::SetDir("");
        }
        CTimer::Resume();
        if (!FrontEndMenuManager.m_bWantsToOpenMenu)
        {
            CSpecialFX::TriggerCameraFlash();
        }
        m_SavePhotoInGallery = false;
        CWeapon::ms_bTakePhoto = false;
        m_bSavePhotoFromScript = false;
    }
}

void CPostEffects::NightVision(RwRGBA colour)
{
#ifndef PLATFORM_3DS
    if (GetPS2Visuals())
    {
        PS2NightVision(colour);  // #5791
        return;
    }
#endif
    RwRaster *pDrawBuffer = ms_imf.pRasterDrawBuffer;

    if (m_fNightVisionSwitchOnFXCount > 0.0f)
    {
        m_fNightVisionSwitchOnFXCount -= CTimer::GetTimeStep();
        if (m_fNightVisionSwitchOnFXCount <= 0.0f)
            m_fNightVisionSwitchOnFXCount = 0.0f;

#ifdef PLATFORM_3DS
        Int32 fxLoop = m_fNightVisionSwitchOnFXCount;
        if (fxLoop > 0)
        {
            CaptureFrontBuffer(pRasterFrontBuffer);
            ImmediateModeRenderStatesStore();
            ImmediateModeRenderStatesSet();
            RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
            RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);

            Int32 total = fxLoop * 8;
            for (Int32 pass = 0; pass < 2 && total > 0; pass++)
            {
                RwUInt8 intensity = (RwUInt8)(total > 255 ? 255 : total);
                DrawQuad(0.0f, 0.0f, ms_imf.sizeDrawBufferX, ms_imf.sizeDrawBufferY, intensity, intensity, intensity,
                         255, pDrawBuffer);
                total -= intensity;
            }

            ImmediateModeRenderStatesReStore();
        }
#else
        ImmediateModeRenderStatesStore();
        ImmediateModeRenderStatesSet();
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);

        Int32 fxLoop = m_fNightVisionSwitchOnFXCount;
        for (Int32 i = 0; i < fxLoop; i++)
            DrawQuad(0.0f, 0.0f, ms_imf.sizeDrawBufferX, ms_imf.sizeDrawBufferY, 8, 8, 8, 255, pDrawBuffer);

        ImmediateModeRenderStatesReStore();
#endif
    }

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDZERO);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDSRCCOLOR);
    DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, 32, 255, 32, 255, NULL);
    ImmediateModeRenderStatesReStore();
}

void CPostEffects::NightVisionSetLights()
{
    if (m_bNightVision && !m_bInCutscene)
        SetLightsForNightVision();
}

void CPostEffects::InfraredVision(RwRGBA colour, RwRGBA colourMain)
{
#ifndef PLATFORM_3DS
    if (GetPS2Visuals())
    {
        PS2InfraredVision(colour, colourMain);  // #5791
        return;
    }
#endif
    RwRaster *pDrawBuffer = ms_imf.pRasterDrawBuffer;

#ifdef PLATFORM_3DS
    CaptureFrontBuffer(pRasterFrontBuffer);
#endif
    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();

    RwUInt8 r, g, b, a;
    RwReal shift = m_fInfraredVisionFilterRadius;

    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);

    r = colour.red;
    g = colour.green;
    b = colour.blue;
    a = 255;

    for (Int32 i = 0; i < 4; i++)
    {
        DrawQuadSetUVs(ms_imf.fFrontBufferU1, ms_imf.fFrontBufferV1, ms_imf.fFrontBufferU2, ms_imf.fFrontBufferV1,
                       ms_imf.fFrontBufferU2, ms_imf.fFrontBufferV2, ms_imf.fFrontBufferU1, ms_imf.fFrontBufferV2);
        float n = i + 1;
        float m = shift * 100.0f;
        DrawQuad(-m * n, -m * n, m * n * 2.0f + RsGlobal.screenWidth, m * n * 2.0f + RsGlobal.screenHeight, r, g, b, a,
                 ms_imf.pRasterDrawBuffer);
    }

    r = 255;
    g = 64;
    b = 255;

    DrawQuadSetDefaultUVs();
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDZERO);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDSRCCOLOR);
    DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, r, g, b, a, NULL);
    ImmediateModeRenderStatesReStore();

    SetFilterMainColour(pDrawBuffer, colourMain);
}

void CPostEffects::InfraredVisionSetLightsForHeatObjects()
{
    if (m_bInfraredVision && !m_bInCutscene)
        SetLightsForInfraredVisionHeatObjects();
}

void CPostEffects::InfraredVisionStoreAndSetLightsForHeatObjects(CPed *pPed)
{
    if (!m_bInfraredVision || m_bInCutscene)
        return;

    RwRGBAReal fOriginalColor = m_fInfraredVisionHeatObjectCol;

    if (pPed->GetPedState() == PED_DEAD)
    {
        Int32 deathTime = CTimer::GetTimeInMilliseconds() - pPed->m_nTimeOfDeath;
        if (deathTime < 0)
            deathTime = -deathTime;
        float fColorChanger = deathTime / INFRARED_DEATH_FADE_TIME;
        m_fInfraredVisionHeatObjectCol.red -= fColorChanger;
        if (m_fInfraredVisionHeatObjectCol.red < 0.0f)
            m_fInfraredVisionHeatObjectCol.red = 0.0f;
        m_fInfraredVisionHeatObjectCol.green = 0.0f;
        m_fInfraredVisionHeatObjectCol.blue += fColorChanger;
        if (m_fInfraredVisionHeatObjectCol.blue > 1.0f)
            m_fInfraredVisionHeatObjectCol.blue = 1.0f;
    }

    StoreAndSetLightsForInfraredVisionHeatObjects();
    m_fInfraredVisionHeatObjectCol = fOriginalColor;
}

void CPostEffects::InfraredVisionRestoreLightsForHeatObjects()
{
    if (m_bInfraredVision && !m_bInCutscene)
        RestoreLightsForInfraredVisionHeatObjects();
}

void CPostEffects::InfraredVisionSetLightsForDefaultObjects()
{
    if (m_bInfraredVision && !m_bInCutscene)
        SetLightsForInfraredVisionDefaultObjects();
}

void CPostEffects::HeatHazeFXInit()
{
    if (m_HeatHazeFXType == m_HeatHazeFXTypeLast)
        return;

    // each type's intensity and speed range: tuning, as Android writes it
    switch (m_HeatHazeFXType)
    {
    case 0:
        m_HeatHazeFXIntensity = 80;
        m_HeatHazeFXRandomShift = 0;
        m_HeatHazeFXSpeedMin = 12;
        m_HeatHazeFXSpeedMax = 18;
        m_HeatHazeFXScanSizeX = SCALE_HUD_X(47.0f);
        m_HeatHazeFXScanSizeY = SCALE_HUD_Y(47.0f);
        m_HeatHazeFXRenderSizeX = SCALE_HUD_X(50.0f);
        m_HeatHazeFXRenderSizeY = SCALE_HUD_Y(50.0f);
        break;
    case 1:
        m_HeatHazeFXIntensity = 32;
        m_HeatHazeFXRandomShift = 0;
        m_HeatHazeFXSpeedMin = 6;
        m_HeatHazeFXSpeedMax = 10;
        m_HeatHazeFXScanSizeX = SCALE_HUD_X(100.0f);
        m_HeatHazeFXScanSizeY = SCALE_HUD_Y(52.0f);
        m_HeatHazeFXRenderSizeX = SCALE_HUD_X(100.0f);
        m_HeatHazeFXRenderSizeY = SCALE_HUD_Y(60.0f);
        break;
    case 2:
        m_HeatHazeFXIntensity = 32;
        m_HeatHazeFXRandomShift = 0;
        m_HeatHazeFXSpeedMin = 4;
        m_HeatHazeFXSpeedMax = 8;
        m_HeatHazeFXScanSizeX = SCALE_HUD_X(70.0f);
        m_HeatHazeFXScanSizeY = SCALE_HUD_Y(70.0f);
        m_HeatHazeFXRenderSizeX = SCALE_HUD_X(80.0f);
        m_HeatHazeFXRenderSizeY = SCALE_HUD_Y(80.0f);
        break;
    case 3:
        m_HeatHazeFXIntensity = 150;
        m_HeatHazeFXRandomShift = 0;
        m_HeatHazeFXSpeedMin = 5;
        m_HeatHazeFXSpeedMax = 8;
        m_HeatHazeFXScanSizeX = SCALE_HUD_X(60.0f);
        m_HeatHazeFXScanSizeY = SCALE_HUD_Y(24.0f);
        m_HeatHazeFXRenderSizeX = SCALE_HUD_X(62.0f);
        m_HeatHazeFXRenderSizeY = SCALE_HUD_Y(24.0f);
        break;
    case 4:
        m_HeatHazeFXIntensity = 150;
        m_HeatHazeFXRandomShift = 1;
        m_HeatHazeFXSpeedMin = 5;
        m_HeatHazeFXSpeedMax = 8;
        m_HeatHazeFXScanSizeX = SCALE_HUD_X(60.0f);
        m_HeatHazeFXScanSizeY = SCALE_HUD_Y(24.0f);
        m_HeatHazeFXRenderSizeX = SCALE_HUD_X(62.0f);
        m_HeatHazeFXRenderSizeY = SCALE_HUD_Y(24.0f);
        break;
    }

    m_HeatHazeFXTypeLast = m_HeatHazeFXType;

    Int32 boundW = RwRasterGetWidth(pRasterFrontBuffer);
    Int32 boundH = RwRasterGetHeight(pRasterFrontBuffer);
#ifdef PLATFORM_3DS
    if (RsGlobal.screenWidth > 0 && RsGlobal.screenWidth < boundW)
        boundW = RsGlobal.screenWidth;
    if (RsGlobal.screenHeight > 0 && RsGlobal.screenHeight < boundH)
        boundH = RsGlobal.screenHeight;
#endif
    Int32 spawnMaxX = boundW > m_HeatHazeFXScanSizeX ? boundW - m_HeatHazeFXScanSizeX : 1;
    Int32 spawnMaxY = boundH > m_HeatHazeFXScanSizeY ? boundH - m_HeatHazeFXScanSizeY : 1;
    for (Int32 i = 0; i < NUM_HEAT_HAZE_PARTICLES; i++)
    {
        hpX[i] = CGeneral::GetRandomNumberInRange(0, spawnMaxX);
        hpY[i] = CGeneral::GetRandomNumberInRange(0, spawnMaxY);
        hpS[i] = CGeneral::GetRandomNumberInRange(m_HeatHazeFXSpeedMin, m_HeatHazeFXSpeedMax);
    }
}

#ifdef PLATFORM_3DS
#ifdef GTASA_3DS_TEST_HARNESS
static Int32 s_heatHazePatches = -1;

void PortHeatHazeSetPatches(int patches)
{
    s_heatHazePatches = patches;
}
#endif

// Add one patch to the temp buffers, textured with the part of the frame copy it shows.
static void StoreHeatHazePatch(const PortHeatHazePatch &patch, RwRaster *frontBuffer, Int32 intensity)
{
    static const RwImVertexIndex corners[6] = {0, 2, 1, 1, 2, 3};
    const float rasterWidth = (float)RwRasterGetWidth(frontBuffer);
    const float rasterHeight = (float)RwRasterGetHeight(frontBuffer);
    for (Int32 i = 0; i < 4; i++)
    {
        RwIm2DVertex *vertex = &TempVertexBuffer.m_2d[TempBufferVerticesStored + i];
        const float right = (float)(i & 1);
        const float bottom = (float)(i >> 1);
        RwIm2DVertexSetU(vertex, (patch.scanX + patch.scanWidth * right) / rasterWidth, 1.0f);
        RwIm2DVertexSetV(vertex, (patch.scanY + patch.scanHeight * bottom) / rasterHeight, 1.0f);
        RwIm2DVertexSetScreenX(vertex, patch.x + patch.width * right);
        RwIm2DVertexSetScreenY(vertex, patch.y + patch.height * bottom);
        RwIm2DVertexSetScreenZ(vertex, RwIm2DGetNearScreenZ());
        RwIm2DVertexSetRecipCameraZ(vertex, 1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetIntRGBA(vertex, 255, 255, 255, intensity);
    }
    for (Int32 i = 0; i < 6; i++)
        TempBufferRenderIndexList[TempBufferIndicesStored + i] = TempBufferVerticesStored + corners[i];
    TempBufferVerticesStored += 4;
    TempBufferIndicesStored += 6;
}
#endif

// each haze particle is one quad in the temp buffers, 4 vertices and 6 indices, its corners the subscripts
void CPostEffects::HeatHazeFX(float fIntensity, bool bAlphaMaskMode)
{
    bool bStencil = true;
#ifdef PLATFORM_3DS
    bool hasHeatBounds = false;
    float heatMinX = 0.0f;
    float heatMinY = 0.0f;
    float heatMaxX = 1.0f;
    float heatMaxY = 1.0f;
#endif

    if (RwRasterGetDepth(RwCameraGetRaster(Scene.camera)) == 16)
        bStencil = false;

    if (bAlphaMaskMode)
    {
        // Accepted as the original's: RV, PC's own code excludes mobile's form
        // (maintainer, 2026-11-20, #3296; was FAKEMATCH #3489).
        // libGTASA's DWARF declares colDummy as a CRGBA (4252); an RwRGBA: its bytes are set in
        // place, where CRGBA's constructor is a call on PC (with `CRGBA colDummy(...)` cl differs, 460 bytes)
#ifndef PLATFORM_3DS
        RwRGBA colDummy = {0, 0, 0, 0};
        RwCameraClear(Scene.camera, &colDummy, rwCAMERACLEARZ);
#endif
        ImmediateModeRenderStatesStore();
        ImmediateModeRenderStatesSet();
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
        if (bStencil)
        {
            RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)TRUE);
            RwRenderStateSet(rwRENDERSTATESTENCILFAIL, (void *)rwSTENCILOPERATIONKEEP);
            RwRenderStateSet(rwRENDERSTATESTENCILZFAIL, (void *)rwSTENCILOPERATIONKEEP);
            RwRenderStateSet(rwRENDERSTATESTENCILPASS, (void *)rwSTENCILOPERATIONREPLACE);
            RwRenderStateSet(rwRENDERSTATESTENCILFUNCTION, (void *)rwSTENCILFUNCTIONALWAYS);
        }
#ifdef PLATFORM_3DS
        if (bStencil)
            PortRenderSetColorWriteMask(0);
        // Clear stencil before masking whenever stencil shadows or a prior pass wrote it.
        if (!bStencil || s_stencilDirtyThisFrame)
        {
            if (bStencil)
            {
                RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)0);
                RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
            }
            DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, 0, 0, 0, 255, NULL);
            if (bStencil)
                RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
        }
        if (bStencil)
            RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)1);
        g_fx.Render(TheCamera.m_pRwCamera, true);
        if (bStencil)
        {
            s_stencilDirtyThisFrame = true;
            PortRenderSetColorWriteMask(GPU_WRITE_COLOR);
        }
        ImmediateModeRenderStatesReStore();
        // Skip the buffer copy and shimmer pass when no heat-haze quads appeared on screen.
        hasHeatBounds = PortFxHeatHazeGetBounds(&heatMinX, &heatMinY, &heatMaxX, &heatMaxY);
        if (!hasHeatBounds && !m_bHeatHazeMaskModeTest)
        {
            if (bStencil)
                RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
            return;
        }
#else
        if (bStencil)
            RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)0);
        DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, 0, 0, 0, 255, NULL);
        if (bStencil)
            RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)1);
        g_fx.Render(TheCamera.m_pRwCamera, true);
        ImmediateModeRenderStatesReStore();
#endif
    }
    else
        m_bHeatHazeMaskModeTest = false;

    if (fIntensity < 0.0f)
        fIntensity = 0.0f;
    if (fIntensity > 1.0f)
        fIntensity = 1.0f;

    HeatHazeFXInit();

#ifdef PLATFORM_3DS
    // Skip the buffer copy and shimmer quads when effective haze alpha is zero.
    if (!m_bHeatHazeMaskModeTest && (Int32)(m_HeatHazeFXIntensity * fIntensity) <= 0)
    {
        if (bAlphaMaskMode && bStencil)
            RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
        return;
    }
#endif

    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSCLAMP);
#ifndef PLATFORM_3DS
    RwCameraEndUpdate(Scene.camera);
    RwRasterPushContext(pRasterFrontBuffer);
    RwRasterRenderFast(RwCameraGetRaster(Scene.camera), 0, 0);
    RwRasterPopContext();
    RsCameraBeginUpdate(Scene.camera);
#endif

    TempBufferVerticesStored = 0;
    TempBufferIndicesStored = 0;
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);

    float u, v;
    Int32 intensity = m_HeatHazeFXIntensity * fIntensity;
    TempBufferVerticesStored = 0;

    if (bStencil)
    {
        RwRenderStateSet(rwRENDERSTATESTENCILPASS, (void *)rwSTENCILOPERATIONKEEP);
        RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)1);
        RwRenderStateSet(rwRENDERSTATESTENCILFUNCTION, (void *)rwSTENCILFUNCTIONEQUAL);
    }

    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
#ifndef PLATFORM_3DS
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
#endif
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

    if (!m_bHeatHazeMaskModeTest)
    {
        Int32 numHeatParticles = NUM_HEAT_HAZE_PARTICLES;
        Int32 scanSizeX = m_HeatHazeFXScanSizeX;
        Int32 scanSizeY = m_HeatHazeFXScanSizeY;
        Int32 renderSizeX = m_HeatHazeFXRenderSizeX;
        Int32 renderSizeY = m_HeatHazeFXRenderSizeY;
        Int32 renderCenterShiftX = (renderSizeX - scanSizeX) / 2;
        Int32 renderCenterShiftY = (renderSizeY - scanSizeY) / 2;

        Int32 boundW = RwRasterGetWidth(pRasterFrontBuffer);
        Int32 boundH = RwRasterGetHeight(pRasterFrontBuffer);
#ifdef PLATFORM_3DS
        if (RsGlobal.screenWidth > 0 && RsGlobal.screenWidth < boundW)
            boundW = RsGlobal.screenWidth;
        if (RsGlobal.screenHeight > 0 && RsGlobal.screenHeight < boundH)
            boundH = RsGlobal.screenHeight;
#endif
        Int32 maxRenderX = boundW > renderSizeX ? boundW - renderSizeX : 0;
        Int32 maxRenderY = boundH > renderSizeY ? boundH - renderSizeY : 0;
        Int32 maxScanX = boundW > scanSizeX ? boundW - scanSizeX : 0;
        Int32 maxScanY = boundH > scanSizeY ? boundH - scanSizeY : 0;
#ifdef PLATFORM_3DS
        Int32 patches = hasHeatBounds ? NUM_HEAT_HAZE_PARTICLES : PORT_HEAT_HAZE_WEATHER_PATCHES;
#ifdef GTASA_3DS_TEST_HARNESS
        if (s_heatHazePatches >= 0)
            patches = s_heatHazePatches;
#endif
        const float screenPixels = (float)(boundW * boundH);
        PortHeatHazeArea area = {0.0f, 0.0f, (float)boundW, (float)boundH, screenPixels * NUM_HEAT_HAZE_PARTICLES};
        if (hasHeatBounds)
        {
            const float stereoPadX = PortRenderStereoActive() ? boundW / 12.0f : 0.0f;
            area.minX = MAX(0.0f, floorf(heatMinX * boundW - stereoPadX));
            area.minY = MAX(0.0f, floorf(heatMinY * boundH));
            area.maxX = MIN(area.maxX, ceilf(heatMaxX * boundW + stereoPadX));
            area.maxY = MIN(area.maxY, ceilf(heatMaxY * boundH));
            area.pixelsLeft = screenPixels * PORT_HEAT_HAZE_MASK_SCREENS;
        }
#endif

        for (Int32 i = 0; i < numHeatParticles; i++)
        {
            Int32 scanX = hpX[i];
            Int32 scanY = hpY[i];
            Int32 renderX = scanX - renderCenterShiftX;
            Int32 renderY = scanY - renderCenterShiftY;

            if (m_HeatHazeFXRandomShift > 0)
            {
                renderX += CGeneral::GetRandomNumberInRange(-m_HeatHazeFXRandomShift, m_HeatHazeFXRandomShift);
                renderY += CGeneral::GetRandomNumberInRange(-m_HeatHazeFXRandomShift, m_HeatHazeFXRandomShift);
            }

            if (renderX < 0)
            {
                renderX = 0;
                scanX += renderCenterShiftX;
            }
            if (renderX > maxRenderX)
            {
                renderX = maxRenderX;
                scanX -= renderCenterShiftX;
            }
            if (renderY < 0)
            {
                renderY = 0;
                scanY += renderCenterShiftY;
            }
            if (renderY > maxRenderY)
            {
                renderY = maxRenderY;
                scanY -= renderCenterShiftY;
            }
#ifdef PLATFORM_3DS
            if (scanX < 0)
                scanX = 0;
            if (scanX > maxScanX)
                scanX = maxScanX;
            if (scanY < 0)
                scanY = 0;
            if (scanY > maxScanY)
                scanY = maxScanY;
            PortHeatHazePatch patch = {(float)renderX,     (float)renderY,     (float)renderSizeX, (float)renderSizeY,
                                       (float)scanX,       (float)scanY,       (float)scanSizeX,   (float)scanSizeY};
            if (i < patches && PortHeatHazeTake(&patch, &area))
                StoreHeatHazePatch(patch, pRasterFrontBuffer, intensity);
#else
            {
                u = (float)scanX / RwRasterGetWidth(pRasterFrontBuffer);
                v = (float)scanY / RwRasterGetHeight(pRasterFrontBuffer);
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], u, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], v, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], renderX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], renderY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], RwIm2DGetNearScreenZ());
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));

                u = (float)(scanX + scanSizeX) / RwRasterGetWidth(pRasterFrontBuffer);
                v = (float)scanY / RwRasterGetHeight(pRasterFrontBuffer);
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], u, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], v, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], renderX + renderSizeX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], renderY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RwIm2DGetNearScreenZ());
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));

                u = (float)scanX / RwRasterGetWidth(pRasterFrontBuffer);
                v = (float)(scanY + scanSizeY) / RwRasterGetHeight(pRasterFrontBuffer);
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], u, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], v, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], renderX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], renderY + renderSizeY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], RwIm2DGetNearScreenZ());
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));

                u = (float)(scanX + scanSizeX) / RwRasterGetWidth(pRasterFrontBuffer);
                v = (float)(scanY + scanSizeY) / RwRasterGetHeight(pRasterFrontBuffer);
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], u, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], v, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], renderX + renderSizeX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], renderY + renderSizeY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], RwIm2DGetNearScreenZ());
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));

                RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 255, 255, 255, intensity);
                RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 255, 255, 255, intensity);
                RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], 255, 255, 255, intensity);
                RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], 255, 255, 255, intensity);
                TempBufferRenderIndexList[TempBufferIndicesStored + 0] = TempBufferVerticesStored + 0;
                TempBufferRenderIndexList[TempBufferIndicesStored + 1] = TempBufferVerticesStored + 2;
                TempBufferRenderIndexList[TempBufferIndicesStored + 2] = TempBufferVerticesStored + 1;
                TempBufferRenderIndexList[TempBufferIndicesStored + 3] = TempBufferVerticesStored + 1;
                TempBufferRenderIndexList[TempBufferIndicesStored + 4] = TempBufferVerticesStored + 2;
                TempBufferRenderIndexList[TempBufferIndicesStored + 5] = TempBufferVerticesStored + 3;
                TempBufferVerticesStored += 4;
                TempBufferIndicesStored += 6;
            }
#endif

            // A fix of PC's own frame-rate dependence (#4956, GTA_FIXES: the wiki's Fixes page). PC moves each
            // particle up its hpS pixels a 25 fps frame times the frame's share of one, cut to whole pixels, so the
            // faster the frame rate, the more of the rise was cut off: the shimmer rose 6% slower at 30 fps, 10% at 60,
            // 16% at 140 and 27% at 300, and from some 425 fps on (every speed's share under a pixel) it stood still.
            // Here the fraction is carried to the next frame. At 25 fps (whole pixels) nothing changes
#ifdef PLATFORM_3DS
            float rise = PortHeatHazeRise(hpS[i], boundH, CTimer::GetTimeStep()) + hpYFraction[i];
#else
            float rise = hpS[i] * (CTimer::GetTimeStep() * 0.5f) + hpYFraction[i];
#endif
            Int32 wholeRise = (Int32)rise;
            hpYFraction[i] = rise - wholeRise;
            hpY[i] -= wholeRise;
            if (hpY[i] < 0)
            {
                hpX[i] = CGeneral::GetRandomNumberInRange(0, maxScanX > 0 ? maxScanX : 1);
                hpY[i] = maxScanY;
                hpS[i] = CGeneral::GetRandomNumberInRange(m_HeatHazeFXSpeedMin, m_HeatHazeFXSpeedMax);
            }
        }
    }
    else
    {
        Int32 debugR = 255;
        Int32 debugG = 0;
        Int32 debugB = 0;

        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], RwIm2DGetNearScreenZ());
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                               RwRasterGetWidth(pRasterFrontBuffer));
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RwIm2DGetNearScreenZ());
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], 0.0f);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2],
                               RwRasterGetHeight(pRasterFrontBuffer));
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], RwIm2DGetNearScreenZ());
        // the original sets the first two vertices' rhw again instead of the last two's
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3],
                               RwRasterGetWidth(pRasterFrontBuffer));
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3],
                               RwRasterGetHeight(pRasterFrontBuffer));
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], RwIm2DGetNearScreenZ());
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], debugR, debugG, debugB, intensity);
        RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], debugR, debugG, debugB, intensity);
        RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 2], debugR, debugG, debugB, intensity);
        RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 3], debugR, debugG, debugB, intensity);
        TempBufferRenderIndexList[TempBufferIndicesStored + 0] = TempBufferVerticesStored + 0;
        TempBufferRenderIndexList[TempBufferIndicesStored + 1] = TempBufferVerticesStored + 2;
        TempBufferRenderIndexList[TempBufferIndicesStored + 2] = TempBufferVerticesStored + 1;
        TempBufferRenderIndexList[TempBufferIndicesStored + 3] = TempBufferVerticesStored + 1;
        TempBufferRenderIndexList[TempBufferIndicesStored + 4] = TempBufferVerticesStored + 2;
        TempBufferRenderIndexList[TempBufferIndicesStored + 5] = TempBufferVerticesStored + 3;
        TempBufferVerticesStored += 4;
        TempBufferIndicesStored += 6;
    }

#ifdef PLATFORM_3DS
    if (TempBufferVerticesStored)
    {
        CaptureFrontBuffer(pRasterFrontBuffer);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
        RwIm2DRenderIndexedPrimitive_BUGFIX(rwPRIMTYPETRILIST, TempVertexBuffer.m_2d, TempBufferVerticesStored,
                                            TempBufferRenderIndexList, TempBufferIndicesStored);
    }
#else
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
    if (TempBufferVerticesStored)
        RwIm2DRenderIndexedPrimitive_BUGFIX(rwPRIMTYPETRILIST, TempVertexBuffer.m_2d, TempBufferVerticesStored,
                                            TempBufferRenderIndexList, TempBufferIndicesStored);
#endif
    TempBufferVerticesStored = 0;

    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
    if (bStencil)
        RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
}

// the passes' quads are written out vertex by vertex, white and opaque
void CPostEffects::Radiosity(Int32 intensityLimit, Int32 filterPasses, Int32 renderPasses, Int32 intensity)
{
#ifdef PLATFORM_3DS
    // Replace multi-pass PC radiosity with a 128x64 PICA200 separable-blur bloom pass.
    (void)filterPasses;
    (void)renderPasses;
    PortRenderBloomPass(pRasterFrontBuffer, intensityLimit, intensity);
    return;
#else
    if (GetPS2Visuals())
    {
        PS2Radiosity(intensityLimit, filterPasses, renderPasses, intensity);  // #5791
        return;
    }
#endif
    Int32 i = 0;
    float u, v;
    Int32 downsampleSizeX = m_RadiosityPixelsX;
    Int32 downsampleSizeY = m_RadiosityPixelsY;
    Int32 downsampleSizeLastX;
    Int32 downsampleSizeLastY;
    Int32 finalSizeX;
    Int32 finalSizeY;
    Int32 quadSizeX;
    Int32 quadSizeY;
    Int32 quadPosX = 0;
    Int32 quadPosY = 0;

    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERNEAREST);
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

    TempBufferVerticesStored = 0;
    if (!m_bRadiosityStripCopyMode)
    {
        RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
        RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 1.0f, 1.0f);
        RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 1.0f, 1.0f);
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], downsampleSizeX);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], downsampleSizeY);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
    }
    else
    {
        RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
        RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
        RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 1.0f, 1.0f);
        RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 1.0f, 1.0f);
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RsGlobal.screenWidth);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RsGlobal.screenHeight);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));
    }

    TempBufferVerticesStored = 0;
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);

    if (filterPasses > 0)
    {
        RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);

        for (i = 0; i < filterPasses; i++)
        {
            downsampleSizeLastX = downsampleSizeX;
            downsampleSizeLastY = downsampleSizeY;
            downsampleSizeX /= 2;
            downsampleSizeY /= 2;

            u = m_RadiosityFilterUCorrection / (float)RwRasterGetWidth(pRasterFrontBuffer);
            v = m_RadiosityFilterVCorrection / (float)RwRasterGetHeight(pRasterFrontBuffer);
            RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], u, 1.0f);
            RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], v, 1.0f);
            RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
            RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
            RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
            RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                        1.0f / RwCameraGetNearClipPlane(Scene.camera));

            u = downsampleSizeLastX / (float)RwRasterGetWidth(pRasterFrontBuffer);
            v = downsampleSizeLastY / (float)RwRasterGetHeight(pRasterFrontBuffer);
            RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], u, 1.0f);
            RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], v, 1.0f);
            RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 1 + downsampleSizeX);
            RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 1 + downsampleSizeY);
            RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
            RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                        1.0f / RwCameraGetNearClipPlane(Scene.camera));
            RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 255, 255, 255, 255);
            RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 255, 255, 255, 255);
            TempBufferVerticesStored += 2;
        }
    }

    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

    finalSizeX = downsampleSizeX;
    finalSizeY = downsampleSizeY;

    RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
    RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
    RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
    RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], finalSizeX + 1);
    RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], finalSizeY + 1);
    RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
    RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                1.0f / RwCameraGetNearClipPlane(Scene.camera));
    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], intensityLimit, intensityLimit,
                           intensityLimit, 128);
    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], intensityLimit, intensityLimit,
                           intensityLimit, 128);
    TempBufferVerticesStored += 2;

    // PC tests renderPasses once, and the strip-mode loop is the non-strip loop's else, where Android tests it twice
    if (renderPasses > 0)
    {
        if (TempBufferVerticesStored > 2)
            RwIm2DRenderPrimitive_BUGFIX(rwPRIMTYPETRISTRIP, TempVertexBuffer.m_2d, TempBufferVerticesStored);
        TempBufferVerticesStored = 0;

        if (m_bRadiosityLinearFilter)
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
        else
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERMIPNEAREST);

        quadSizeX = RsGlobal.screenWidth;
        quadSizeY = RsGlobal.screenHeight;

        if (!m_bRadiosityStripCopyMode)
        {
            for (i = 0; i < renderPasses; i++, TempBufferVerticesStored += 2)
            {
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], quadPosX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], quadPosY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));

                u = finalSizeX / (float)RwRasterGetWidth(pRasterFrontBuffer);
                v = finalSizeY / (float)RwRasterGetHeight(pRasterFrontBuffer);
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], u, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], v, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], quadSizeX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], quadSizeY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));
                if (m_bRadiosityDebug)
                {
                    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 255, 255, 255, 255);
                    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 255, 255, 255, 255);
                }
                else
                {
                    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0, 0, 0, intensity);
                    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0, 0, 0, intensity);
                }
            }
        }
        else
        {
            for (i = 0; i < renderPasses; i++)
            {
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], quadPosX);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], quadPosY);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));

                u = finalSizeX / (float)RwRasterGetWidth(pRasterFrontBuffer);
                v = finalSizeY / (float)RwRasterGetHeight(pRasterFrontBuffer);
                RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], u, 1.0f);
                RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], v, 1.0f);
                RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RsGlobal.screenWidth);
                RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RsGlobal.screenHeight);
                RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0.0f);
                RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                            1.0f / RwCameraGetNearClipPlane(Scene.camera));
                RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0, 0, 0, intensity);
                RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], 0, 0, 0, intensity);
                TempBufferVerticesStored += 2;
            }
        }
    }

    if (TempBufferVerticesStored > 2)
        RwIm2DRenderPrimitive_BUGFIX(rwPRIMTYPETRISTRIP, TempVertexBuffer.m_2d, TempBufferVerticesStored);
    TempBufferVerticesStored = 0;

    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
}

void CPostEffects::DarknessFilter(Int32 alpha)
{
    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, 0, 0, 0, alpha, NULL);
    ImmediateModeRenderStatesReStore();
}

void CPostEffects::CCTV()
{
#ifndef PLATFORM_3DS
    if (GetPS2Visuals())
    {
        PS2CCTV();  // #5791
        return;
    }
#endif
    Int32 lineY;

    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSCLAMP);
#ifdef PLATFORM_3DS
    bool hasTint = (m_CCTVcol.red | m_CCTVcol.green | m_CCTVcol.blue) != 0;
    if (hasTint)
        CaptureFrontBuffer(pRasterFrontBuffer);
#else
    RwCameraEndUpdate(Scene.camera);
    RwRasterPushContext(pRasterFrontBuffer);
    RwRasterRenderFast(RwCameraGetRaster(Scene.camera), 0, 0);
    RwRasterPopContext();
    RsCameraBeginUpdate(Scene.camera);
#endif

    lineY = 0;
    Int32 lineHeight = SCALE_HUD_Y(2.0f);
    Int32 numLines = RsGlobal.screenHeight / (lineHeight * 2);

    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERNEAREST);
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
#ifdef PLATFORM_3DS
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, hasTint ? pRasterFrontBuffer : NULL);
#else
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
#endif
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

    Int32 intensity;
    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
#ifdef PLATFORM_3DS
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, hasTint ? pRasterFrontBuffer : NULL);
    TempBufferVerticesStored = 0;
    TempBufferIndicesStored = 0;
    RwReal screenW = (RwReal)RsGlobal.screenWidth;
    RwReal quadH = (RwReal)lineHeight;
    for (Int32 i = 0; i < numLines; i++)
    {
        if (TempBufferVerticesStored + 4 > TEMPBUFFER2DVERTSIZE ||
            TempBufferIndicesStored + 6 > TEMPBUFFERINDEXSIZE)
        {
            RwIm2DRenderIndexedPrimitive_BUGFIX(rwPRIMTYPETRILIST, TempVertexBuffer.m_2d, TempBufferVerticesStored,
                                                TempBufferRenderIndexList, TempBufferIndicesStored);
            TempBufferVerticesStored = 0;
            TempBufferIndicesStored = 0;
        }

        RwReal y = (RwReal)lineY;
        RwIm2DVertex *v = &TempVertexBuffer.m_2d[TempBufferVerticesStored];

        RwIm2DVertexSetScreenX(&v[0], 0.0f);
        RwIm2DVertexSetScreenY(&v[0], y);
        RwIm2DVertexSetScreenZ(&v[0], ms_imf.screenZ);
        RwIm2DVertexSetRecipCameraZ(&v[0], ms_imf.recipCameraZ);
        RwIm2DVertexSetU(&v[0], 0.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetV(&v[0], 0.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetIntRGBA(&v[0], m_CCTVcol.red, m_CCTVcol.green, m_CCTVcol.blue, 255);

        RwIm2DVertexSetScreenX(&v[1], screenW);
        RwIm2DVertexSetScreenY(&v[1], y);
        RwIm2DVertexSetScreenZ(&v[1], ms_imf.screenZ);
        RwIm2DVertexSetRecipCameraZ(&v[1], ms_imf.recipCameraZ);
        RwIm2DVertexSetU(&v[1], 1.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetV(&v[1], 0.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetIntRGBA(&v[1], m_CCTVcol.red, m_CCTVcol.green, m_CCTVcol.blue, 255);

        RwIm2DVertexSetScreenX(&v[2], 0.0f);
        RwIm2DVertexSetScreenY(&v[2], y + quadH);
        RwIm2DVertexSetScreenZ(&v[2], ms_imf.screenZ);
        RwIm2DVertexSetRecipCameraZ(&v[2], ms_imf.recipCameraZ);
        RwIm2DVertexSetU(&v[2], 0.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetV(&v[2], 1.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetIntRGBA(&v[2], m_CCTVcol.red, m_CCTVcol.green, m_CCTVcol.blue, 255);

        RwIm2DVertexSetScreenX(&v[3], screenW);
        RwIm2DVertexSetScreenY(&v[3], y + quadH);
        RwIm2DVertexSetScreenZ(&v[3], ms_imf.screenZ);
        RwIm2DVertexSetRecipCameraZ(&v[3], ms_imf.recipCameraZ);
        RwIm2DVertexSetU(&v[3], 1.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetV(&v[3], 1.0f, ms_imf.recipCameraZ);
        RwIm2DVertexSetIntRGBA(&v[3], m_CCTVcol.red, m_CCTVcol.green, m_CCTVcol.blue, 255);

        TempBufferRenderIndexList[TempBufferIndicesStored + 0] = TempBufferVerticesStored + 0;
        TempBufferRenderIndexList[TempBufferIndicesStored + 1] = TempBufferVerticesStored + 2;
        TempBufferRenderIndexList[TempBufferIndicesStored + 2] = TempBufferVerticesStored + 1;
        TempBufferRenderIndexList[TempBufferIndicesStored + 3] = TempBufferVerticesStored + 1;
        TempBufferRenderIndexList[TempBufferIndicesStored + 4] = TempBufferVerticesStored + 2;
        TempBufferRenderIndexList[TempBufferIndicesStored + 5] = TempBufferVerticesStored + 3;
        TempBufferVerticesStored += 4;
        TempBufferIndicesStored += 6;
        lineY += lineHeight * 2;
    }
    if (TempBufferVerticesStored > 0)
    {
        RwIm2DRenderIndexedPrimitive_BUGFIX(rwPRIMTYPETRILIST, TempVertexBuffer.m_2d, TempBufferVerticesStored,
                                            TempBufferRenderIndexList, TempBufferIndicesStored);
        TempBufferVerticesStored = 0;
        TempBufferIndicesStored = 0;
    }
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
#else
    for (Int32 i = 0; i < numLines; i++)
    {
        DrawQuad(0.0f, lineY, RsGlobal.screenWidth, lineHeight, m_CCTVcol.red, m_CCTVcol.green, m_CCTVcol.blue, 255,
                 pRasterFrontBuffer);
        lineY += lineHeight * 2;
    }
#endif
    ImmediateModeRenderStatesReStore();
}

void CPostEffects::Fog()
{
    RwRaster *pRaster = RwTextureGetRaster(CClouds::ms_vc.pTexture[CClouds::V_CLOUD_TEXTURE_1]);

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);

    float cx = RsGlobal.screenWidth * 0.5f;
    float cy = RsGlobal.screenHeight * 0.5f;
    float sx = RsGlobal.screenWidth / 1.5f;
    float sy = RsGlobal.screenHeight / 1.5f;
    float fAlpha = 11.0f;  // unused (libGTASA's DWARF declares it, its location list 11.0f from here on)
    float fSpeed = FindPlayerSpeed().Magnitude();
    float fFadeSpeed;  // unused: the DWARF has it with no location (libGTASA inlines GetTimeStep at the += line)
    float fMaxMoveRadius = 160.0f;

    if (fSpeed > 0.06f)
    {
        gfFogRadius += CTimer::GetTimeStep() * 0.25f;
        if (gfFogRadius > fMaxMoveRadius)
            gfFogRadius = fMaxMoveRadius;
    }
    else
    {
        gfFogRadius -= CTimer::GetTimeStep() * 0.25f;
        if (gfFogRadius < 0.0f)
            gfFogRadius = 0.0f;
    }

#ifdef PLATFORM_3DS
    const bool stereoFog = PortRenderStereoActive();
    Int32 alpha = stereoFog ? 52 : 27;
    Int32 r = CTimeCycle::GetFogRed(), g = CTimeCycle::GetFogGreen(), b = CTimeCycle::GetFogBlue();
    Int32 fxLoop = stereoFog ? 2 : 4;
    float angleStep = 360.0f / fxLoop;
#else
    Int32 alpha = 11;
    Int32 r = CTimeCycle::GetFogRed(), g = CTimeCycle::GetFogGreen(), b = CTimeCycle::GetFogBlue();
    Int32 fxLoop = 10;
#endif

    for (Int32 i = 0; i < fxLoop; i++)
    {
        float radX = cx * 0.5f + gfFogRadius;
        float radY = cy * 0.5f + gfFogRadius;
#ifdef PLATFORM_3DS
        float n = DEGTORAD(i * angleStep + gfFogAngle);
#else
        float n = DEGTORAD(i * 36.0f + gfFogAngle);
#endif
        float x = cx + radX * CMaths::Cos(n);
        float y = cy + radY * CMaths::Sin(n);
        DrawQuad(x - sx * 0.5f, y - sy * 0.5f, sx, sy, r, g, b, alpha, pRaster);
    }

    for (Int32 i = 0; i < fxLoop; i++)
    {
        float radX = cx * 0.7f + gfFogRadius;
        float radY = cy * 0.7f + gfFogRadius;
#ifdef PLATFORM_3DS
        float n = DEGTORAD(-(i * angleStep + gfFogAngle));
#else
        float n = DEGTORAD(-(i * 36.0f + gfFogAngle));
#endif
        float x = cx + radX * CMaths::Cos(n);
        float y = cy + radY * CMaths::Sin(n);
        DrawQuad(x - sx * 0.5f, y - sy * 0.5f, sx, sy, r, g, b, alpha, pRaster);
    }

    gfFogAngle += CTimer::GetTimeStep() / 6.0f;

    ImmediateModeRenderStatesReStore();
}

void CPostEffects::SpeedFX(float speed)
{
#ifndef PLATFORM_3DS
    if (GetPS2Visuals())
    {
        PS2SpeedFX(speed);  // #5791
        return;
    }
#endif
    bool bDrawFXAsStrips = true;  // unused: libGTASA's DWARF (5923, const 1)
    bool bLeftView = false;
    bool bRightView = false;
    if (TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking == LOOKING_LEFT)
        bLeftView = true;
    if (TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking == LOOKING_RIGHT)
        bRightView = true;
    // PC has no early return when no threshold is reached: the counts stay 0, which returns below
    Int32 fxLoop = 0, shift = 0, speedFXShake = 0;

    for (int i = NUM_FX_SPEED_VARS - 1; i >= 0; i--)
    {
        if (speed >= FX_SPEED_VARS[i].fSpeedThreshHold)
        {
            fxLoop = FX_SPEED_VARS[i].nLoops;
            shift = FX_SPEED_VARS[i].nShift;
            speedFXShake = FX_SPEED_VARS[i].nShake;
            break;
        }
    }

    if (bLeftView || bRightView)
    {
        shift = shift / 2;
        speedFXShake = 0;
    }

    if (fxLoop <= 0)
        return;

#ifdef PLATFORM_3DS
    CaptureFrontBuffer(pRasterFrontBuffer);
    Int32 speedAlpha = m_SpeedFXAlpha;
    float shiftScale = 1.0f;
    if (fxLoop > 2)
    {
        float ratio = (float)fxLoop / 2.0f;
        float a = speedAlpha / 255.0f;
        speedAlpha = (Int32)((1.0f - powf(1.0f - a, ratio)) * 255.0f + 0.5f);
        if (speedAlpha > 255)
            speedAlpha = 255;
        shiftScale = ratio;
        fxLoop = 2;
    }
#endif

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();

    float fU1Rand = 0.0f;
    float fV1Rand = 0.0f;
    float fU2Rand = 0.0f;
    float fV2Rand = 0.0f;
    if (speedFXShake > 0)
    {
        float fShakeTweak = 250.0f;
        float fShakeRange = speedFXShake / fShakeTweak;
        float fShakeRangeU = fShakeRange * ms_imf.fFrontBufferU2;
        float fShakeRangeV = fShakeRange * ms_imf.fFrontBufferV2;
        fU1Rand = CGeneral::GetRandomNumberInRange(0.0f, fShakeRangeU);
        fV1Rand = CGeneral::GetRandomNumberInRange(0.0f, fShakeRangeV);
        fU2Rand = fU1Rand;
        fV2Rand = fV1Rand;
    }

    float fShiftTweak = 400.0f;
    float fShiftU = shift * ms_imf.fFrontBufferU2 / fShiftTweak;
    float fShiftV = shift * ms_imf.fFrontBufferV2 / fShiftTweak;
#ifdef PLATFORM_3DS
    fShiftU *= shiftScale;
    fShiftV *= shiftScale;
#endif
    float fv1uShift = fShiftU;
    float fv1vShift = fShiftV;
    float fv2uShift = -fShiftU;
    float fv2vShift = fShiftV;
    float fv3uShift = -fShiftU;
    float fv3vShift = -fShiftV;
    float fv4uShift = fShiftU;
    float fv4vShift = -fShiftV;

    for (Int32 i = 0; i < fxLoop; i++)
    {
        if (bLeftView)
        {
            fU1Rand = 0.0f;
            fU2Rand = 0.0f;
            fV1Rand = 0.0f;
            fV2Rand = 0.0f;
            fv1vShift = 0.0f;
            fv2uShift = 0.0f;
            fv2vShift = 0.0f;
            fv3uShift = 0.0f;
            fv3vShift = 0.0f;
            fv4vShift = 0.0f;
        }
        if (bRightView)
        {
            fU1Rand = 0.0f;
            fU2Rand = 0.0f;
            fV1Rand = 0.0f;
            fV2Rand = 0.0f;
            fv1uShift = 0.0f;
            fv1vShift = 0.0f;
            fv2vShift = 0.0f;
            fv3vShift = 0.0f;
            fv4uShift = 0.0f;
            fv4vShift = 0.0f;
        }

        // the last v takes the u shake, as in the original
        DrawQuadSetUVs(ms_imf.fFrontBufferU1 + fv1uShift + fU1Rand, ms_imf.fFrontBufferV1 + fv1vShift + fV1Rand,
                       ms_imf.fFrontBufferU2 + fv2uShift - fU2Rand, ms_imf.fFrontBufferV1 + fv2vShift + fV1Rand,
                       ms_imf.fFrontBufferU2 + fv3uShift - fU2Rand, ms_imf.fFrontBufferV2 + fv3vShift - fV2Rand,
                       ms_imf.fFrontBufferU1 + fv4uShift + fU1Rand, ms_imf.fFrontBufferV2 + fv4vShift - fU2Rand);
#ifdef PLATFORM_3DS
        DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, 255, 255, 255, speedAlpha,
                 pRasterFrontBuffer);
#else
        DrawQuad(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight, 255, 255, 255, m_SpeedFXAlpha,
                 pRasterFrontBuffer);
#endif
        fv1uShift += fShiftU;
        fv1vShift += fShiftV;
        fv2uShift -= fShiftU;
        fv2vShift += fShiftV;
        fv3uShift -= fShiftU;
        fv3vShift -= fShiftV;
        fv4uShift += fShiftU;
        fv4vShift -= fShiftV;
    }

    DrawQuadSetDefaultUVs();
    ImmediateModeRenderStatesReStore();
}

void CPostEffects::FilterFX_StoreAndSetDayNightBalance()
{
    if (!m_bInCutscene)
    {
        fDayNightBalanceParamOld = cbrGetDayNightBalanceParam();
        cbrSetDayNightBalanceParam(m_VisionFXDayNightBalance);
    }
}

void CPostEffects::FilterFX_RestoreDayNightBalance()
{
    if (!m_bInCutscene)
        cbrSetDayNightBalanceParam(fDayNightBalanceParamOld);
}

bool CPostEffects::IsVisionFXActive()
{
    if (m_bInCutscene)
        return false;
    if (m_bNightVision || m_bInfraredVision)
        return true;
    return false;
}

void CPostEffects::SetFilterMainColour(RwRaster *pRaster, RwRGBA colour)
{
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERNEAREST);
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);

    RwIm2DVertexSetIntRGBA(&pe_vertex[0], colour.red, colour.green, colour.blue, colour.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[1], colour.red, colour.green, colour.blue, colour.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[2], colour.red, colour.green, colour.blue, colour.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[3], colour.red, colour.green, colour.blue, colour.alpha);

    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDDESTALPHA);
    RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, pe_vertex, PE_QUAD_NUM_VERTICES, pe_index, PE_QUAD_NUM_INDICES);

    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
}

#ifdef PLATFORM_3DS
static void BeginFilterQuads()
{
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
}

// Blend one colour over the whole screen without reading a copy of the frame.
static void DrawFilterQuad(RwBlendFunction source, RwBlendFunction destination, RwUInt8 red, RwUInt8 green,
                           RwUInt8 blue, RwUInt8 alpha)
{
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)source);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)destination);
    for (Int32 i = 0; i < PE_QUAD_NUM_VERTICES; i++)
        RwIm2DVertexSetIntRGBA(&pe_vertex[i], red, green, blue, alpha);
    RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, pe_vertex, PE_QUAD_NUM_VERTICES, pe_index, PE_QUAD_NUM_INDICES);
}

static void EndFilterQuads()
{
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
}

// The PlayStation 2 filter, without the slight blur of its second layer, which needs a copy of the frame.
void CPostEffects::ColourFilterPS2(RwRGBA col1, RwRGBA col2)
{
#ifdef GTASA_3DS_TEST_HARNESS
    PortPostEffectsNoteFilter(col1, col2);
#endif

    const PortPostPs2FilterParams filter = PortPostComputePs2Filter(col1.red, col1.green, col1.blue, col2.red,
                                                                    col2.green, col2.blue, col2.alpha);
    BeginFilterQuads();
    if (filter.drawDouble)
        DrawFilterQuad(rwBLENDDESTCOLOR, rwBLENDONE, filter.doubleR, filter.doubleG, filter.doubleB, 255);
    // Source times destination counted twice reaches a factor of 2 in one quad.
    DrawFilterQuad(rwBLENDDESTCOLOR, rwBLENDSRCCOLOR, filter.gainR, filter.gainG, filter.gainB, 255);
    EndFilterQuads();
}
#endif

void CPostEffects::ColourFilter(RwRGBA col1, RwRGBA col2)
{
#ifdef PLATFORM_3DS
#ifdef GTASA_3DS_TEST_HARNESS
    PortPostEffectsNoteFilter(col1, col2);
#endif

    // Adding the frame times a colour is what the copies of the frame do on PC, without a copy.
    const PortPostPcFilterParams filter = PortPostComputePcFilter(col1.red, col1.green, col1.blue, col1.alpha, col2.red,
                                                                  col2.green, col2.blue, col2.alpha);
    if (!filter.drawAdd)
        return;

    BeginFilterQuads();
    DrawFilterQuad(rwBLENDDESTCOLOR, rwBLENDONE, filter.addR, filter.addG, filter.addB, 255);
    if (filter.drawRaise)
        DrawFilterQuad(rwBLENDDESTCOLOR, rwBLENDONE, filter.raiseR, filter.raiseG, filter.raiseB, 255);
    EndFilterQuads();
#else
    if (GetPS2Visuals())
    {
        PS2ColourFilter(col1, col2);  // #5791
        return;
    }
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERNEAREST);
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);

    RwIm2DVertexSetIntRGBA(&pe_vertex[0], col1.red, col1.green, col1.blue, col1.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[1], col1.red, col1.green, col1.blue, col1.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[2], col1.red, col1.green, col1.blue, col1.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[3], col1.red, col1.green, col1.blue, col1.alpha);
    RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, pe_vertex, PE_QUAD_NUM_VERTICES, pe_index, PE_QUAD_NUM_INDICES);

    RwIm2DVertexSetIntRGBA(&pe_vertex[0], col2.red, col2.green, col2.blue, col2.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[1], col2.red, col2.green, col2.blue, col2.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[2], col2.red, col2.green, col2.blue, col2.alpha);
    RwIm2DVertexSetIntRGBA(&pe_vertex[3], col2.red, col2.green, col2.blue, col2.alpha);
    RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, pe_vertex, PE_QUAD_NUM_VERTICES, pe_index, PE_QUAD_NUM_INDICES);

    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
#endif
}

static time_t GrainClock()
{
#ifdef PLATFORM_3DS
    if (PortRepeatable())
        return 0;
#endif
    return time(NULL);
}

#ifdef PLATFORM_3DS
// Write film-grain noise directly into stored texels without RwRasterLock readback or conversion:
// - Mirrors gtasa_rand arithmetic using identical seeds and returns false if locking is required.
static bool GrainUpdateTexels(RwRaster *raster, Int32 &grainSeed)
{
    PortRasterTexels texels;
    if (!PortRasterTexelsGet(raster, &texels) || texels.width != GRAIN_RASTER_SIZE ||
        texels.height != GRAIN_RASTER_SIZE)
        return false;
    RwUInt16 gray[256];
    for (Int32 value = 0; value < 256; value++)
        gray[value] = PortRasterGrayTexel(texels, (RwUInt8)value);
    RwUInt16 columns[GRAIN_RASTER_SIZE];
    for (RwUInt32 x = 0; x < GRAIN_RASTER_SIZE; x++)
        columns[x] = (RwUInt16)PortRasterTexelColumn(x);
    RwUInt32 count = 0;
    if (PortRepeatable())
        grainSeed = 0;
    unsigned int seed = CTimer::GetCurrentTimeInMilleseconds();
    for (RwUInt32 y = 0; y < GRAIN_RASTER_SIZE; y++)
    {
        RwUInt16 *row = texels.texels + PortRasterTexelRow(texels, y);
        for (RwUInt32 x = 0; x < GRAIN_RASTER_SIZE; x++)
        {
            if (++count >= 100)
            {
                count = 0;
                grainSeed++;
                seed = (unsigned int)(GrainClock() + grainSeed + CTimer::GetTimeInMilliseconds());
            }
            // gtasa_rand's step; the low byte of its number
            seed = seed * 214013u + 2531011u;
            row[columns[x]] = gray[(seed >> 16) & 0xff];
        }
    }
    PortRasterTexelsWritten(raster);
    return true;
}
#endif

// The grain's own random numbers (#4427, detA): MSVC's rand() generator, the one PC's Grain used through srand and
// rand, so the noise is PC's number for number. PC reseeded the game's own rand() here, from the clock (time(NULL) and
// the real milliseconds), on every frame with grain: rain, night and infrared vision, a script's grain. Every random
// number the game took after such a frame followed the wall clock, so two runs with the same inputs played
// differently. The game's rand() is left alone now
static UInt32 grainRandSeed;
static Int32 GrainRand()
{
    grainRandSeed = grainRandSeed * 214013u + 2531011u;
    return (Int32)((grainRandSeed >> 16) & 0x7fff);
}
// PC's grain, where Android's is empty: m_pGrainRaster, refilled with noise when update is set, tiled over the screen
void CPostEffects::Grain(int32 strengthMask, bool update)
{
    static Int32 grainSeed;  // not Android's name: its Grain is empty

#ifdef PLATFORM_3DS
    if (update && GrainUpdateTexels(m_pGrainRaster, grainSeed))
        update = false;
#else
    if (GetPS2Visuals())
    {
        PS2Grain(strengthMask, update);  // #5791
        return;
    }
#endif
    if (update)
    {
#ifdef PLATFORM_3DS
        // Skip texture readback on lock because every texel byte is overwritten below.
        RwUInt8 *pPixels = RwRasterLock(m_pGrainRaster, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH);
#else
        RwUInt8 *pPixels = RwRasterLock(m_pGrainRaster, 0, rwRASTERLOCKWRITE);
#endif
        RwUInt32 count = 0;
#ifdef PLATFORM_3DS
        if (PortRepeatable())
            grainSeed = 0;
#endif
        grainRandSeed = (UInt32)(GrainClock() + CTimer::GetTimeInMilliseconds());  // PC's srand, at once replaced
        grainRandSeed = CTimer::GetCurrentTimeInMilleseconds();
        for (Int32 i = 0; i < GRAIN_RASTER_SIZE * GRAIN_RASTER_SIZE * GRAIN_PIXEL_BYTES; i += GRAIN_PIXEL_BYTES)
        {
            if (++count >= 100)
            {
                count = 0;
                grainSeed++;
                grainRandSeed = (UInt32)(GrainClock() + grainSeed + CTimer::GetTimeInMilliseconds());
            }
            pPixels[i] = pPixels[i + 1] = pPixels[i + 2] = pPixels[i + 3] = GrainRand();
        }
        RwRasterUnlock(m_pGrainRaster);
    }

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSWRAP);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);

    float scale = 1.5f;
    if (RsGlobal.screenWidth > DEFAULT_SCREEN_WIDTH)
        scale = SCALE_HUD_X(1.5f);
    float h = RsGlobal.screenHeight;
    float w = RsGlobal.screenWidth;
    float v = h / w * scale;
    DrawQuadSetUVs(0.0f, 0.0f, scale, 0.0f, scale, v, 0.0f, v);
    DrawQuad(0.0f, 0.0f, w, h, 255, 255, 255, strengthMask, m_pGrainRaster);
    DrawQuadSetDefaultUVs();
    ImmediateModeRenderStatesReStore();
}

void CPostEffects::UnderWaterRipple(RwRGBA col, float xoffset, float yoffset, int32 strength, float speed, float freq)
{
    Int32 r = col.red;
    Int32 g = col.green;
    Int32 b = col.blue;

#ifdef PLATFORM_3DS
    if (!s_frontBufferCopiedThisFrame)
        CaptureFrontBuffer(pRasterFrontBuffer);
    else
    {
        RwCameraEndUpdate(Scene.camera);
        RsCameraBeginUpdate(Scene.camera);
    }
#else
    RwCameraEndUpdate(Scene.camera);
    RsCameraBeginUpdate(Scene.camera);
#endif

    TempBufferVerticesStored = 0;
    TempBufferIndicesStored = 0;

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, pRasterFrontBuffer);

    RwInt32 y;
    float xofs, u, v;

    Int32 xCorrect = xoffset * 2.0f;

    for (y = 0; y < RwRasterGetHeight(pRasterFrontBuffer); y += yoffset)
    {
        // the clock's low 24 bits (#4956, CTimer::GetTimeInMillisecondsForPhase): late in the game the ripple went in
        // steps, and its rows' offsets in the sine were lost in the clock's (at 40 days: steps of 0.4 and 0.5 rad)
        xofs = xoffset * CMaths::Sin(CTimer::GetTimeInMillisecondsForPhase() * speed + y * freq);
        u = (xofs + xoffset) / RwRasterGetWidth(pRasterFrontBuffer);
        v = (float)y / RwRasterGetHeight(pRasterFrontBuffer);

        RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], u, 1.0f);
        RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], v, 1.0f);
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], y);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], RwIm2DGetNearScreenZ());
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));

        u = (xofs + RwRasterGetWidth(pRasterFrontBuffer) - xoffset) / RwRasterGetWidth(pRasterFrontBuffer);
        RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], u, 1.0f);
        RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], v, 1.0f);
        RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                               RwRasterGetWidth(pRasterFrontBuffer) + xCorrect);
        RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], y);
        RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RwIm2DGetNearScreenZ());
        RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                    1.0f / RwCameraGetNearClipPlane(Scene.camera));

        RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], r, g, b, 255);
        RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], r, g, b, 255);
        TempBufferVerticesStored += 2;
    }

    // the last row's offset isn't scaled by xoffset, as in the original
    xofs = CMaths::Sin(CTimer::GetTimeInMillisecondsForPhase() * speed + y * freq);

    u = (xofs + xoffset) / RwRasterGetWidth(pRasterFrontBuffer);
    v = (float)y / RwRasterGetHeight(pRasterFrontBuffer);

    RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored], u, 1.0f);
    RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored], v, 1.0f);
    RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored], 0.0f);
    RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored], y);
    RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored],
                                1.0f / RwCameraGetNearClipPlane(Scene.camera));

    u = (xofs + RwRasterGetWidth(pRasterFrontBuffer) - xoffset) / RwRasterGetWidth(pRasterFrontBuffer);
    RwIm2DVertexSetU(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], u, 1.0f);
    RwIm2DVertexSetV(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], v, 1.0f);
    RwIm2DVertexSetScreenX(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                           RwRasterGetWidth(pRasterFrontBuffer) + xCorrect);
    RwIm2DVertexSetScreenY(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], y);
    RwIm2DVertexSetScreenZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1],
                                1.0f / RwCameraGetNearClipPlane(Scene.camera));

    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored], r, g, b, 255);
    RwIm2DVertexSetIntRGBA(&TempVertexBuffer.m_2d[TempBufferVerticesStored + 1], r, g, b, 255);
    TempBufferVerticesStored += 2;

    if (TempBufferVerticesStored > 2)
        RwIm2DRenderPrimitive_BUGFIX(rwPRIMTYPETRISTRIP, TempVertexBuffer.m_2d, TempBufferVerticesStored);

    ImmediateModeRenderStatesReStore();
}


// ---- PS2 Visuals (#5791): the PlayStation 2's post effects ----
//
// The PS2's are GS packets (gtasa-ps2-matching's PostEffects.cpp), drawn into the frame it shows (the gallery raster)
// with the depth buffer as a scratch copy. Here they're RenderWare's 2D quads and blend states, which D3D9 and the
// ports' renderers (Vulkan, GL ES 2, Metal) all have. The GS takes a colour of 128 as 1.0 (MODULATE: texel x colour /
// 128; a blend's FIX / 128), so a PS2 colour c is a factor of c / 128 here, up to 2. Each effect that reads the frame
// reads it as the effects before it left it (the PS2 has no front buffer copy: "PostFX: effect chaining"), so it's
// copied again first (PS2CopyFrame), where PC's read the one copy CPostEffects::Render made at its start.

// the frame as it is into pRaster (Render's copy, made again)
void CPostEffects::PS2CopyFrame(RwRaster *pRaster)
{
#ifdef PLATFORM_3DS
    (void)pRaster;
#else
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSCLAMP);
    RwCameraEndUpdate(Scene.camera);
    RwRasterPushContext(pRaster);
    RwRasterRenderFast(RwCameraGetRaster(Scene.camera), 0, 0);
    RwRasterPopContext();
    RsCameraBeginUpdate(Scene.camera);
#endif
}

// the frame times each factor, with no blending of its own (the PS2's SetFilterMainColour: the frame drawn over itself
// modulated, alpha blending off): an untextured quad's colour times the frame, ZERO/SRCCOLOR up to 1.0 and
// DESTCOLOR/SRCCOLOR (twice the product) up to 2.0, again for what's left above that
void CPostEffects::PS2ScaleFrame(float red, float green, float blue)
{
#ifdef PLATFORM_3DS
    (void)red;
    (void)green;
    (void)blue;
#else
    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    for (Int32 pass = 0; pass < 8; pass++)
    {
        float r = MIN(red, 2.0f), g = MIN(green, 2.0f), b = MIN(blue, 2.0f);
        bool8 bDouble = r > 1.0f || g > 1.0f || b > 1.0f;
        float scale = bDouble ? 127.5f : 255.0f;
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)(bDouble ? rwBLENDDESTCOLOR : rwBLENDZERO));
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDSRCCOLOR);
        DrawQuad(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, (RwUInt8)MIN(r * scale + 0.5f, 255.0f),
                 (RwUInt8)MIN(g * scale + 0.5f, 255.0f), (RwUInt8)MIN(b * scale + 0.5f, 255.0f), 255, NULL);
        red = red > 2.0f ? red / 2.0f : 1.0f;
        green = green > 2.0f ? green / 2.0f : 1.0f;
        blue = blue > 2.0f ? blue / 2.0f : 1.0f;
        if (red <= 1.0f && green <= 1.0f && blue <= 1.0f)
            break;
    }
    ImmediateModeRenderStatesReStore();
#endif
}

// "PostFX: colour filter always on and blend maths". The PS2's (0x0051A1xx): the frame copied, then drawn back times
// col1 / 128 with blending off, then the copy times col2 / 128 added at col2.alpha / 128, sampled through stream.ini's
// offsets (8 16ths of a pixel each way: bilinear, half a pixel over, so a 2x2 average). col1's alpha isn't used, and
// timecycp.dat's alphas are as the file has them (CTimeCycle::LoadColourTables). PC's adds the frame times col1 x its
// alpha and col2 x its alpha to the frame (two additive passes of timecyc.dat's colours)
void CPostEffects::PS2ColourFilter(RwRGBA col1, RwRGBA col2)
{
#ifdef PLATFORM_3DS
    (void)col1;
    (void)col2;
#else
    PS2ScaleFrame(col1.red / 128.0f, col1.green / 128.0f, col1.blue / 128.0f);

    // the second pass's factors, which go above 1 (col2 255 at alpha 255 is nearly 4): in as many passes of at most 1
    float k[3] = {col2.red * col2.alpha / (128.0f * 128.0f), col2.green * col2.alpha / (128.0f * 128.0f),
                  col2.blue * col2.alpha / (128.0f * 128.0f)};
    float kMax = MAX(k[0], MAX(k[1], k[2]));
    if (kMax <= 0.0f)
        return;
    Int32 passes = (Int32)kMax;
    if (passes < kMax)
        passes++;

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
    // the copy's pixel centres (as pe_vertex's UVs have them) moved by the offsets: the left's at the left edge to the
    // right's at the right edge, as the PS2's 32-pixel strips go from one to the other, and the top's to the bottom's
    float left = 0.5f + PS2_STREAM_INI_COLOUR_OFFSET / 16.0f;
    float right = 0.5f + PS2_STREAM_INI_COLOUR_OFFSET / 16.0f;
    float top = 0.5f + PS2_STREAM_INI_COLOUR_OFFSET / 16.0f;
    float bottom = 0.5f + PS2_STREAM_INI_COLOUR_OFFSET / 16.0f;
    DrawQuadSetPixelUVs(left, top, SCREEN_WIDTH + right, top, SCREEN_WIDTH + right, SCREEN_HEIGHT + bottom, left,
                        SCREEN_HEIGHT + bottom);
    for (Int32 i = 0; i < passes; i++)
        DrawQuad(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, (RwUInt8)MIN(k[0] / passes * 255.0f + 0.5f, 255.0f),
                 (RwUInt8)MIN(k[1] / passes * 255.0f + 0.5f, 255.0f),
                 (RwUInt8)MIN(k[2] / passes * 255.0f + 0.5f, 255.0f), 255, pRasterFrontBuffer);
    DrawQuadSetDefaultUVs();
    ImmediateModeRenderStatesReStore();
#endif
}

// "PostFX: night vision tint". The PS2's: the switch-on flash's passes each add the frame (as it is: each pass sees
// the last) times 8/255 to itself, then the frame times m_NightVisionMainCol / 128 (0, 130, 0: red and blue gone,
// green 1.02), blending off. PC's flash adds its one copy of the frame, and its tint multiplies by a fixed (32, 255,
// 32) whatever the colour
void CPostEffects::PS2NightVision(RwRGBA colour)
{
#ifdef PLATFORM_3DS
    (void)colour;
#else
    if (m_fNightVisionSwitchOnFXCount > 0.0f)
    {
        m_fNightVisionSwitchOnFXCount -= CTimer::GetTimeStep();
        if (m_fNightVisionSwitchOnFXCount <= 0.0f)
            m_fNightVisionSwitchOnFXCount = 0.0f;

        Int32 fxLoop = m_fNightVisionSwitchOnFXCount;
        if (fxLoop > 0)
        {
            float gain = (float)pow(1.0 + 8.0 / 255.0, fxLoop);
            PS2ScaleFrame(gain, gain, gain);
        }
    }
    PS2ScaleFrame(colour.red / 128.0f, colour.green / 128.0f, colour.blue / 128.0f);
#endif
}

// "PostFX: infrared passes". The PS2's: 4 passes adding the frame tinted by m_InfraredVisionCol (110, 40, 60) to
// itself, each moved m_fInfraredVisionFilterRadius (0.003 of the screen, 2 by 1.3 of its pixels) diagonally, a
// different corner each time, and each seeing the last; then the frame times m_InfraredVisionMainCol / 128 (100, 0,
// 200), blending off. PC's grows 4 quads of its one copy, multiplies by (255, 64, 255), then adds the main colour at
// the frame's alpha
void CPostEffects::PS2InfraredVision(RwRGBA colour, RwRGBA colourMain)
{
#ifdef PLATFORM_3DS
    (void)colour;
    (void)colourMain;
#else
    static const float shiftU[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
    static const float shiftV[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
    float u = m_fInfraredVisionFilterRadius * SCREEN_WIDTH;
    float v = m_fInfraredVisionFilterRadius * SCREEN_HEIGHT;

    for (Int32 i = 0; i < 4; i++)
    {
        PS2CopyFrame(pRasterFrontBuffer);
        ImmediateModeRenderStatesStore();
        ImmediateModeRenderStatesSet();
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
        float du = 0.5f + shiftU[i] * u, dv = 0.5f + shiftV[i] * v;
        DrawQuadSetPixelUVs(du, dv, SCREEN_WIDTH + du, dv, SCREEN_WIDTH + du, SCREEN_HEIGHT + dv, du,
                            SCREEN_HEIGHT + dv);
        DrawQuad(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, colour.red, colour.green, colour.blue, 255,
                 pRasterFrontBuffer);
        DrawQuadSetDefaultUVs();
        ImmediateModeRenderStatesReStore();
    }
    PS2ScaleFrame(colourMain.red / 128.0f, colourMain.green / 128.0f, colourMain.blue / 128.0f);
#endif
}

// "PostFX: grain strength", "grain texture size and tiling" and "grain blend". The PS2's (0x0051A9xx): new noise
// only in the texture's alpha, VU0's random numbers and strengthMask (a bit mask: 16 gives 0 or 16), and the frame
// times 1 + that alpha / 128 (the GS blend Cd x As + Cd), so the speckles only brighten; 64x64, 5 by 7 times over the
// screen. Here the noise doubled is the texel's colour and the blend DESTCOLOR/ONE: the frame times 1 + 2 x noise /
// 255. New noise at most once a PS2 frame (PS2_FRAME_MS) for a mask, so it flickers at the PS2's 25 a second. PC's
// fills all four bytes with new noise every frame and blends a 256x256 texture over the frame at the strength's alpha
// (towards a random grey)
void CPostEffects::PS2Grain(int32 strengthMask, bool update)
{
#ifdef PLATFORM_3DS
    (void)strengthMask;
    (void)update;
#else
    static int32 noiseMask = -1;
    static UInt32 noiseTime;

    if (!ps2GrainRaster)
    {
        ps2GrainRaster = RwRasterCreate(PS2_GRAIN_RASTER_SIZE, PS2_GRAIN_RASTER_SIZE, GRAIN_RASTER_DEPTH,
                                        rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
        noiseMask = -1;
    }
    if (!ps2GrainRaster)
        return;

    if (update && (strengthMask != noiseMask || CTimer::GetTimeInMilliseconds() - noiseTime >= PS2_FRAME_MS))
    {
        RwUInt8 *pPixels = RwRasterLock(ps2GrainRaster, 0, rwRASTERLOCKWRITE);
        if (pPixels)
        {
            for (Int32 i = 0; i < PS2_GRAIN_RASTER_SIZE * PS2_GRAIN_RASTER_SIZE * GRAIN_PIXEL_BYTES;
                 i += GRAIN_PIXEL_BYTES)
            {
                Int32 noise = (GrainRand() & strengthMask) * 2;
                pPixels[i] = pPixels[i + 1] = pPixels[i + 2] = (RwUInt8)MIN(noise, 255);
                pPixels[i + 3] = 255;
            }
            RwRasterUnlock(ps2GrainRaster);
        }
        noiseMask = strengthMask;
        noiseTime = CTimer::GetTimeInMilliseconds();
    }

    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSWRAP);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDDESTCOLOR);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
    float u = 0.5f / PS2_GRAIN_RASTER_SIZE;
    DrawQuadSetUVs(u, u, PS2_GRAIN_REPEATS_X + u, u, PS2_GRAIN_REPEATS_X + u, PS2_GRAIN_REPEATS_Y + u, u,
                   PS2_GRAIN_REPEATS_Y + u);
    DrawQuad(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 255, 255, 255, 255, ps2GrainRaster);
    DrawQuadSetDefaultUVs();
    ImmediateModeRenderStatesReStore();
#endif
}

// "PostFX: speed blur alpha" and "speed blur geometry". The PS2's (0x00519Dxx): the frame copied, then drawn back over
// itself fxLoop times at m_SpeedFXAlpha 48 (PC's 36), in whole pixels of 640x448: looking ahead, as 20 strips 32 wide,
// each pass's stretched down from shift more pixels at the top and bottom (none sideways), with its own shake of
// -speedFXShake to speedFXShake pixels at each corner (the edge strips' not past the screen's sides); looking left or
// right, one quad stretched sideways from the side looked to. The shake's numbers are new once a PS2 frame. PC's
// zooms both ways by shift/400 of the screen a pass, with one shake of 0 to speedFXShake/250 of it for every pass
void CPostEffects::PS2SpeedFX(float speed)
{
#ifdef PLATFORM_3DS
    (void)speed;
#else
    static Int32 shakes[NUM_FX_SPEED_VARS][4];  // the passes' corner shakes (fU1Rand, fV1Rand, fU2Rand, fV2Rand)
    static Int32 shakeRange = -1;
    static UInt32 shakeTime;

    bool8 bDrawFXAsStrips = true;
    bool8 bLeftView = false;
    bool8 bRightView = false;
    if (TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking == LOOKING_LEFT)
    {
        bLeftView = true;
        bDrawFXAsStrips = false;
    }
    if (TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking == LOOKING_RIGHT)
    {
        bRightView = true;
        bDrawFXAsStrips = false;
    }
    Int32 numStrips = bDrawFXAsStrips ? 20 : 1;
    float stripWidth = PS2_SCREEN_WIDTH / numStrips;

    Int32 fxLoop = 0, shift = 0, speedFXShake = 0;
    for (int i = NUM_FX_SPEED_VARS - 1; i >= 0; i--)
    {
        if (speed >= FX_SPEED_VARS[i].fSpeedThreshHold)
        {
            fxLoop = FX_SPEED_VARS[i].nLoops;
            shift = FX_SPEED_VARS[i].nShift;
            speedFXShake = FX_SPEED_VARS[i].nShake;
            break;
        }
    }
    if (bLeftView || bRightView)
    {
        shift = shift / 2;
        speedFXShake = 0;
    }
    if (fxLoop <= 0)
        return;
    if (fxLoop > NUM_FX_SPEED_VARS)
        fxLoop = NUM_FX_SPEED_VARS;

    if (speedFXShake != shakeRange || CTimer::GetTimeInMilliseconds() - shakeTime >= PS2_FRAME_MS)
    {
        for (Int32 i = 0; i < NUM_FX_SPEED_VARS; i++)
            for (Int32 j = 0; j < 4; j++)
                shakes[i][j] = speedFXShake > 0 ? CGeneral::GetRandomNumberInRange(-speedFXShake, speedFXShake) : 0;
        shakeRange = speedFXShake;
        shakeTime = CTimer::GetTimeInMilliseconds();
    }

    PS2CopyFrame(pRasterFrontBuffer);
    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);

    // the PS2's pixels to the screen's, and to the copy's pixel centres (half a pixel in, as pe_vertex's UVs)
    float sx = SCREEN_WIDTH / PS2_SCREEN_WIDTH;
    float sy = SCREEN_HEIGHT / PS2_SCREEN_HEIGHT;
    Int32 fv1uShift = shift, fv2uShift = shift, fv1vShift = shift, fv2vShift = shift;
    for (Int32 i = 0; i < fxLoop; i++)
    {
        Int32 fU1Rand = shakes[i][0], fV1Rand = shakes[i][1], fU2Rand = shakes[i][2], fV2Rand = shakes[i][3];
        if (bLeftView)
        {
            fv1uShift = 0;
            fU1Rand = fU2Rand = 0;
            fv1vShift = fv2vShift = 0;
            fV1Rand = fV2Rand = 0;
        }
        if (bRightView)
        {
            fU1Rand = fU2Rand = 0;
            fv2uShift = 0;
            fv1vShift = fv2vShift = 0;
            fV1Rand = fV2Rand = 0;
        }

        for (Int32 j = 0; j < numStrips; j++)
        {
            float x = j * stripWidth;
            float u1, u2;
            if (!bDrawFXAsStrips)
            {
                u1 = fU1Rand + fv1uShift;
                u2 = fU2Rand + (PS2_SCREEN_WIDTH - fv2uShift);
            }
            else
            {
                u1 = x + (j == 0 ? MAX(fU1Rand, 0) : fU1Rand);
                u2 = x + stripWidth + (j == numStrips - 1 ? MIN(fU2Rand, 0) : fU2Rand);
            }
            float v1 = fV1Rand + fv1vShift;
            float v2 = fV2Rand + (PS2_SCREEN_HEIGHT - fv2vShift);
            u1 = u1 * sx + 0.5f;
            u2 = u2 * sx + 0.5f;
            v1 = v1 * sy + 0.5f;
            v2 = v2 * sy + 0.5f;
            DrawQuadSetPixelUVs(u1, v1, u2, v1, u2, v2, u1, v2);
            DrawQuad(x * sx, 0.0f, stripWidth * sx, SCREEN_HEIGHT, 255, 255, 255, PS2_SPEED_FX_ALPHA,
                     pRasterFrontBuffer);
        }
        fv1uShift += shift;
        fv1vShift += shift;
        fv2uShift += shift;
        fv2vShift += shift;
    }

    DrawQuadSetDefaultUVs();
    ImmediateModeRenderStatesReStore();
#endif
}

// "PostFX: radiosity / darkness glow". The PS2's (0x00518Bxx): the frame copied, halved filterPasses times (bilinear,
// m_RadiosityFilterUCorrection's 2 pixels in), its bright part kept, 2 x itself - intensityLimit (clamped at 0 and 1:
// the GS's (Cd - Cs) x 128/128 + Cd with COLCLAMP), and that scaled back up and added to the frame renderPasses
// times at intensity / 256. PC's draws its one copy into a 50% blend of the limit's grey with black vertices: no
// bright part, no glow. Here the back buffer is the scratch the halvings are drawn in (each copied into
// ps2ScratchRaster for the next), the bright part is made in it by blend states (2 x (Cd - limit/2): the frame
// inverted, limit/2 added, inverted again and doubled; the frame's clamps at 0 and 1 are the GS's), and the frame
// is drawn back from Render's copy before the glow goes over it. The PS2 turns it on in its stream.ini (pe_bRadiosity
// 1): with PS2 Visuals it's always on, with timecycp.dat's limits (HighLightMinIntensity), as the darkness filter's
void CPostEffects::PS2Radiosity(Int32 intensityLimit, Int32 filterPasses, Int32 renderPasses, Int32 intensity)
{
#ifdef PLATFORM_3DS
    (void)intensityLimit;
    (void)filterPasses;
    (void)renderPasses;
    (void)intensity;
#else
    if (!pRasterFrontBuffer)
        return;
    if (ps2ScratchRaster && (RwRasterGetWidth(ps2ScratchRaster) != RwRasterGetWidth(pRasterFrontBuffer) ||
                             RwRasterGetHeight(ps2ScratchRaster) != RwRasterGetHeight(pRasterFrontBuffer)))
    {
        RwRasterDestroy(ps2ScratchRaster);
        ps2ScratchRaster = NULL;
    }
    if (!ps2ScratchRaster)
    {
        RwRect rect = {0, 0, RwRasterGetWidth(pRasterFrontBuffer), RwRasterGetHeight(pRasterFrontBuffer)};
        ps2ScratchRaster = RasterCreatePostEffects(rect);
        if (!ps2ScratchRaster)
            return;
    }

    PS2CopyFrame(pRasterFrontBuffer);  // the frame, drawn back below
    float sizeX = SCREEN_WIDTH, sizeY = SCREEN_HEIGHT;
    float onePixelX = SCREEN_WIDTH / PS2_SCREEN_WIDTH, onePixelY = SCREEN_HEIGHT / PS2_SCREEN_HEIGHT;
    RwRaster *pFrom = pRasterFrontBuffer;

    ImmediateModeRenderStatesStore();
    if (filterPasses > 0)
    {
        float u = m_RadiosityFilterUCorrection * onePixelX + 0.5f;
        float v = m_RadiosityFilterVCorrection * onePixelY + 0.5f;
        for (Int32 i = 0; i < filterPasses; i++)
        {
            float lastX = sizeX, lastY = sizeY;
            sizeX /= 2.0f;
            sizeY /= 2.0f;
            ImmediateModeRenderStatesSet();  // again after each copy's camera update
            RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
            RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
            DrawQuadSetPixelUVs(u, v, lastX + 0.5f, v, lastX + 0.5f, lastY + 0.5f, u, lastY + 0.5f);
            DrawQuad(0.0f, 0.0f, sizeX + onePixelX, sizeY + onePixelY, 255, 255, 255, 255, pFrom);
            PS2CopyFrame(ps2ScratchRaster);
            pFrom = ps2ScratchRaster;
        }
        DrawQuadSetDefaultUVs();
    }

    // the bright part, in the back buffer's corner the halvings left (the whole frame with none)
    ImmediateModeRenderStatesSet();
    float brightX = sizeX + onePixelX, brightY = sizeY + onePixelY;
    RwUInt8 halfLimit = (RwUInt8)((MIN(MAX(intensityLimit, 0), 255) + 1) / 2);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDINVDESTCOLOR);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
    DrawQuad(0.0f, 0.0f, brightX, brightY, 255, 255, 255, 255, NULL);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
    DrawQuad(0.0f, 0.0f, brightX, brightY, halfLimit, halfLimit, halfLimit, 255, NULL);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDINVDESTCOLOR);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
    DrawQuad(0.0f, 0.0f, brightX, brightY, 255, 255, 255, 255, NULL);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDDESTCOLOR);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
    DrawQuad(0.0f, 0.0f, brightX, brightY, 255, 255, 255, 255, NULL);
    PS2CopyFrame(ps2ScratchRaster);

    // the frame back, then the glow over it
    ImmediateModeRenderStatesSet();
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
    DrawQuadSetPixelUVs(0.5f, 0.5f, SCREEN_WIDTH + 0.5f, 0.5f, SCREEN_WIDTH + 0.5f, SCREEN_HEIGHT + 0.5f, 0.5f,
                        SCREEN_HEIGHT + 0.5f);
    DrawQuad(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 255, 255, 255, 255, pRasterFrontBuffer);
    if (renderPasses > 0)
    {
        if (m_bRadiosityLinearFilter)
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
        if (m_bRadiosityDebug)
        {
            RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
            RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
        }
        else
        {
            RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
            RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
        }
        DrawQuadSetPixelUVs(0.5f, 0.5f, sizeX + 0.5f, 0.5f, sizeX + 0.5f, sizeY + 0.5f, 0.5f, sizeY + 0.5f);
        RwUInt8 alpha = m_bRadiosityDebug ? 255 : (RwUInt8)MIN(MAX(intensity, 0), 255);
        for (Int32 i = 0; i < renderPasses; i++)
            DrawQuad(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 255, 255, 255, alpha, ps2ScratchRaster);
    }
    DrawQuadSetDefaultUVs();
    ImmediateModeRenderStatesReStore();
#endif
}

// "PostFX: CCTV scanlines". The PS2's (0x0051896C): untextured lines 2 pixels of 448 high, 2 apart (112 of them),
// m_CCTVcol (black) blended in at its alpha / 2 of 128 (a quarter). PC's draws them opaque, as its front buffer
// textured with black, SCALE_HUD_Y(2) high
void CPostEffects::PS2CCTV()
{
#ifndef PLATFORM_3DS
    float lineHeight = 2.0f * SCREEN_HEIGHT / PS2_SCREEN_HEIGHT;
    Int32 numLines = (Int32)(PS2_SCREEN_HEIGHT / 4.0f);
    ImmediateModeRenderStatesStore();
    ImmediateModeRenderStatesSet();
    for (Int32 i = 0; i < numLines; i++)
        DrawQuad(0.0f, i * lineHeight * 2.0f, SCREEN_WIDTH, lineHeight, m_CCTVcol.red, m_CCTVcol.green,
                 m_CCTVcol.blue, m_CCTVcol.alpha, NULL);
    ImmediateModeRenderStatesReStore();
#endif
}
