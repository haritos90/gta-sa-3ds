// Console rules the emulator does not enforce:
// - shaders write each output once, whole
// - FlushForGpu before the GPU reads a buffer
// - BindTexture never binds NULL on any unit
#include "render_internal_3ds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "platform/platform.h"
#include "command_parts_3ds.h"
#include "ctru_abi_3ds.h"
#include "diagnostics_3ds.h"
#include "diagnostics_screen_3ds.h"
#include "draw_passes_3ds.h"
#include "fx_fill_3ds.h"
#include "im2d_prim_3ds.h"
#include "paths_3ds.h"
#include "ped_shading_3ds.h"
#include "pipeline_3ds.h"
#include "render_hardening_3ds.h"
#include "render_stage_3ds.h"
#include "skin_3ds.h"
#include "skin_jobs_3ds.h"
#include "skin_palette_3ds.h"
#include "vertex_path_3ds.h"
#include "vfx_settings_3ds.h"
#include "view_aspect_3ds.h"
#include "visibility_3ds.h"
#include "water_tuning_3ds.h"
#include "skeleton/skeleton.h"

using namespace Render3ds;

namespace Render3ds {

// Exact lookup table for byte-to-unit-float color conversions without division.
extern const float BYTE_TO_FLOAT[256] = {
    0.0f / 255.0f,   1.0f / 255.0f,   2.0f / 255.0f,   3.0f / 255.0f,   4.0f / 255.0f,   5.0f / 255.0f,
    6.0f / 255.0f,   7.0f / 255.0f,   8.0f / 255.0f,   9.0f / 255.0f,   10.0f / 255.0f,  11.0f / 255.0f,
    12.0f / 255.0f,  13.0f / 255.0f,  14.0f / 255.0f,  15.0f / 255.0f,  16.0f / 255.0f,  17.0f / 255.0f,
    18.0f / 255.0f,  19.0f / 255.0f,  20.0f / 255.0f,  21.0f / 255.0f,  22.0f / 255.0f,  23.0f / 255.0f,
    24.0f / 255.0f,  25.0f / 255.0f,  26.0f / 255.0f,  27.0f / 255.0f,  28.0f / 255.0f,  29.0f / 255.0f,
    30.0f / 255.0f,  31.0f / 255.0f,  32.0f / 255.0f,  33.0f / 255.0f,  34.0f / 255.0f,  35.0f / 255.0f,
    36.0f / 255.0f,  37.0f / 255.0f,  38.0f / 255.0f,  39.0f / 255.0f,  40.0f / 255.0f,  41.0f / 255.0f,
    42.0f / 255.0f,  43.0f / 255.0f,  44.0f / 255.0f,  45.0f / 255.0f,  46.0f / 255.0f,  47.0f / 255.0f,
    48.0f / 255.0f,  49.0f / 255.0f,  50.0f / 255.0f,  51.0f / 255.0f,  52.0f / 255.0f,  53.0f / 255.0f,
    54.0f / 255.0f,  55.0f / 255.0f,  56.0f / 255.0f,  57.0f / 255.0f,  58.0f / 255.0f,  59.0f / 255.0f,
    60.0f / 255.0f,  61.0f / 255.0f,  62.0f / 255.0f,  63.0f / 255.0f,  64.0f / 255.0f,  65.0f / 255.0f,
    66.0f / 255.0f,  67.0f / 255.0f,  68.0f / 255.0f,  69.0f / 255.0f,  70.0f / 255.0f,  71.0f / 255.0f,
    72.0f / 255.0f,  73.0f / 255.0f,  74.0f / 255.0f,  75.0f / 255.0f,  76.0f / 255.0f,  77.0f / 255.0f,
    78.0f / 255.0f,  79.0f / 255.0f,  80.0f / 255.0f,  81.0f / 255.0f,  82.0f / 255.0f,  83.0f / 255.0f,
    84.0f / 255.0f,  85.0f / 255.0f,  86.0f / 255.0f,  87.0f / 255.0f,  88.0f / 255.0f,  89.0f / 255.0f,
    90.0f / 255.0f,  91.0f / 255.0f,  92.0f / 255.0f,  93.0f / 255.0f,  94.0f / 255.0f,  95.0f / 255.0f,
    96.0f / 255.0f,  97.0f / 255.0f,  98.0f / 255.0f,  99.0f / 255.0f,  100.0f / 255.0f, 101.0f / 255.0f,
    102.0f / 255.0f, 103.0f / 255.0f, 104.0f / 255.0f, 105.0f / 255.0f, 106.0f / 255.0f, 107.0f / 255.0f,
    108.0f / 255.0f, 109.0f / 255.0f, 110.0f / 255.0f, 111.0f / 255.0f, 112.0f / 255.0f, 113.0f / 255.0f,
    114.0f / 255.0f, 115.0f / 255.0f, 116.0f / 255.0f, 117.0f / 255.0f, 118.0f / 255.0f, 119.0f / 255.0f,
    120.0f / 255.0f, 121.0f / 255.0f, 122.0f / 255.0f, 123.0f / 255.0f, 124.0f / 255.0f, 125.0f / 255.0f,
    126.0f / 255.0f, 127.0f / 255.0f, 128.0f / 255.0f, 129.0f / 255.0f, 130.0f / 255.0f, 131.0f / 255.0f,
    132.0f / 255.0f, 133.0f / 255.0f, 134.0f / 255.0f, 135.0f / 255.0f, 136.0f / 255.0f, 137.0f / 255.0f,
    138.0f / 255.0f, 139.0f / 255.0f, 140.0f / 255.0f, 141.0f / 255.0f, 142.0f / 255.0f, 143.0f / 255.0f,
    144.0f / 255.0f, 145.0f / 255.0f, 146.0f / 255.0f, 147.0f / 255.0f, 148.0f / 255.0f, 149.0f / 255.0f,
    150.0f / 255.0f, 151.0f / 255.0f, 152.0f / 255.0f, 153.0f / 255.0f, 154.0f / 255.0f, 155.0f / 255.0f,
    156.0f / 255.0f, 157.0f / 255.0f, 158.0f / 255.0f, 159.0f / 255.0f, 160.0f / 255.0f, 161.0f / 255.0f,
    162.0f / 255.0f, 163.0f / 255.0f, 164.0f / 255.0f, 165.0f / 255.0f, 166.0f / 255.0f, 167.0f / 255.0f,
    168.0f / 255.0f, 169.0f / 255.0f, 170.0f / 255.0f, 171.0f / 255.0f, 172.0f / 255.0f, 173.0f / 255.0f,
    174.0f / 255.0f, 175.0f / 255.0f, 176.0f / 255.0f, 177.0f / 255.0f, 178.0f / 255.0f, 179.0f / 255.0f,
    180.0f / 255.0f, 181.0f / 255.0f, 182.0f / 255.0f, 183.0f / 255.0f, 184.0f / 255.0f, 185.0f / 255.0f,
    186.0f / 255.0f, 187.0f / 255.0f, 188.0f / 255.0f, 189.0f / 255.0f, 190.0f / 255.0f, 191.0f / 255.0f,
    192.0f / 255.0f, 193.0f / 255.0f, 194.0f / 255.0f, 195.0f / 255.0f, 196.0f / 255.0f, 197.0f / 255.0f,
    198.0f / 255.0f, 199.0f / 255.0f, 200.0f / 255.0f, 201.0f / 255.0f, 202.0f / 255.0f, 203.0f / 255.0f,
    204.0f / 255.0f, 205.0f / 255.0f, 206.0f / 255.0f, 207.0f / 255.0f, 208.0f / 255.0f, 209.0f / 255.0f,
    210.0f / 255.0f, 211.0f / 255.0f, 212.0f / 255.0f, 213.0f / 255.0f, 214.0f / 255.0f, 215.0f / 255.0f,
    216.0f / 255.0f, 217.0f / 255.0f, 218.0f / 255.0f, 219.0f / 255.0f, 220.0f / 255.0f, 221.0f / 255.0f,
    222.0f / 255.0f, 223.0f / 255.0f, 224.0f / 255.0f, 225.0f / 255.0f, 226.0f / 255.0f, 227.0f / 255.0f,
    228.0f / 255.0f, 229.0f / 255.0f, 230.0f / 255.0f, 231.0f / 255.0f, 232.0f / 255.0f, 233.0f / 255.0f,
    234.0f / 255.0f, 235.0f / 255.0f, 236.0f / 255.0f, 237.0f / 255.0f, 238.0f / 255.0f, 239.0f / 255.0f,
    240.0f / 255.0f, 241.0f / 255.0f, 242.0f / 255.0f, 243.0f / 255.0f, 244.0f / 255.0f, 245.0f / 255.0f,
    246.0f / 255.0f, 247.0f / 255.0f, 248.0f / 255.0f, 249.0f / 255.0f, 250.0f / 255.0f, 251.0f / 255.0f,
    252.0f / 255.0f, 253.0f / 255.0f, 254.0f / 255.0f, 255.0f / 255.0f,
};

#ifdef GTASA_3DS_TEST_HARNESS
// Bytes of the first n PortWorldVertex fields
extern const u32 FIELD_BYTES[6] = {0, 12, 16, 24, 28, 32};
const VertexPathSwitches VERTEX_PATH_START = {5, 0, false, false, 16, false, 0, false, 100, true};
#endif

// Per-frame Im3D and grass vertices and indices sized with headroom above dense-scene peaks.
const size_t TRANSIENT_BYTES = 11 * 256 * 1024;

DVLB_s *im2dDvlb;
shaderProgram_s im2dProgram;
shaderProgram_s worldProgram;
PortDirectShaderDesc im2dDirectDesc;
bool im2dDirectDescReady;
PortDirectShaderDesc worldDirectDesc;
bool worldDirectDescReady;
int im2dDepthParamsUniform = -1;
#ifdef GTASA_3DS_TEST_HARNESS
// Optional grass vertex shader, ready only when its entry and uniform load
shaderProgram_s grassProgram;
bool grassProgramReady;
int grassBendUniform = -1;
// Selects the per-draw row world shader variant at graphics startup
bool worldApartRequested;
// Optional diagnostic shader variants assembled in test_shaders.shbin.
DVLB_s *testDvlb;
shaderProgram_s worldApartProgram;
shaderProgram_s worldShortProgram;
bool worldVariantReady[3];
#endif
shaderProgram_s pedProgram;
bool pedProgramReady;
bool pedLightReady;
shaderProgram_s skinWorldProgram;
shaderProgram_s skinPedProgram;
bool skinWorldProgramReady;
bool skinPedProgramReady;
SkinUniforms skinUniforms;
WorldUniforms worldUniforms;
int projectionUniform;
RwUInt8 *transientBuffer;
RwUInt16 *im2dFanIndices;
RwUInt16 *im2dStripIndices;
// Transient ring capacity in bytes, overridable at startup before allocation
size_t transientBytes = TRANSIENT_BYTES;
// Monotonic frame counter exposed via PortRenderFrameSerial for per-frame buffer reuse
RwUInt32 frameSerial;
size_t transientUsed;
C3D_Mtx im2dProjection;
float im2dProjectionLeft = 0.0f;
float im2dProjectionRight = DISPLAY_WIDTH;
bool im2dProjectionOffscreen;
size_t largestMesh;
size_t frameMeshBytes;
size_t frameMeshPeak;
unsigned long rejectedTotal;
// Count of 2D draws that fell back after transient ring exhaustion
unsigned long im2dRingRefused;
#ifdef GTASA_3DS_TEST_HARNESS
CompareState compare;
CommandChecksum commandChecksum;
GpuCostSwitches gpuCost = {0, 1000, 0, 0, 0, false};
VertexPathSwitches vpath = VERTEX_PATH_START;
#endif
CommandParts parts = {false, false, false, 0, 0, 0, 0, false, true, false, 0};
int debugDrawCount;
RwRGBA debugClearColor;
RwInt32 debugClearMode;

RenderContext mainContext = {
    {&gpuCmdBuf, &gpuCmdBufOffset, &gpuCmdBufSize, GX_RESERVED_WORDS, NULL, NULL, false},
    -1.0f,
    C3D_FVUnif[GPU_VERTEX_SHADER],
    &C3D_BoolUnifs[GPU_VERTEX_SHADER],
    C3D_IVUnif[GPU_VERTEX_SHADER],
    true,
};

}  // namespace Render3ds

namespace {

// Three immediate attributes, four words each
const u32 GX_WORDS_PER_VERTEX = 12;
// World draw: state, uniforms and DrawElements
const u32 GX_WORDS_PER_WORLD_DRAW = 512;
// Skin draw: state, lighting, 24-bone palette (72 vec4s), and DrawElements
const u32 GX_WORDS_PER_SKIN_DRAW = 768;
const u64 SCENE_REPORT_TICKS = 10ULL * SYSCLOCK_ARM11;
const int PORT_SKIN_MAX_DIRECTIONALS = 5;
const int VERTEX_LAYOUT_SKIN = -1;
const int PED_MAX_LIGHTS = 4;
const int PED_MAX_LOCAL_LIGHTS = 2;
// Split first command part after 48 draws, then every 192 up to 6
const unsigned PARTS_FIRST_DRAWS = 48;
const unsigned PARTS_STEP_DRAWS = 192;
const int PARTS_MAX = 6;
// Limit mid-frame command splits in stereo 3D so right-eye replay avoids excessive tile flushes.
const int STEREO_PARTS_MAX = 2;
// GX queue entries kept free for the frame end
// - final list, display transfer, two spare
const int PARTS_QUEUE_RESERVE = 4;
// Minimum buffered command words (4 KiB) required before emitting a tail split
const u32 PARTS_TAIL_MIN_WORDS = 1024;
#ifdef GTASA_3DS_TEST_HARNESS
// The fill colour: white at alpha 16
const RwUInt32 FILL_COLOUR = 0x10ffffff;
#endif
// BufInfo_Init's base: buffer offsets count from it
const u32 BUFFER_BASE = 0x18000000;
// World buffer: stride 32, 5 attributes, loaders 0-4
const u32 WORLD_BUFFER_PERMUTATION = 0x43210;
const u32 WORLD_BUFFER_CONFIG = (sizeof(PortWorldVertex) << 16) | (5u << 28);
const u32 IM2D_BUFFER_PERMUTATION = (u32)PORT_IM2D_BUFFER_PERMUTATION;
const u32 IM2D_BUFFER_CONFIG =
    ((u32)PORT_IM2D_VERTEX_BYTES << 16) | ((u32)PORT_IM2D_BUFFER_COMPONENTS << 28);
const u32 SKIN_BUFFER_PERMUTATION = 0x43210u;
const u32 SKIN_BUFFER_CONFIG = ((u32)sizeof(PortSkinGpuVertex) << 16) | (5u << 28);
const unsigned TEX_PARAM_CACHE_MASK = 255u;
const int DEBUG_DRAWS = 96;

// Constant register base for wheel-set matrices following normalMatrix:
// - omitted from MarkWorldUniforms because each set draw writes it fresh
// - no other shader program shares these constant register slots
int wheelRowsUniform = -1;
int im2dProjectionOffscreenW;
int im2dProjectionOffscreenH;
#ifdef GTASA_3DS_TEST_HARNESS
// The compare alternates Im2D paths, not world ones
bool compareIm2D;
// The compare alternates parts, not world paths
bool compareParts;
#endif

struct PedLightCache {
    bool valid;
    unsigned viewSerial;
    unsigned lightsSerial;
    u32 colorRgb;
    float surfaceAmbient;
    float surfaceDiffuse;
};

struct SkinUniformCache {
    u32 materialRgba;
    float fogScale;
    float fogOffset;
    float surfaceAmbient;
    float surfaceDiffuse;
    u8 worldBools;
    bool fog;
    unsigned lightsSerial;
    unsigned viewSerial;
    bool materialValid;
    bool shadingValid;
    bool surfaceValid;
    bool fogValid;
    bool worldBoolsValid;
    bool lightsValid;
    bool bonePaletteValid;
    int boneCount;
    const void *boneRowsPtr;
    uint32_t boneGen;
};

// Last values sent for one draw class
struct DebugClass {
    unsigned draws;
    bool lit;
    bool directionals;
    PortWorldLights lights;
    RwRGBA color;
    float surfaceAmbient;
    float surfaceDiffuse;
    float balance;
    bool fog;
    bool vertexAlpha;
    bool textureAlpha;
    bool textured;
    RwBlendFunction sourceBlend;
    RwBlendFunction destBlend;
    RwAlphaTestFunction alphaFunction;
    RwUInt32 alphaReference;
    bool depthTest;
    bool depthWrite;
    RwCullMode cullMode;
};

// One draw of the reported frame
struct DebugDraw {
    PortDrawClass drawClass;
    RwRGBA vertex;
    RwRGBA material;
    float ambient;
    float surfaceAmbient;
    RwUInt32 indices;
    bool lit;
    bool fog;
    bool vertexAlpha;
    bool textured;
    bool textureAlpha;
    RwBlendFunction sourceBlend;
    RwBlendFunction destBlend;
    bool depthTest;
    bool depthWrite;
};

C3D_LightEnv pedLightEnv;
C3D_Light pedLights[PED_MAX_LIGHTS];
C3D_LightLutDA pedLutDistAttn[PED_MAX_LOCAL_LIGHTS];
float pedLocalScale[PED_MAX_LOCAL_LIGHTS];
PedLightCache pedLightCache;
SkinUniformCache skinCache;
unsigned sceneFrames;
u64 sceneStartTick;
size_t geometryBytes;
size_t geometryPeak;
size_t transientPeak;
// Buffered Im2D toggle and the per-frame latched state used during rendering
bool im2dEnabled = true;
bool im2dBuffer = true;
#ifdef GTASA_3DS_TEST_HARNESS
VertexPathSwitches vpathWanted = VERTEX_PATH_START;

// Cached world geometry copies used when vertex-path overrides transform meshes:
// - entries are keyed by source pointer and index count in a bump arena
// - changing copy overrides logs statistics and frees the active arena
struct IndexCopy {
    const RwUInt16 *source;
    RwUInt32 sourceCount;
    const void *copy;
    RwUInt32 count;
    GPU_Primitive_t primitive;
    bool narrow;
    RwUInt16 maxIndex;
};
struct VertexCopy {
    const PortWorldVertex *source;
    const void *copy;
    RwUInt32 count;
};
const unsigned COPY_SLOT_BITS = 12;
const unsigned COPY_SLOTS = 1u << COPY_SLOT_BITS;
const unsigned COPY_PROBES = 32;
const size_t COPY_LINEAR_BYTES = 8u << 20;
const size_t COPY_VRAM_BYTES = 5u << 20;
const size_t COPY_VRAM_SPARE = 256u << 10;
const size_t COPY_STEP_BYTES = 256u << 10;
const size_t COPY_MIN_BYTES = 1u << 20;
// A freed source's slot: lookups pass it
const RwUInt16 *const COPY_GONE = (const RwUInt16 *)1;
struct GeometryCopies {
    IndexCopy *indices;
    VertexCopy *vertices;
    RwUInt8 *arena;
    size_t size;
    size_t used;
    bool vram;
    u32 stride;
    unsigned frames;
    unsigned draws;
    unsigned copied;
    unsigned fallbacks;
    unsigned narrowed;
    unsigned listed;
    unsigned gone;
};
GeometryCopies copies;
#endif

// Cold debug telemetry kept outside RenderContext so hot state fits L1D cache.
DebugClass debugClasses[PORT_DRAW_CLASSES];
DebugDraw debugDraws[DEBUG_DRAWS];
PortWorldLights debugLights;

C3D_AttrInfo directComponentLayouts[PORT_WORLD_LAYOUT_COUNT];
u32 kLayoutPerm[PORT_WORLD_LAYOUT_COUNT];
u32 kLayoutCfg[PORT_WORLD_LAYOUT_COUNT];
u32 kLayoutStride[PORT_WORLD_LAYOUT_COUNT];
C3D_AttrInfo im2dAttrInfo;
u32 directFixedNormal[3];
bool skinCachePopulated;
ShaderProgram directGpuProgram = PROGRAM_WORLD;
ShaderProgram directC3dProgram = PROGRAM_WORLD;
bool directProgramSwitched = false;
const void *cachedTransientVirt;
u32 cachedTransientPhys;
const void *cachedIm2DFanVirt;
u32 cachedIm2DFanPhys;
const void *cachedIm2DStripVirt;
u32 cachedIm2DStripPhys;

struct TexParamCacheEntry {
    const RasterData *data;
    u32 baseParam;
    u32 key;
    u32 param;
};
TexParamCacheEntry texParamCache[TEX_PARAM_CACHE_MASK + 1];
u32 texParamBilinearMip;

unsigned long im2dTypes[rwPRIMTYPEPOINTLIST + 1];
unsigned long im3dTypes[rwPRIMTYPEPOINTLIST + 1];

// Forward declarations for TU-local helpers
void SetWorldAttributes();
void WriteDirectComponents(RenderContext &c, int layout);

inline u32 TransientPhysAddr(const void *ptr)
{
    if (cachedTransientVirt != transientBuffer) {
        cachedTransientVirt = transientBuffer;
        cachedTransientPhys = transientBuffer ? osConvertVirtToPhys(transientBuffer) : 0;
    }
    return cachedTransientPhys + (u32)((const RwUInt8 *)ptr - transientBuffer);
}

inline u32 Im2DFanIndicesPhys()
{
    if (cachedIm2DFanVirt != im2dFanIndices) {
        cachedIm2DFanVirt = im2dFanIndices;
        cachedIm2DFanPhys = im2dFanIndices ? osConvertVirtToPhys(im2dFanIndices) : 0;
    }
    return cachedIm2DFanPhys;
}

inline u32 Im2DStripIndicesPhys()
{
    if (cachedIm2DStripVirt != im2dStripIndices) {
        cachedIm2DStripVirt = im2dStripIndices;
        cachedIm2DStripPhys = im2dStripIndices ? osConvertVirtToPhys(im2dStripIndices) : 0;
    }
    return cachedIm2DStripPhys;
}

void EmitDirectAttrInfo(RenderContext &c, const C3D_AttrInfo &attr)
{
    EmitWrites(c, GPUREG_ATTRIBBUFFERS_FORMAT_LOW, true, attr.flags, 2);
    Emit(c, GPUREG_VSH_INPUTBUFFER_CONFIG, 0xB, 0xA0000000u | (u32)(attr.attrCount - 1));
    Emit(c, GPUREG_VSH_NUM_ATTR, 0xF, (u32)(attr.attrCount - 1));
    EmitWrites(c, GPUREG_VSH_ATTRIBUTES_PERMUTATION_LOW, true, (const u32 *)&attr.permutation, 2);
}

// Switch between vertex shaders sharing the loaded DVLP without leaving direct mode.
void EmitDirectProgramSwitch(RenderContext &c, const shaderProgram_s *prog, const PortDirectShaderDesc &desc,
                             const C3D_AttrInfo &attr)
{
    const shaderInstance_s *si = prog->vertexShader;
    const u32 outTotal = desc.outmapData[0] - 1;
    Emit(c, GPUREG_VSH_ENTRYPOINT, 0xF, 0x7FFF0000u | (desc.mainOffset & 0xFFFFu));
    Emit(c, GPUREG_VSH_OUTMAP_MASK, 0xF, desc.outmapMask);
    Emit(c, GPUREG_VSH_OUTMAP_TOTAL1, 0xF, outTotal);
    Emit(c, GPUREG_VSH_OUTMAP_TOTAL2, 0xF, outTotal);
    Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x1, outTotal);
    EmitWrites(c, GPUREG_SH_OUTMAP_TOTAL, true, desc.outmapData, 8);
    Emit(c, GPUREG_SH_OUTATTR_MODE, 0xF, desc.outmapMode);
    Emit(c, GPUREG_SH_OUTATTR_CLOCK, 0xF, desc.outmapClock);
    for (u8 i = 0; i < si->numFloat24Uniforms; i++)
        EmitWrites(c, GPUREG_VSH_FLOATUNIFORM_CONFIG, true, (const u32 *)&si->float24Uniforms[i], 4);
    if (si->intUniformMask) {
        for (int i = 0; i < 4; i++) {
            if (si->intUniformMask & BIT(i)) {
                c.intUniforms[i] = si->intUniforms[i];
                Emit(c, GPUREG_VSH_INTUNIFORM_I0 + i, 0xF, si->intUniforms[i]);
            }
        }
    }
    if (si->boolUniformMask) {
        *c.boolUniforms = (u16)((*c.boolUniforms & ~si->boolUniformMask) | si->boolUniforms);
        c.direct.boolsPending = true;
    }
    EmitDirectAttrInfo(c, attr);
    c.direct.fixedNormalValid = false;
    if (c.main)
        directProgramSwitched = true;
}

void WriteDirectBools(RenderContext &c)
{
    if (!c.direct.boolsPending)
        return;
    Emit(c, GPUREG_VSH_BOOLUNIFORM, 0xF, 0x7FFF0000u | *c.boolUniforms);
    c.direct.boolsPending = false;
}

void EnterDirectProgram(RenderContext &c, ShaderProgram program)
{
    if (c.direct.active)
        return;
    C3Di_UpdateContext();
    c.direct.componentsValid = false;
    c.direct.fixedNormalValid = false;
    c.direct.bufferValid = false;
    PortGpuOpen(c.writer);
    c.direct.active = true;
    c.direct.drawn = false;
    c.direct.units = c.boundUnits;
    if (c.main) {
        directGpuProgram = program;
        directC3dProgram = program;
        directProgramSwitched = false;
        PortCountersChange(PORT_CHANGE_HANDOVER);
    }
}

inline const PortCameraCopyLayout *CameraCopyLayoutData(const RasterData *data)
{
    return data && data->allocated && data->cameraCopy ? &data->copyLayout : NULL;
}

inline bool HasOffscreenTargetData(const RasterData *data)
{
    return data && data->allocated && data->offscreenTarget != NULL;
}

// Float uniforms id onward, w z y x order
// - citro3d's copy holds them either way
void SetFloatUniforms(RenderContext &c, int id, const C3D_FVec *values, int count)
{
    if (!c.direct.active) {
        memcpy(C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, id, count), values, count * sizeof(C3D_FVec));
        return;
    }
    memcpy(c.floatUniforms + id, values, count * sizeof(C3D_FVec));
    const u32 words = (u32)count * 4u;
    const u32 packets = (words + PORT_GPU_MAX_WRITE_WORDS - 1u) / PORT_GPU_MAX_WRITE_WORDS;
    if (!DirectRoom(c, 4u + words + packets * 2u)) {
        if (c.main)
            C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, id, count);
        return;
    }
    Emit(c, GPUREG_VSH_FLOATUNIFORM_CONFIG, 0xF, 0x80000000u | (u32)id);
    EmitWrites(c, GPUREG_VSH_FLOATUNIFORM_DATA, false, (const u32 *)values, words);
}

void SetFloatUniform(RenderContext &c, int id, float x, float y, float z, float w)
{
    C3D_FVec value;
    value.x = x;
    value.y = y;
    value.z = z;
    value.w = w;
    SetFloatUniforms(c, id, &value, 1);
}

// Bool register written at the next draw
void SetBoolUniform(RenderContext &c, int id, bool value)
{
    if (!c.direct.active) {
        C3D_BoolUnifSet(GPU_VERTEX_SHADER, id, value);
        return;
    }
    u16 bit = (u16)BIT(id - 0x68);
    u16 bits = value ? *c.boolUniforms | bit : *c.boolUniforms & ~bit;
    if (bits == *c.boolUniforms)
        return;
    *c.boolUniforms = bits;
    c.direct.boolsPending = true;
}

void SetIntUniform(RenderContext &c, int id, int x, int y, int z, int w)
{
    if (!c.direct.active) {
        C3D_IVUnifSet(GPU_VERTEX_SHADER, id, x, y, z, w);
        return;
    }
    C3D_IVec packed = IVec_Pack(x, y, z, w);
    c.intUniforms[id - 0x60] = packed;
    if (DirectRoom(c, 2))
        Emit(c, GPUREG_VSH_INTUNIFORM_I0 + (id - 0x60), 0xF, packed);
    else if (c.main)
        C3D_IVUnifWritePtr(GPU_VERTEX_SHADER, id);
}

void EmitTextureWords(RenderContext &c, int unit, const C3D_Tex *texture, u32 border, u32 dim, u32 param,
                      u32 lodParam, u8 fmt, u32 address)
{
    static const u32 firstRegister[3] = {GPUREG_TEXUNIT0_BORDER_COLOR, GPUREG_TEXUNIT1_BORDER_COLOR,
                                         GPUREG_TEXUNIT2_BORDER_COLOR};
    static const u32 typeRegister[3] = {GPUREG_TEXUNIT0_TYPE, GPUREG_TEXUNIT1_TYPE, GPUREG_TEXUNIT2_TYPE};
    if (!DirectRoom(c, 10))
        return;
    u32 values[5] = {border, dim, param, lodParam, address >> 3};
    EmitWrites(c, firstRegister[unit], true, values, 5);
    Emit(c, typeRegister[unit], 0xF, fmt & 0xF);
    c.direct.unitTexture[unit] = (C3D_Tex *)texture;
    c.direct.changedUnits |= (u8)BIT(unit);
    c.direct.cachePending = true;
}

// TEV stage id, six registers from GPUREG_TEXENV0_SOURCE
void SetStage(RenderContext &c, int id, const C3D_TexEnv &environment)
{
    if (!c.direct.active) {
        *C3D_GetTexEnv(id) = environment;
    } else if (!(c.direct.stageValid & BIT(id)) || memcmp(&c.direct.stage[id], &environment, sizeof(environment))) {
        // Words: source, operand, combiner, colour, scale
        const u32 *held = (const u32 *)&c.direct.stage[id];
        const u32 *wanted = (const u32 *)&environment;
        bool colour = (c.direct.stageValid & BIT(id)) && held[0] == wanted[0] && held[1] == wanted[1] &&
                      held[2] == wanted[2] && held[4] == wanted[4];
        if (!DirectRoom(c, colour ? 2 : 6))
            return;
        // Stages 4 and 5 follow a gap
        u32 reg = GPUREG_TEXENV0_SOURCE + (id < 4 ? id : id + 2) * 8;
        if (colour)
            Emit(c, reg + 3, 0xF, environment.color);
        else
            EmitWrites(c, reg, true, (const u32 *)&environment, 5);
        c.direct.changedStages |= (u8)BIT(id);
    }
    c.direct.stage[id] = environment;
    c.direct.stageValid |= (u8)BIT(id);
}

// Effect registers, as C3Di_EffectBind writes them
void SetCull(RenderContext &c, GPU_CULLMODE mode)
{
    if (!c.direct.active) {
        C3D_CullFace(mode);
    } else if (DirectRoom(c, 2)) {
        Emit(c, GPUREG_FACECULLING_CONFIG, 0xF, mode & 3);
        c.direct.effects |= EFFECT_CULL;
    }
}

void SetBlend(RenderContext &c, GPU_BLENDFACTOR source, GPU_BLENDFACTOR destination)
{
    if (!c.direct.active) {
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, source, destination, source, destination);
    } else if (DirectRoom(c, 2)) {
        // Colour operation stays blend: unchanged
        Emit(c, GPUREG_BLEND_FUNC, 0xF,
             GPU_BLEND_ADD | (GPU_BLEND_ADD << 8) | (source << 16) | (destination << 20) | (source << 24) |
                 ((u32)destination << 28));
        c.direct.effects |= EFFECT_BLEND;
    }
}

void SetAlphaTest(RenderContext &c, bool enable, GPU_TESTFUNC function, int reference)
{
    if (!c.direct.active) {
        C3D_AlphaTest(enable, function, reference);
    } else if (DirectRoom(c, 2)) {
        Emit(c, GPUREG_FRAGOP_ALPHA_TEST, 0xF, (enable ? 1 : 0) | ((function & 7) << 4) | ((u32)reference << 8));
        c.direct.effects |= EFFECT_ALPHA;
    }
}

void SetDepthTest(RenderContext &c, bool enable, GPU_TESTFUNC function, GPU_WRITEMASK writeMask)
{
    if (!c.direct.active) {
        C3D_DepthTest(enable, function, writeMask);
    } else if (DirectRoom(c, 4)) {
        Emit(c, GPUREG_DEPTH_COLOR_MASK, 0xF, (enable ? 1 : 0) | ((function & 7) << 4) | ((u32)writeMask << 8));
        // As C3Di_EffectBind: gas depth function too
        Emit(c, GPUREG_GAS_DELTAZ_DEPTH, 0x8, (u32)GPU_MAKEGASDEPTHFUNC(function & 7) << 24);
        c.direct.effects |= EFFECT_DEPTH;
    }
}

void SetStencil(RenderContext &c, bool enable, GPU_TESTFUNC function, int reference, int mask, int writeMask,
                GPU_STENCILOP fail, GPU_STENCILOP zFail, GPU_STENCILOP pass)
{
    // Mask stencil parameters to 8 bits so bitfield packing cannot clobber neighbours
    int refByte = reference & 0xff;
    int maskByte = mask & 0xff;
    int writeByte = writeMask & 0xff;
    if (!c.direct.active) {
        C3D_StencilTest(enable, function, refByte, maskByte, writeByte);
        C3D_StencilOp(fail, zFail, pass);
    } else if (DirectRoom(c, 4)) {
        Emit(c, GPUREG_STENCIL_TEST, 0xF,
             (enable ? 1 : 0) | ((function & 7) << 4) | ((u32)writeByte << 8) | ((u32)refByte << 16) |
                 ((u32)maskByte << 24));
        Emit(c, GPUREG_STENCIL_OP, 0xF, fail | (zFail << 4) | (pass << 8));
        c.direct.effects |= EFFECT_STENCIL;
    }
}

#ifdef GTASA_3DS_TEST_HARNESS
// Pack unloaded attribute gaps into padding words inside the PICA buffer descriptor
void WorldBufferPad(u32 rest, u32 *order, u32 *components)
{
    while (rest) {
        u32 pad = rest > 16 ? 16 : rest;
        *order |= (0xBu + pad / 4) << (4 * *components);
        (*components)++;
        rest -= pad;
    }
}

// Build PICA200 attribute permutation and stride config for world vertex buffer 0:
// - skipped vertex fields and trailing stride bytes become padding components
void WorldBufferLayout(u32 stride, u32 *permutation, u32 *config)
{
    u32 order = 0;
    u32 components = 0;
    u32 rest = 0;
    if (!vpath.fields) {
        order = WORLD_BUFFER_PERMUTATION & ((1u << (4 * vpath.attributes)) - 1);
        components = (u32)vpath.attributes;
        rest = stride - FIELD_BYTES[vpath.attributes];
    } else {
        for (int field = 0; field < 5; field++) {
            if (!WorldFieldLoaded(field)) {
                rest += FIELD_BYTES[field + 1] - FIELD_BYTES[field];
                continue;
            }
            WorldBufferPad(rest, &order, &components);
            rest = 0;
            order |= (u32)field << (4 * components);
            components++;
        }
    }
    WorldBufferPad(rest, &order, &components);
    *permutation = order;
    *config = (stride << 16) | (components << 28);
}

void LogPathFigures(RenderContext &c)
{
    unsigned frames = c.pathFigures.frames;
    if (frames) {
        char detail[200];
        snprintf(detail, sizeof(detail),
                 "path attr=%d fields=%d pack=%d vram=%d index=%d list=%d cull=%d clip=%d tris=%d frames=%u draws=%llu "
                 "verts=%llu fetch=%llu footprint=%llu ibytes=%llu arena=%llu",
                 vpath.attributes, vpath.fields, vpath.pack, vpath.vram, vpath.indexBits, vpath.lists, vpath.cull,
                 vpath.clip, vpath.percent, frames, c.pathFigures.draws / frames, c.pathFigures.vertices / frames,
                 c.pathFigures.fetched / frames, c.pathFigures.footprint / frames, c.pathFigures.indices / frames,
                 c.pathFigures.arenaDraws / frames);
        PortDiagEvent("gpu cost", detail);
    }
    memset(&c.pathFigures, 0, sizeof(c.pathFigures));
}

void OpenCopies()
{
    if (!vpath.pack && !vpath.vram && vpath.indexBits == 16 && !vpath.lists)
        return;
    copies.indices = (IndexCopy *)calloc(COPY_SLOTS, sizeof(IndexCopy));
    copies.vertices = (VertexCopy *)calloc(COPY_SLOTS, sizeof(VertexCopy));
    size_t size = COPY_LINEAR_BYTES;
    if (vpath.vram) {
        size_t room = vramSpaceFree();
        size = room > COPY_VRAM_SPARE ? room - COPY_VRAM_SPARE : 0;
        if (size > COPY_VRAM_BYTES)
            size = COPY_VRAM_BYTES;
    }
    // - smaller by a step until a block fits
    while (copies.indices && copies.vertices && size >= COPY_MIN_BYTES && !copies.arena) {
        copies.arena = (RwUInt8 *)(vpath.vram ? vramAlloc(size) : linearAlloc(size));
        if (!copies.arena)
            size -= COPY_STEP_BYTES;
    }
    if (!copies.arena) {
        free(copies.indices);
        free(copies.vertices);
        memset(&copies, 0, sizeof(copies));
        PortDiagEvent("gpu cost", vpath.vram ? "copies refused vram" : "copies refused linear");
        return;
    }
    copies.size = size;
    copies.vram = vpath.vram;
    copies.stride = vpath.pack ? FIELD_BYTES[vpath.attributes] : sizeof(PortWorldVertex);
}

void *CopyAlloc(size_t bytes)
{
    size_t aligned = (bytes + 15) & ~(size_t)15;
    if (aligned > copies.size - copies.used)
        return NULL;
    void *memory = copies.arena + copies.used;
    copies.used += aligned;
    return memory;
}

unsigned CopySlot(const void *source, RwUInt32 count)
{
    return (((u32)(uintptr_t)source ^ (count * 40503u)) * 2654435761u) >> (32 - COPY_SLOT_BITS);
}

// Copy and optionally transform draw indices in the copy arena:
// - strips and fans expand to triangle lists while dropping degenerate triangles
// - index elements narrow to 8 bits when every index fits under 256
const IndexCopy *CopyIndices(const PortWorldMesh &mesh)
{
    unsigned slot = CopySlot(mesh.indices, mesh.numIndices);
    IndexCopy *entry = NULL;
    for (unsigned probe = 0; probe < COPY_PROBES && !entry; probe++) {
        IndexCopy &candidate = copies.indices[(slot + probe) & (COPY_SLOTS - 1)];
        if (candidate.source == mesh.indices && candidate.sourceCount == mesh.numIndices)
            return &candidate;
        if (!candidate.source)
            entry = &candidate;
    }
    if (!entry)
        return NULL;
    bool list = vpath.lists && mesh.primitive != GPU_TRIANGLES;
    RwUInt32 count =
        list ? PortPipeListIndices(mesh.primitive, mesh.indices, mesh.numIndices, NULL) : mesh.numIndices;
    RwUInt16 maxIndex = 0;
    for (RwUInt32 i = 0; i < mesh.numIndices; i++)
        if (mesh.indices[i] > maxIndex)
            maxIndex = mesh.indices[i];
    RwUInt16 *copy = count ? (RwUInt16 *)CopyAlloc(count * sizeof(RwUInt16)) : NULL;
    if (!copy)
        return NULL;
    if (list)
        PortPipeListIndices(mesh.primitive, mesh.indices, mesh.numIndices, copy);
    else
        memcpy(copy, mesh.indices, count * sizeof(RwUInt16));
    bool narrow = vpath.indexBits == 8 && maxIndex < 256;
    // In place: byte i after reading short i
    if (narrow)
        for (RwUInt32 i = 0; i < count; i++)
            ((RwUInt8 *)copy)[i] = (RwUInt8)copy[i];
    PortGpuFlush(copy, count * (narrow ? 1 : sizeof(RwUInt16)));
    entry->source = mesh.indices;
    entry->sourceCount = mesh.numIndices;
    entry->copy = copy;
    entry->count = count;
    entry->primitive = list ? GPU_TRIANGLES : mesh.primitive;
    entry->narrow = narrow;
    entry->maxIndex = maxIndex;
    copies.copied++;
    copies.narrowed += narrow;
    copies.listed += list;
    return entry;
}

// Cache packed vertex copies up to maxIndex or numVertices at copies.stride:
// - uncounted sources re-copy if a later draw references a higher index
const VertexCopy *CopyVertices(const PortWorldVertex *source, RwUInt16 maxIndex, RwUInt32 numVertices)
{
    unsigned slot = CopySlot(source, 0);
    VertexCopy *entry = NULL;
    for (unsigned probe = 0; probe < COPY_PROBES && !entry; probe++) {
        VertexCopy &candidate = copies.vertices[(slot + probe) & (COPY_SLOTS - 1)];
        if (candidate.source == source) {
            if (candidate.count > maxIndex)
                return &candidate;
            entry = &candidate;
        } else if (!candidate.source) {
            entry = &candidate;
        }
    }
    if (!entry)
        return NULL;
    RwUInt32 count = (RwUInt32)maxIndex + 1;
    if (numVertices > count)
        count = numVertices;
    RwUInt8 *copy = (RwUInt8 *)CopyAlloc(count * copies.stride);
    if (!copy)
        return NULL;
    if (copies.stride == sizeof(PortWorldVertex))
        memcpy(copy, source, count * sizeof(PortWorldVertex));
    else
        for (RwUInt32 i = 0; i < count; i++)
            memcpy(copy + i * copies.stride, source + i, copies.stride);
    PortGpuFlush(copy, count * copies.stride);
    entry->source = source;
    entry->copy = copy;
    entry->count = count;
    copies.copied++;
    return entry;
}
#endif

// Emit direct PICA200 draw registers for resolved indexed world geometry:
// - buffer base stays fixed at BUFFER_BASE so buffer switches update offset 0 only
bool WriteDirect(RenderContext &c, const PortWorldMesh &mesh, const DirectGeometry &geometry)
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (c.direct.lost || !DirectRoom(c, 94 + 32 * (geometry.repeats - 1)))
        return false;
#else
    if (c.direct.lost || !DirectRoom(c, 94))
        return false;
#endif
    // As C3D_DrawElements: nothing below the base
    if (geometry.indexAddress < BUFFER_BASE)
        return false;
    if (!c.direct.componentsValid || geometry.layout != c.direct.layout)
        WriteDirectComponents(c, geometry.layout);
    if (!c.direct.bufferValid) {
        u32 buffers[36] = {0};
        buffers[0] = geometry.vertexAddress - BUFFER_BASE;
        buffers[1] = geometry.permutation;
        buffers[2] = geometry.config;
        Emit(c, GPUREG_ATTRIBBUFFERS_LOC, 0xF, BUFFER_BASE >> 3);
        EmitWrites(c, GPUREG_ATTRIBBUFFER0_OFFSET, true, buffers, 36);
        c.direct.bufferValid = true;
        c.direct.vertexBuffer = geometry.vertices;
        c.direct.bufferStride = geometry.stride;
        if (c.main)
            PortCountersChange(PORT_CHANGE_BUFFER);
    } else {
        if (c.direct.vertexBuffer != geometry.vertices) {
            Emit(c, GPUREG_ATTRIBBUFFER0_OFFSET, 0xF, geometry.vertexAddress - BUFFER_BASE);
            c.direct.vertexBuffer = geometry.vertices;
            if (c.main)
                PortCountersChange(PORT_CHANGE_BUFFER);
        }
        if (c.direct.bufferStride != geometry.stride) {
            u32 layout[2] = {geometry.permutation, geometry.config};
            EmitWrites(c, GPUREG_ATTRIBBUFFER0_CONFIG1, true, layout, 2);
            c.direct.bufferStride = geometry.stride;
        }
    }
    // Update enabled texture units (excluding unit 1 when fog is off) and clear cache
#ifdef GTASA_3DS_TEST_HARNESS
    u8 units = geometry.unitOff ? (u8)(c.boundUnits & ~BIT(1)) : c.boundUnits;
#else
    u8 units = c.boundUnits;
#endif
    if (c.direct.cachePending || c.direct.units != units) {
        if (c.direct.units != units) {
            Emit(c, GPUREG_TEXUNIT_CONFIG, 0x1, units);
            c.direct.units = units;
        }
        Emit(c, GPUREG_TEXUNIT_CONFIG, 0x4, BIT(16));
        c.direct.cachePending = false;
    }
    WriteDirectBools(c);
    // Diagnostic tris override may repeat the draw to measure triangle throughput
    bool triangles = geometry.primitive == GPU_TRIANGLES;
#ifdef GTASA_3DS_TEST_HARNESS
    u32 indexType = geometry.narrow ? C3D_UNSIGNED_BYTE : C3D_UNSIGNED_SHORT;
    const int repeats = geometry.repeats;
#else
    u32 indexType = C3D_UNSIGNED_SHORT;
    const int repeats = 1;
#endif
    for (int repeat = 0; repeat < repeats; repeat++) {
        Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x2, triangles ? GPU_GEOMETRY_PRIM : geometry.primitive);
        Emit(c, GPUREG_RESTART_PRIMITIVE, 0xF, 1);
        Emit(c, GPUREG_INDEXBUFFER_CONFIG, 0xF, (geometry.indexAddress - BUFFER_BASE) | (indexType << 31));
        Emit(c, GPUREG_NUMVERTICES, 0xF, geometry.drawn);
        Emit(c, GPUREG_VERTEX_OFFSET, 0xF, 0);
        if (triangles) {
            Emit(c, GPUREG_GEOSTAGE_CONFIG, 0x2, 0x100);
            Emit(c, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0x100);
        }
        Emit(c, GPUREG_START_DRAW_FUNC0, 0x1, 0);
        Emit(c, GPUREG_DRAWELEMENTS, 0xF, 1);
        Emit(c, GPUREG_START_DRAW_FUNC0, 0x1, 1);
        if (triangles) {
            Emit(c, GPUREG_GEOSTAGE_CONFIG, 0x2, 0);
            Emit(c, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0);
        }
        // Post-vertex cache clear, written twice as citro3d does
        Emit(c, GPUREG_VTX_FUNC, 0xF, 1);
        Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
        Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
    }
    c.submitted.primitive = geometry.primitive;
    c.submitted.indices = geometry.drawn;
    c.submitted.repeats = repeats;
#ifdef GTASA_3DS_TEST_HARNESS
    c.pathFigures.draws += geometry.repeats;
    c.pathFigures.vertices += mesh.numVertices;
    c.pathFigures.fetched += (unsigned long long)mesh.numVertices * geometry.fetchedBytes;
    c.pathFigures.footprint += (unsigned long long)mesh.numVertices * geometry.stride;
    c.pathFigures.indices += (unsigned long long)geometry.drawn * geometry.repeats * (geometry.narrow ? 1 : 2);
    c.pathFigures.arenaDraws += geometry.indices != mesh.indices;
#endif
    c.direct.drawn = true;
    if (c.main) {
        if (geometry.four) {
            c.components.fourDraws++;
            c.components.fourVertices += mesh.numVertices;
        } else {
            c.components.fiveDraws++;
            c.components.fiveVertices += mesh.numVertices;
        }
        PortCountersDirectDraw();
    }
    return true;
}

// Resolve direct geometry with optional diagnostic arena copies, then emit draw commands
bool DrawDirect(RenderContext &c, const PortWorldMesh &mesh)
{
    // Fast path for standard 32-byte float meshes such as vehicle bodies and panels.
#ifdef GTASA_3DS_TEST_HARNESS
    if (!copies.arena && !PortWorldLayoutPacked(mesh.vertexLayout) && vpath.attributes == 5 && vpath.fields == 0 &&
        vpath.percent == 100) {
#else
    if (!PortWorldLayoutPacked(mesh.vertexLayout)) {
#endif
        DirectGeometry geometry;
        geometry.vertices = mesh.vertices;
        geometry.indices = mesh.indices;
        geometry.vertexAddress = mesh.vertexPhysAddr ? mesh.vertexPhysAddr : osConvertVirtToPhys(mesh.vertices);
        geometry.indexAddress = mesh.indexPhysAddr ? mesh.indexPhysAddr : osConvertVirtToPhys(mesh.indices);
        geometry.permutation = WORLD_BUFFER_PERMUTATION;
        geometry.config = WORLD_BUFFER_CONFIG;
        geometry.count = mesh.numIndices;
        geometry.drawn = mesh.numIndices;
        geometry.stride = sizeof(PortWorldVertex);
        geometry.primitive = mesh.primitive;
#ifdef GTASA_3DS_TEST_HARNESS
        geometry.fetchedBytes = sizeof(PortWorldVertex);
        geometry.repeats = 1;
        geometry.narrow = false;
        geometry.unitOff = gpuCost.unitOff;
#endif
        geometry.four = false;
        geometry.layout = PORT_WORLD_LAYOUT_FLOAT_5;
        return WriteDirect(c, mesh, geometry);
    }
    DirectGeometry geometry = {0};
    geometry.vertices = mesh.vertices;
    geometry.indices = mesh.indices;
    geometry.count = mesh.numIndices;
    geometry.primitive = mesh.primitive;
    geometry.layout = PortWorldLayoutPacked(mesh.vertexLayout) ? mesh.vertexLayout : PORT_WORLD_LAYOUT_FLOAT_5;
    geometry.four = PortWorldLayoutFour(geometry.layout);
    geometry.stride = sizeof(PortWorldVertex);
#ifdef GTASA_3DS_TEST_HARNESS
    if (copies.arena && mesh.lastingIndices) {
        bool wantVertices =
            (vpath.pack || vpath.vram) && mesh.lastingVertices && !PortWorldLayoutPacked(geometry.layout);
        const IndexCopy *indexCopy = CopyIndices(mesh);
        const VertexCopy *vertexCopy =
            indexCopy && wantVertices
                ? CopyVertices((const PortWorldVertex *)mesh.vertices, indexCopy->maxIndex, mesh.numVertices)
                : NULL;
        if (indexCopy) {
            geometry.indices = indexCopy->copy;
            geometry.count = indexCopy->count;
            geometry.primitive = indexCopy->primitive;
            geometry.narrow = indexCopy->narrow;
        }
        if (vertexCopy) {
            geometry.vertices = vertexCopy->copy;
            geometry.stride = copies.stride;
        }
        copies.draws++;
        if (!indexCopy || (wantVertices && !vertexCopy))
            copies.fallbacks++;
    }
#endif
    geometry.drawn = geometry.count;
#ifdef GTASA_3DS_TEST_HARNESS
    if (vpath.percent == 50) {
        RwUInt32 half = geometry.primitive == GPU_TRIANGLES ? geometry.count / 6 * 3 : geometry.count / 2;
        if (half >= 3)
            geometry.drawn = half;
    }
    geometry.repeats = vpath.percent == 200 ? 2 : 1;
#endif
    geometry.vertexAddress =
        (geometry.vertices == mesh.vertices && mesh.vertexPhysAddr) ? mesh.vertexPhysAddr
                                                                    : osConvertVirtToPhys(geometry.vertices);
    geometry.indexAddress =
        (geometry.indices == mesh.indices && mesh.indexPhysAddr) ? mesh.indexPhysAddr
                                                                 : osConvertVirtToPhys(geometry.indices);
#ifdef GTASA_3DS_TEST_HARNESS
    if (PortWorldLayoutPacked(geometry.layout)) {
        PortWorldLayoutBuffer(geometry.layout, &geometry.permutation, &geometry.config, &geometry.stride,
                              &geometry.fetchedBytes);
    } else {
        WorldBufferLayout(geometry.stride, &geometry.permutation, &geometry.config);
        geometry.fetchedBytes = WorldFetchedBytes();
    }
    geometry.unitOff = gpuCost.unitOff;
#else
    PortWorldLayoutBuffer(geometry.layout, &geometry.permutation, &geometry.config, &geometry.stride, NULL);
#endif
    return WriteDirect(c, mesh, geometry);
}

#ifdef GTASA_3DS_TEST_HARNESS
// Hash the completed frame's colour buffer across 8 50-column screen strips:
// - safe to read here because C3D_FrameBegin ensures the GPU finished rendering
void LogCompareHash(RenderContext &c)
{
    const int STRIPS = 8;
    const unsigned STRIP_PIXELS = (unsigned)(topTargetWidth * topTargetHeight) / STRIPS;
    const u32 *pixels = (const u32 *)topTarget->frameBuf.colorBuf;
    u32 hash = 2166136261u;
    char strips[STRIPS * 9 + 1];
    for (int strip = 0; strip < STRIPS; strip++) {
        u32 part = 2166136261u;
        for (unsigned i = strip * STRIP_PIXELS; i < (strip + 1) * STRIP_PIXELS; i++) {
            hash = (hash ^ pixels[i]) * 16777619u;
            part = (part ^ pixels[i]) * 16777619u;
        }
        snprintf(strips + strip * 9, 10, "%08lx%s", (unsigned long)part, strip < STRIPS - 1 ? "," : "");
    }
    char detail[224];
    const char *path = compareParts  ? (compare.pendingDirect ? "parts" : "whole")
                       : compareIm2D ? (compare.pendingDirect ? "buffer" : "immediate")
                                     : (compare.pendingDirect ? "direct" : "citro3d");
    snprintf(detail, sizeof(detail), "frame=%d path=%s hash=%08lx strips=%s draws=%u order=%08lx parts=%d",
             compare.pendingLabel, path, (unsigned long)hash, strips, c.frameDrawCount, (unsigned long)c.frameDrawOrder,
             parts.count);
    PortDiagEvent("draw compare", detail);
}
#endif

#ifdef GTASA_3DS_TEST_HARNESS
// Apply per-frame GPU cost toggles while the GPU is idle:
// - clearing activeProgram forces rebind on use; rebinding unit 1 refreshes citro3d
void BeginCostFrame(RenderContext &c)
{
    if (gpuCost.worldWanted != gpuCost.world) {
        gpuCost.world = gpuCost.worldWanted;
        if (c.activeProgram == PROGRAM_WORLD)
            c.activeProgram = PROGRAM_NONE;
    }
    bool unitOff = !PortDrawPassOn(PORT_PASS_FOG) && !PortDrawPassOn(PORT_PASS_FOG_UNIT);
    if (unitOff != gpuCost.unitOff) {
        gpuCost.unitOff = unitOff;
        BindTexture(c, 1, &fogRamp);
    }
    // Apply pending vertex-path overrides while idle, rebuilding copy arena when needed
    const VertexPathSwitches &want = vpathWanted;
    bool changed = want.attributes != vpath.attributes || want.fields != vpath.fields || want.pack != vpath.pack ||
                   want.vram != vpath.vram || want.indexBits != vpath.indexBits || want.lists != vpath.lists ||
                   want.cull != vpath.cull || want.clip != vpath.clip || want.percent != vpath.percent ||
                   want.four != vpath.four;
    if (changed)
        LogPathFigures(c);
    bool attributes = want.attributes != vpath.attributes || want.fields != vpath.fields;
    bool copying = want.pack != vpath.pack || want.vram != vpath.vram || want.indexBits != vpath.indexBits ||
                   want.lists != vpath.lists || (want.pack && attributes);
    if (copying)
        CloseCopies();
    vpath = want;
    if (attributes && (c.activeProgram == PROGRAM_WORLD || c.activeProgram == PROGRAM_GRASS))
        c.activeProgram = PROGRAM_NONE;
    if (copying)
        OpenCopies();
    if (copies.arena)
        copies.frames++;
    c.pathFigures.frames++;
}
#endif

void InvalidateSkinCache()
{
    skinCache.materialValid = false;
    skinCache.shadingValid = false;
    skinCache.surfaceValid = false;
    skinCache.fogValid = false;
    skinCache.worldBoolsValid = false;
    skinCache.lightsValid = false;
    skinCache.bonePaletteValid = false;
    skinCache.boneRowsPtr = NULL;
    skinCache.boneGen = 0u;
    skinCachePopulated = false;
}

// Invalidate cached world uniform state without clearing active skin shader caches
void InvalidateWorldUniformCache(RenderContext &c)
{
    c.uniformCache.materialValid = false;
    c.uniformCache.surfaceValid = false;
    c.uniformCache.shadingValid = false;
    c.uniformCache.lightsValid = false;
    c.uniformCache.boolsValid = false;
    c.uniformCache.envUValid = false;
    c.uniformCache.envVValid = false;
    c.uniformCache.envWValid = false;
    c.uniformCache.specularDirectionValid = false;
    c.uniformCache.specularHalfValid = false;
    c.uniformCache.specularColorValid = false;
    c.uniformCache.passBoolsValid = false;
    c.uniformCache.uvTransformValid = false;
    c.uniformCache.im2dDepthValid = false;
    c.uniformCache.im2dFastValid = false;
    c.objectModelViewUploaded = false;
    c.objectMvpUploaded = false;
    c.objectNormalsValid = false;
    c.objectCameraNormalsValid = false;
    c.lastSpecToLightValid = false;
    c.lastSpecColorValid = false;
    c.lastEnvColorValid = false;
    c.worldUniformsCached = false;
}

// Invalidate cached uniform state so the next draw re-uploads values to citro3d
void InvalidateUniformCache(RenderContext &c)
{
    InvalidateWorldUniformCache(c);
    if (c.main)
        InvalidateSkinCache();
}

// Helper functions for matte PICA200 per-fragment pedestrian lighting
float Clamp01(float value)
{
    return PortPedClamp01(value);
}

float PedLinearDistAttn(float dist, float, float)
{
    float attn = 1.0f - dist;
    return attn > 0.0f ? attn : 0.0f;
}

void UpdatePedLightEnv(const RenderContext &c, RwRGBA color, RwReal surfaceAmbient, RwReal surfaceDiffuse)
{
    const PortWorldLights &lights = c.currentLights;
    float matRgb[3] = {BYTE_TO_FLOAT[color.red], BYTE_TO_FLOAT[color.green], BYTE_TO_FLOAT[color.blue]};
    float ambientRgb[3] = {lights.ambient.red, lights.ambient.green, lights.ambient.blue};
    const int totalDirs = lights.directionals < PORT_MAX_DIRECTIONALS ? lights.directionals : PORT_MAX_DIRECTIONALS;
    const bool validSun = lights.hasSunDir && lights.sunIndex >= 0 && lights.sunIndex < totalDirs;
    float sunRgb[3] = {0.0f, 0.0f, 0.0f};
    if (validSun) {
        sunRgb[0] = lights.color[lights.sunIndex].red;
        sunRgb[1] = lights.color[lights.sunIndex].green;
        sunRgb[2] = lights.color[lights.sunIndex].blue;
    }
    float emission[3];
    PortPedComputeEmission(ambientRgb, surfaceAmbient, matRgb, validSun, sunRgb, emission);

    C3D_Material mat;
    memset(&mat, 0, sizeof(mat));
    // citro3d C3D_Material arrays store BGR ([0]=B, [1]=G, [2]=R); keep specular0 zero for matte cloth and skin.
    mat.emission[0] = emission[2];
    mat.emission[1] = emission[1];
    mat.emission[2] = emission[0];
    mat.diffuse[0] = matRgb[2];
    mat.diffuse[1] = matRgb[1];
    mat.diffuse[2] = matRgb[0];
    C3D_LightEnvMaterial(&pedLightEnv, &mat);
    C3D_LightEnvAmbient(&pedLightEnv, 0.0f, 0.0f, 0.0f);

    const int maxDirs = PED_MAX_LIGHTS - PED_MAX_LOCAL_LIGHTS;
    PortPedLightSlot slots[PED_MAX_LIGHTS];
    PortPedPlanLightSlots(maxDirs, PED_MAX_LOCAL_LIGHTS, totalDirs, lights.locals, slots);
    for (int s = 0; s < PED_MAX_LIGHTS; s++) {
        const PortPedLightSlot &slot = slots[s];
        if (!slot.enabled) {
            C3D_LightEnable(&pedLights[s], false);
            continue;
        }
        if (slot.clearZero) {
            C3D_FVec pos = FVec4_New(0.0f, 0.0f, 1.0f, 0.0f);
            C3D_LightEnable(&pedLights[s], true);
            C3D_LightPosition(&pedLights[s], &pos);
            C3D_LightDistAttn(&pedLights[s], NULL);
            C3D_LightAmbient(&pedLights[s], 0.0f, 0.0f, 0.0f);
            C3D_LightDiffuse(&pedLights[s], 0.0f, 0.0f, 0.0f);
            C3D_LightSpecular0(&pedLights[s], 0.0f, 0.0f, 0.0f);
            continue;
        }
        if (!slot.isLocal) {
            const int i = slot.sourceIndex;
            const RwV3d &d = lights.direction[i];
            float lx = c.view.rotation[0][0] * d.x + c.view.rotation[0][1] * d.y + c.view.rotation[0][2] * d.z;
            float ly = c.view.rotation[1][0] * d.x + c.view.rotation[1][1] * d.y + c.view.rotation[1][2] * d.z;
            float lz = c.view.rotation[2][0] * d.x + c.view.rotation[2][1] * d.y + c.view.rotation[2][2] * d.z;
            C3D_FVec pos = FVec4_New(lx, ly, -lz, 0.0f);
            C3D_LightEnable(&pedLights[s], true);
            C3D_LightPosition(&pedLights[s], &pos);
            float dr = Clamp01(lights.color[i].red * surfaceDiffuse);
            float dg = Clamp01(lights.color[i].green * surfaceDiffuse);
            float db = Clamp01(lights.color[i].blue * surfaceDiffuse);
            C3D_LightAmbient(&pedLights[s], 0.0f, 0.0f, 0.0f);
            C3D_LightDiffuse(&pedLights[s], dr, dg, db);
            C3D_LightSpecular0(&pedLights[s], 0.0f, 0.0f, 0.0f);
        } else {
            const int i = slot.sourceIndex;
            const PortLocalLight &loc = lights.local[i];
            C3D_FVec pos = FVec4_New(loc.position[0], loc.position[1], -loc.position[2], 1.0f);
            C3D_LightEnable(&pedLights[s], true);
            C3D_LightPosition(&pedLights[s], &pos);
            float scale = loc.position[3] > 0.0f ? loc.position[3] : 0.0f;
            if (scale > 0.0f) {
                if (scale != pedLocalScale[i] || pedLights[s].lut_DA != &pedLutDistAttn[i].lut) {
                    pedLutDistAttn[i].bias = 0.0f;
                    pedLutDistAttn[i].scale = scale;
                    pedLocalScale[i] = scale;
                    C3D_LightDistAttn(&pedLights[s], &pedLutDistAttn[i]);
                }
            } else {
                C3D_LightDistAttn(&pedLights[s], NULL);
            }
            float lr = Clamp01(loc.color[0] * surfaceDiffuse);
            float lg = Clamp01(loc.color[1] * surfaceDiffuse);
            float lb = Clamp01(loc.color[2] * surfaceDiffuse);
            C3D_LightAmbient(&pedLights[s], 0.0f, 0.0f, 0.0f);
            C3D_LightDiffuse(&pedLights[s], lr, lg, lb);
            C3D_LightSpecular0(&pedLights[s], 0.0f, 0.0f, 0.0f);
        }
    }
}

// Update and bind ped light environment only when lighting or material inputs changed
void BindPedLightEnv(RenderContext &c, RwRGBA color, RwReal surfaceAmbient, RwReal surfaceDiffuse)
{
    u32 colorRgb = (u32)color.red | ((u32)color.green << 8) | ((u32)color.blue << 16);
    if (pedLightCache.valid && pedLightCache.viewSerial == c.viewSerial &&
        pedLightCache.lightsSerial == c.currentLightsSerial && pedLightCache.colorRgb == colorRgb &&
        memcmp(&pedLightCache.surfaceAmbient, &surfaceAmbient, sizeof(surfaceAmbient)) == 0 &&
        memcmp(&pedLightCache.surfaceDiffuse, &surfaceDiffuse, sizeof(surfaceDiffuse)) == 0) {
        if (!c.pedLightBound) {
            C3D_LightEnvBind(&pedLightEnv);
            c.pedLightBound = true;
        }
        return;
    }
    UpdatePedLightEnv(c, color, surfaceAmbient, surfaceDiffuse);
    pedLightCache.valid = true;
    pedLightCache.viewSerial = c.viewSerial;
    pedLightCache.lightsSerial = c.currentLightsSerial;
    pedLightCache.colorRgb = colorRgb;
    pedLightCache.surfaceAmbient = surfaceAmbient;
    pedLightCache.surfaceDiffuse = surfaceDiffuse;
    C3D_LightEnvBind(&pedLightEnv);
    c.pedLightBound = true;
}

// Build PICA200 vertex attribute loaders preserving shader input order v0, v3, v2, v1, v4:
// - unloaded attributes fall back to fixed zero UVs, white colour, and front normal
void BuildWorldAttributes(C3D_AttrInfo *attributes, int layout, bool diagnostic)
{
    AttrInfo_Init(attributes);
    static const int REGISTERS[5] = {0, 3, 2, 1, 4};
    static const GPU_FORMATS FORMATS[5] = {GPU_FLOAT, GPU_BYTE, GPU_FLOAT, GPU_UNSIGNED_BYTE, GPU_UNSIGNED_BYTE};
    static const int SIZES[5] = {3, 4, 2, 4, 4};
#ifdef GTASA_3DS_TEST_HARNESS
    static const float FIXED[5][4] = {
        {0.0f, 0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 127.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, 0.0f},
        {255.0f, 255.0f, 255.0f, 255.0f},
        {255.0f, 255.0f, 255.0f, 255.0f},
    };
#endif
    bool packed = !diagnostic && PortWorldLayoutPacked(layout);
    bool four = !diagnostic && PortWorldLayoutFour(layout);
    for (int i = 0; i < 5; i++) {
#ifdef GTASA_3DS_TEST_HARNESS
        bool loaded = diagnostic ? WorldFieldLoaded(i) : !four || i != 1;
#else
        bool loaded = diagnostic ? true : !four || i != 1;
#endif
        if (loaded) {
            GPU_FORMATS format = FORMATS[i];
            int size = SIZES[i];
            if (packed && i == 0) {
                format = GPU_SHORT;
                size = 4;
            } else if (packed && i == 2) {
                format = GPU_SHORT;
                size = 2;
            } else if (four && i == 0) {
                size = 4;
            }
            AttrInfo_AddLoader(attributes, REGISTERS[i], format, size);
            continue;
        }
        int id = AttrInfo_AddFixed(attributes, REGISTERS[i]);
#ifdef GTASA_3DS_TEST_HARNESS
        if (diagnostic)
            C3D_FixedAttribSet(id, FIXED[i][0], FIXED[i][1], FIXED[i][2], FIXED[i][3]);
#else
        (void)id;
#endif
    }
}

void SetWorldAttributes()
{
    BuildWorldAttributes(C3D_GetAttrInfo(), PORT_WORLD_LAYOUT_FLOAT_5, true);
}

// Configure 5-component 32-byte PortSkinGpuVertex attribute loaders for GPU skinning
void SetSkinAttributes()
{
    C3D_AttrInfo *attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attributes, 1, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(attributes, 2, GPU_FLOAT, 2);
    AttrInfo_AddLoader(attributes, 3, GPU_BYTE, 4);
    AttrInfo_AddLoader(attributes, 4, GPU_UNSIGNED_BYTE, 4);
}

// Write component registers for the selected vertex layout (4 or 5 attributes, float or packed)
void WriteDirectComponents(RenderContext &c, int layout)
{
    if (layout < 0 || layout >= PORT_WORLD_LAYOUT_COUNT)
        layout = PORT_WORLD_LAYOUT_FLOAT_5;
    const C3D_AttrInfo &attr = directComponentLayouts[layout];
    EmitWrites(c, GPUREG_ATTRIBBUFFERS_FORMAT_LOW, true, attr.flags, 2);
    if (PortWorldLayoutFour(layout) && !c.direct.fixedNormalValid) {
        Emit(c, GPUREG_FIXEDATTRIB_INDEX, 0xF, 1);
        EmitWrites(c, GPUREG_FIXEDATTRIB_DATA0, true, directFixedNormal, 3);
        c.direct.fixedNormalValid = true;
    }
    const u32 buffer[2] = {kLayoutPerm[layout], kLayoutCfg[layout]};
    EmitWrites(c, GPUREG_ATTRIBBUFFER0_CONFIG1, true, buffer, 2);
    c.direct.layout = layout;
    c.direct.componentsValid = true;
    c.direct.bufferStride = kLayoutStride[layout];
}

int WorldUniform(const char *name)
{
    return shaderInstanceGetUniformLocation(worldProgram.vertexShader, name);
}

shaderProgram_s *WorldVariantProgram()
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (gpuCost.world == WORLD_APART)
        return &worldApartProgram;
    if (gpuCost.world == WORLD_SHORT)
        return &worldShortProgram;
#endif
    return &worldProgram;
}

bool WorldVariantDirectDesc(const PortDirectShaderDesc **outDesc)
{
#ifdef GTASA_3DS_TEST_HARNESS
    // Diagnostic world variants live in test_shaders.shbin and cannot direct-switch within shaders.shbin.
    if (gpuCost.world == WORLD_APART || gpuCost.world == WORLD_SHORT)
        return false;
#endif
    *outDesc = &worldDirectDesc;
    return worldDirectDescReady;
}

GPU_BLENDFACTOR BlendFactor(RwBlendFunction blend)
{
    static const GPU_BLENDFACTOR factors[] = {
        GPU_ZERO, GPU_ZERO, GPU_ONE, GPU_SRC_COLOR, GPU_ONE_MINUS_SRC_COLOR, GPU_SRC_ALPHA,
        GPU_ONE_MINUS_SRC_ALPHA, GPU_DST_ALPHA, GPU_ONE_MINUS_DST_ALPHA, GPU_DST_COLOR,
        GPU_ONE_MINUS_DST_COLOR, GPU_SRC_ALPHA_SATURATE,
    };
    return blend >= rwBLENDZERO && blend <= rwBLENDSRCALPHASAT ? factors[blend] : GPU_ONE;
}

GPU_TESTFUNC TestFunction(RwAlphaTestFunction function)
{
    static const GPU_TESTFUNC functions[] = {
        GPU_ALWAYS, GPU_NEVER, GPU_LESS, GPU_EQUAL, GPU_LEQUAL, GPU_GREATER, GPU_NOTEQUAL, GPU_GEQUAL, GPU_ALWAYS,
    };
    return function >= rwALPHATESTFUNCTIONNEVER && function <= rwALPHATESTFUNCTIONALWAYS ? functions[function] : GPU_ALWAYS;
}

// Map RenderWare D3D stencil comparison enum order to PICA200 GPU_TESTFUNC values
GPU_TESTFUNC StencilFunction(RwStencilFunction function)
{
    static const GPU_TESTFUNC functions[] = {
        GPU_ALWAYS, GPU_NEVER, GPU_LESS, GPU_EQUAL, GPU_LEQUAL, GPU_GREATER, GPU_NOTEQUAL, GPU_GEQUAL, GPU_ALWAYS,
    };
    return function >= rwSTENCILFUNCTIONNEVER && function <= rwSTENCILFUNCTIONALWAYS ? functions[function] : GPU_ALWAYS;
}

GPU_STENCILOP StencilOperation(RwStencilOperation operation)
{
    static const GPU_STENCILOP operations[] = {
        GPU_STENCIL_KEEP, GPU_STENCIL_KEEP, GPU_STENCIL_ZERO, GPU_STENCIL_REPLACE, GPU_STENCIL_INCR,
        GPU_STENCIL_DECR, GPU_STENCIL_INVERT, GPU_STENCIL_INCR_WRAP, GPU_STENCIL_DECR_WRAP,
    };
    return operation >= rwSTENCILOPERATIONKEEP && operation <= rwSTENCILOPERATIONDECR ? operations[operation] : GPU_STENCIL_KEEP;
}

GPU_TEXTURE_WRAP_PARAM WrapMode(RwTextureAddressMode mode)
{
    switch (mode) {
    case rwTEXTUREADDRESSCLAMP:
        return GPU_CLAMP_TO_EDGE;
    case rwTEXTUREADDRESSBORDER:
        return GPU_CLAMP_TO_BORDER;
    case rwTEXTUREADDRESSMIRROR:
        return GPU_MIRRORED_REPEAT;
    default:
        return GPU_REPEAT;
    }
}

void ApplyTexture(RenderContext &c, const ResolvedTexture &resolved)
{
    C3D_Tex *texture = resolved.texture;
    // Sampler changes need a rebind too
    if (!c.native.textureValid || texture != c.native.texture || resolved.param != c.native.textureParam) {
        if (c.direct.active) {
            c.boundUnits |= (u8)BIT(0);
            EmitTextureWords(c, 0, texture, resolved.border, resolved.dim, resolved.param, resolved.lodParam,
                             resolved.fmt, resolved.address);
        } else if (texture != &whiteTexture) {
            c.boundTexCopy[0] = *texture;
            c.boundTexCopy[0].param = resolved.param;
            BindTexture(c, 0, &c.boundTexCopy[0]);
        } else {
            BindTexture(c, 0, texture);
        }
        c.native.texture = texture;
        c.native.textureParam = resolved.param;
        c.native.textureValid = true;
        if (c.main)
            PortCountersChange(PORT_CHANGE_TEXTURE);
    }
}

// RenderWare ARGB to TEV 0xAABBGGRR
u32 CombinerColor(RwUInt32 argb)
{
    return (argb & 0xff00ff00) | ((argb >> 16) & 0xff) | ((argb & 0xff) << 16);
}

// Restore TEV stages 0-3 from baseStages after a vehicle or dual-layer pass chain
void RestoreBaseStages(RenderContext &c)
{
    const int firstUnit = c.passDualTex ? 0 : 1;
    for (int unit = firstUnit; unit < 4; unit++)
        SetStage(c, unit, c.baseStages[unit]);
    c.passStages = false;
    c.passDualTex = false;
    c.native.pedCombinerValid = false;
    if (c.main)
        PortCountersChange(PORT_CHANGE_COMBINER);
}

bool FogStage(RenderContext &c)
{
    return c.state.fog && PortDrawPassOn(PORT_PASS_FOG);
}

void ApplyCombiner(RenderContext &c, bool fog, bool world, bool opaqueTex = false, bool alphaOnly = false)
{
    bool offscreenShadow = c.view.offscreenTarget != NULL && world;
    if (offscreenShadow)
        fog = false;
    RwUInt32 fogColor = fog ? c.state.fogColor : 0;
    // Debug modes differ per program: no cache
    if (!RENDER_DEBUG && c.native.fixedValid && c.native.fog == fog && c.native.fogColor == fogColor &&
        c.native.opaqueTex == opaqueTex && c.native.alphaOnly == alphaOnly &&
        c.native.offscreenShadow == offscreenShadow) {
        // World draws: ApplyPass keeps or restores
        if (c.passStages && !world)
            RestoreBaseStages(c);
        return;
    }
    C3D_TexEnv stages[6];
    C3D_TexEnv *environment = &stages[0];
    C3D_TexEnvInit(environment);
    if (offscreenShadow) {
        // Emit opaque white silhouette pixels onto black-cleared offscreen shadow texture.
        C3D_TexEnvSrc(environment, C3D_Both, GPU_CONSTANT, GPU_CONSTANT, GPU_CONSTANT);
        C3D_TexEnvFunc(environment, C3D_Both, GPU_REPLACE);
        C3D_TexEnvColor(environment, 0xffffffff);
    } else if (alphaOnly) {
        // Sample GPU_A8 font alpha while taking glyph RGB directly from vertex color.
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_REPLACE);
        C3D_TexEnvSrc(environment, C3D_Alpha, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_Alpha, GPU_MODULATE);
    } else if (opaqueTex) {
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_MODULATE);
        C3D_TexEnvSrc(environment, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_Alpha, GPU_REPLACE);
    } else {
        C3D_TexEnvSrc(environment, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_Both, GPU_MODULATE);
    }
    if (!offscreenShadow && world && RENDER_DEBUG == 2) {
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_REPLACE);
    } else if (!offscreenShadow && world && RENDER_DEBUG == 3) {
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_REPLACE);
    } else if (!offscreenShadow && world && RENDER_DEBUG == 5) {
        // Fog amount as grey, opaque
        C3D_TexEnvSrc(environment, C3D_Both, GPU_TEXTURE1, GPU_CONSTANT, GPU_CONSTANT);
        C3D_TexEnvOpRgb(environment, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR);
        C3D_TexEnvSrc(environment, C3D_Alpha, GPU_CONSTANT, GPU_CONSTANT, GPU_CONSTANT);
        C3D_TexEnvFunc(environment, C3D_Both, GPU_REPLACE);
        C3D_TexEnvColor(environment, 0xffffffff);
        fog = false;
    }
    environment = &stages[1];
    C3D_TexEnvInit(environment);
    if (fog) {
        // fog * amount + previous * (1 - amount)
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_CONSTANT, GPU_PREVIOUS, GPU_TEXTURE1);
        C3D_TexEnvOpRgb(environment, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_INTERPOLATE);
        C3D_TexEnvColor(environment, CombinerColor(fogColor));
    }
    for (int unit = 2; unit < 6; unit++)
        C3D_TexEnvInit(&stages[unit]);
    for (int unit = 0; unit < 6; unit++)
        SetStage(c, unit, stages[unit]);
    // Save stages 0-3 as the base chain for RestoreBaseStages
    memcpy(c.baseStages, stages, 4 * sizeof(C3D_TexEnv));
    c.passStages = false;
    c.passDualTex = false;
    c.native.fog = fog;
    c.native.fogColor = fogColor;
    c.native.opaqueTex = opaqueTex;
    c.native.alphaOnly = alphaOnly;
    c.native.offscreenShadow = offscreenShadow;
    c.native.fixedValid = true;
    c.native.pedCombinerValid = false;
    if (c.main)
        PortCountersChange(PORT_CHANGE_COMBINER);
}

// Configure TEV stages for matte PICA200 per-fragment ped diffuse lighting and fog.
void ApplyPedCombiner(RenderContext &c, bool fog, bool opaqueTex)
{
    RwUInt32 fogColor = fog ? c.state.fogColor : 0;
    if (c.native.pedCombinerValid && c.native.pedCombinerFog == fog && c.native.pedCombinerFogColor == fogColor &&
        c.native.pedCombinerOpaqueTex == opaqueTex) {
        return;
    }
    C3D_TexEnv stages[6];
    // Stage 0: fragment diffuse+ambient plus zeroed vertex color; alpha from material/texture.
    C3D_TexEnv *env = &stages[0];
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_RGB, GPU_FRAGMENT_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(env, C3D_RGB, GPU_ADD);
    if (opaqueTex) {
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
    } else {
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
    }
    // Stage 1: modulate diffuse albedo texture by smooth per-pixel light.
    env = &stages[1];
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE0, GPU_PREVIOUS, GPU_PREVIOUS);
    C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
    // Stage 2: linear fog.
    env = &stages[2];
    C3D_TexEnvInit(env);
    if (fog) {
        C3D_TexEnvSrc(env, C3D_RGB, GPU_CONSTANT, GPU_PREVIOUS, GPU_TEXTURE1);
        C3D_TexEnvOpRgb(env, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
        C3D_TexEnvColor(env, CombinerColor(fogColor));
    }
    for (int unit = 3; unit < 6; unit++)
        C3D_TexEnvInit(&stages[unit]);
    for (int unit = 0; unit < 6; unit++)
        SetStage(c, unit, stages[unit]);
    c.passStages = false;
    c.passDualTex = false;
    c.native.fixedValid = false;
    c.native.pedCombinerValid = true;
    c.native.pedCombinerFog = fog;
    c.native.pedCombinerFogColor = fogColor;
    c.native.pedCombinerOpaqueTex = opaqueTex;
    if (c.main)
        PortCountersChange(PORT_CHANGE_COMBINER);
}

// D3D9 culls clockwise as back faces
// - the tilted projection keeps the winding
GPU_CULLMODE CullMode(RwCullMode mode)
{
    switch (mode) {
    case rwCULLMODECULLBACK:
        return GPU_CULL_BACK_CCW;
    case rwCULLMODECULLFRONT:
        return GPU_CULL_FRONT_CCW;
    default:
        return GPU_CULL_NONE;
    }
}

void ApplyCull(RenderContext &c, GPU_CULLMODE mode)
{
    if (c.native.cullValid && c.native.cullMode == mode)
        return;
    SetCull(c, mode);
    c.native.cullMode = mode;
    c.native.cullValid = true;
    if (c.main)
        PortCountersChange(PORT_CHANGE_CULL);
}

inline __attribute__((always_inline)) void ApplyStateBesideTexture(RenderContext &c, const ResolvedTexture &texture,
                                                                   bool world, bool fog, GPU_CULLMODE cull,
                                                                   bool blendPass, bool applyCombiner)
{
    if (applyCombiner)
        ApplyCombiner(c, fog, world, texture.opaqueTex, texture.alphaOnly);
    ApplyCull(c, cull);

    bool blend = c.state.vertexAlpha || texture.alpha;
    // Disable alpha blending on world draws when the blend pass toggle is off
    bool blended = blend && blendPass;
    if (!c.native.blendValid || (c.stateDirty & STATE_DIRTY_BLEND) || blended != c.native.blended) {
        GPU_BLENDFACTOR sourceBlend = blended ? BlendFactor(c.state.sourceBlend) : GPU_ONE;
        GPU_BLENDFACTOR destBlend = blended ? BlendFactor(c.state.destBlend) : GPU_ZERO;
        if (!c.native.blendValid || sourceBlend != c.native.sourceBlend || destBlend != c.native.destBlend) {
            SetBlend(c, sourceBlend, destBlend);
            c.native.sourceBlend = sourceBlend;
            c.native.destBlend = destBlend;
            c.native.blendValid = true;
            if (c.main)
                PortCountersChange(PORT_CHANGE_BLEND);
        }
        c.native.blended = blended;
        c.stateDirty &= (u8)~STATE_DIRTY_BLEND;
    }

    bool alphaTest = c.state.alphaFunction != rwALPHATESTFUNCTIONALWAYS && blend;
    if (!c.native.alphaValid || (c.stateDirty & STATE_DIRTY_ALPHA) || alphaTest != c.native.alphaTest) {
        GPU_TESTFUNC alphaFunction = TestFunction(c.state.alphaFunction);
        int alphaReference = (int)c.state.alphaReference;
        if (!c.native.alphaValid || alphaTest != c.native.alphaTest || alphaFunction != c.native.alphaFunction ||
            alphaReference != c.native.alphaReference) {
            SetAlphaTest(c, alphaTest, alphaFunction, alphaReference);
            c.native.alphaTest = alphaTest;
            c.native.alphaFunction = alphaFunction;
            c.native.alphaReference = alphaReference;
            c.native.alphaValid = true;
            if (c.main)
                PortCountersChange(PORT_CHANGE_ALPHA);
        }
        c.stateDirty &= (u8)~STATE_DIRTY_ALPHA;
    }

    if (!c.native.depthValid || (c.stateDirty & STATE_DIRTY_DEPTH)) {
        // Depth is reversed: near 1, far 0
        GPU_TESTFUNC depthFunction = c.state.depthTest ? GPU_GEQUAL : GPU_ALWAYS;
        GPU_WRITEMASK writeMask =
            (GPU_WRITEMASK)((c.state.colorWriteMask & GPU_WRITE_COLOR) | (c.state.depthWrite ? GPU_WRITE_DEPTH : 0));
        if (!c.native.depthValid || c.state.depthTest != c.native.depthTest || depthFunction != c.native.depthFunction ||
            writeMask != c.native.writeMask) {
            SetDepthTest(c, c.state.depthTest, depthFunction, writeMask);
            c.native.depthTest = c.state.depthTest;
            c.native.depthFunction = depthFunction;
            c.native.writeMask = writeMask;
            c.native.depthValid = true;
            if (c.main)
                PortCountersChange(PORT_CHANGE_DEPTH);
        }
        c.stateDirty &= (u8)~STATE_DIRTY_DEPTH;
    }

    if (!c.native.stencilValid || (c.stateDirty & STATE_DIRTY_STENCIL)) {
        if (!c.native.stencilValid || c.state.stencil || c.native.stencil) {
            GPU_TESTFUNC stencilFunction = StencilFunction(c.state.stencilFunction);
            GPU_STENCILOP stencilFail = StencilOperation(c.state.stencilFail);
            GPU_STENCILOP stencilZFail = StencilOperation(c.state.stencilZFail);
            GPU_STENCILOP stencilPass = StencilOperation(c.state.stencilPass);
            int stencilReference = c.state.stencilReference & 0xff;
            int stencilMask = (int)(c.state.stencilMask & 0xff);
            int stencilWriteMask = (int)(c.state.stencilWriteMask & 0xff);
            if (!c.native.stencilValid || c.state.stencil != c.native.stencil ||
                stencilFunction != c.native.stencilFunction || stencilReference != c.native.stencilReference ||
                stencilMask != c.native.stencilMask || stencilWriteMask != c.native.stencilWriteMask ||
                stencilFail != c.native.stencilFail || stencilZFail != c.native.stencilZFail ||
                stencilPass != c.native.stencilPass) {
                SetStencil(c, c.state.stencil, stencilFunction, stencilReference, stencilMask, stencilWriteMask,
                           stencilFail, stencilZFail, stencilPass);
                c.native.stencil = c.state.stencil;
                c.native.stencilFunction = stencilFunction;
                c.native.stencilReference = stencilReference;
                c.native.stencilMask = stencilMask;
                c.native.stencilWriteMask = stencilWriteMask;
                c.native.stencilFail = stencilFail;
                c.native.stencilZFail = stencilZFail;
                c.native.stencilPass = stencilPass;
                c.native.stencilValid = true;
                if (c.main)
                    PortCountersChange(PORT_CHANGE_STENCIL);
            }
        }
        c.stateDirty &= (u8)~STATE_DIRTY_STENCIL;
    }
}

void ApplyResolvedRenderState(RenderContext &c, const ResolvedTexture &texture, bool world, bool fog,
                              GPU_CULLMODE cull, bool blendPass, bool applyCombiner = true)
{
    ApplyTexture(c, texture);
    ApplyStateBesideTexture(c, texture, world, fog, cull, blendPass, applyCombiner);
}

void ApplyRenderState(RenderContext &c, const DrawTexture &texture, bool world, bool applyCombiner = true)
{
    if (c.main && frameActive)
        NoteVramTextureUse(texture.data);
    GPU_CULLMODE cull = world ? CullMode(c.state.cullMode) : GPU_CULL_NONE;
#ifdef GTASA_3DS_TEST_HARNESS
    if (world && vpath.cull)
        cull = vpath.cull == 1 ? CullMode(rwCULLMODECULLBACK) : GPU_CULL_NONE;
#endif
    ResolvedTexture resolved;
    ResolveTexture(texture, resolved);
    ApplyResolvedRenderState(c, resolved, world, world && FogStage(c), cull,
                             !world || PortDrawPassOn(PORT_PASS_BLEND), applyCombiner);
}

void SendVertex(const RwIm2DVertex *input, const PortCameraCopyLayout *uvRemap = NULL)
{
    C3D_ImmSendAttrib(input->x, input->y, input->z, 1.0f);
    C3D_ImmSendAttrib((float)(input->emissiveColor & 0xff), (float)((input->emissiveColor >> 8) & 0xff),
                      (float)((input->emissiveColor >> 16) & 0xff), (float)((input->emissiveColor >> 24) & 0xff));
    float u = input->u;
    float v = input->v;
    if (uvRemap)
        PortCameraCopyRemapUV(*uvRemap, u, v, &u, &v);
    C3D_ImmSendAttrib(u, v, 0.0f, 1.0f);
}

GPU_Primitive_t PrimitiveType(RwPrimitiveType type)
{
    switch (type) {
    case rwPRIMTYPETRISTRIP:
        return GPU_TRIANGLE_STRIP;
    case rwPRIMTYPETRIFAN:
        return GPU_TRIANGLE_FAN;
    default:
        return GPU_TRIANGLES;
    }
}

RwInt32 ListedVertex(RwPrimitiveType type, RwInt32 i)
{
    RwInt32 triangle = i / 3;
    RwInt32 corner = i % 3;
    if (type == rwPRIMTYPETRIFAN)
        return corner ? triangle + corner : 0;
    if (type == rwPRIMTYPETRISTRIP && (triangle & 1) && corner < 2)
        return triangle + 1 - corner;
    return type == rwPRIMTYPETRILIST ? i : triangle + corner;
}

// Compute one physical screen pixel width in current Im2D projection X units
float Im2DPixelX()
{
    if (bottomPassActive || im2dProjectionOffscreen)
        return 1.0f;
    float span = im2dProjectionRight - im2dProjectionLeft;
    return span > 0.0f ? span / (float)DISPLAY_WIDTH : 1.0f;
}

void CopyIm2DVertices(RwIm2DVertex *out, const RwIm2DVertex *vertices, RwInt32 count,
                      const PortCameraCopyLayout *uvRemap)
{
    memcpy(out, vertices, (size_t)count * sizeof(RwIm2DVertex));
    if (uvRemap) {
        for (RwInt32 i = 0; i < count; i++)
            PortCameraCopyRemapUV(*uvRemap, out[i].u, out[i].v, &out[i].u, &out[i].v);
    }
}

void CopyIm2DVertex(RwIm2DVertex &out, const RwIm2DVertex &input, const PortCameraCopyLayout *uvRemap)
{
    out = input;
    if (uvRemap)
        PortCameraCopyRemapUV(*uvRemap, input.u, input.v, &out.u, &out.v);
}

// Submit Im2D primitives straight from 28-byte RwIm2DVertex transient buffers and index lists.
bool DrawIm2DBuffer(RenderContext &c, RwPrimitiveType type, const RwIm2DVertex *vertices,
                    const RwImVertexIndex *indices, RwInt32 numVertices, RwInt32 count,
                    const PortCameraCopyLayout *uvRemap)
{
    RwInt32 triangles = PortIm2DTriangleCount(type, count);
    // Nothing to draw, as on the GPU
    if (triangles <= 0)
        return true;
    RwInt32 listed = triangles * 3;
    RwIm2DVertex *out = NULL;
    const RwUInt16 *drawIndices = NULL;
    u32 indexPhys = 0;

    if (PortIm2DIsExpandedPrimitive(type)) {
        out = (RwIm2DVertex *)PortRenderTransientAlloc((size_t)listed * sizeof(RwIm2DVertex));
        if (!out)
            return false;
        float pixelX = Im2DPixelX();
        RwInt32 primitives = PortIm2DPrimitiveCount(type, count);
        for (RwInt32 p = 0; p < primitives; p++) {
            RwIm2DVertex *quad = out + p * 6;
            PortIm2DExpandPrimitive(type, vertices, indices, p, pixelX, 1.0f, quad);
            if (uvRemap) {
                for (int k = 0; k < 6; k++)
                    PortCameraCopyRemapUV(*uvRemap, quad[k].u, quad[k].v, &quad[k].u, &quad[k].v);
            }
        }
    } else if (!indices && type == rwPRIMTYPETRILIST) {
        out = (RwIm2DVertex *)PortRenderTransientAlloc((size_t)listed * sizeof(RwIm2DVertex));
        if (!out)
            return false;
        CopyIm2DVertices(out, vertices, listed, uvRemap);
    } else if (!indices && (type == rwPRIMTYPETRIFAN || type == rwPRIMTYPETRISTRIP) && im2dFanIndices &&
               im2dStripIndices && count <= MAX_VERTICES) {
        out = (RwIm2DVertex *)PortRenderTransientAlloc((size_t)count * sizeof(RwIm2DVertex));
        if (!out)
            return false;
        CopyIm2DVertices(out, vertices, count, uvRemap);
        drawIndices = type == rwPRIMTYPETRIFAN ? im2dFanIndices : im2dStripIndices;
        indexPhys = type == rwPRIMTYPETRIFAN ? Im2DFanIndicesPhys() : Im2DStripIndicesPhys();
    } else if (indices && type == rwPRIMTYPETRILIST && numVertices > 0 && numVertices <= listed) {
        const size_t vertsBytes = (size_t)numVertices * sizeof(RwIm2DVertex);
        const size_t alignedVerts = (vertsBytes + 15u) & ~(size_t)15u;
        const size_t indicesBytes = (size_t)listed * sizeof(RwUInt16);
        RwUInt8 *raw = (RwUInt8 *)PortRenderTransientAlloc(alignedVerts + indicesBytes);
        if (!raw)
            return false;
        out = (RwIm2DVertex *)raw;
        RwUInt16 *outIndices = (RwUInt16 *)(raw + alignedVerts);
        CopyIm2DVertices(out, vertices, numVertices, uvRemap);
        memcpy(outIndices, indices, indicesBytes);
        drawIndices = outIndices;
        indexPhys = TransientPhysAddr(outIndices);
    } else if (indices && (type == rwPRIMTYPETRIFAN || type == rwPRIMTYPETRISTRIP) && im2dFanIndices &&
               im2dStripIndices && count <= MAX_VERTICES) {
        out = (RwIm2DVertex *)PortRenderTransientAlloc((size_t)count * sizeof(RwIm2DVertex));
        if (!out)
            return false;
        for (RwInt32 i = 0; i < count; i++)
            CopyIm2DVertex(out[i], vertices[indices[i]], uvRemap);
        drawIndices = type == rwPRIMTYPETRIFAN ? im2dFanIndices : im2dStripIndices;
        indexPhys = type == rwPRIMTYPETRIFAN ? Im2DFanIndicesPhys() : Im2DStripIndicesPhys();
    } else {
        out = (RwIm2DVertex *)PortRenderTransientAlloc((size_t)listed * sizeof(RwIm2DVertex));
        if (!out)
            return false;
        if (type == rwPRIMTYPETRILIST) {
            for (RwInt32 i = 0; i < listed; i++)
                CopyIm2DVertex(out[i], vertices[indices ? indices[i] : i], uvRemap);
        } else {
            for (RwInt32 i = 0; i < listed; i++) {
                RwInt32 source = ListedVertex(type, i);
                CopyIm2DVertex(out[i], vertices[indices ? indices[source] : source], uvRemap);
            }
        }
    }

    if (c.direct.active) {
        const u32 vertPhys = TransientPhysAddr(out);
        if (!c.direct.lost && DirectRoom(c, 96) && vertPhys >= BUFFER_BASE &&
            (!drawIndices || indexPhys >= BUFFER_BASE)) {
            if (!c.direct.bufferValid) {
                u32 buffers[36] = {0};
                buffers[0] = vertPhys - BUFFER_BASE;
                buffers[1] = IM2D_BUFFER_PERMUTATION;
                buffers[2] = IM2D_BUFFER_CONFIG;
                Emit(c, GPUREG_ATTRIBBUFFERS_LOC, 0xF, BUFFER_BASE >> 3);
                EmitWrites(c, GPUREG_ATTRIBBUFFER0_OFFSET, true, buffers, 36);
                c.direct.bufferValid = true;
                c.direct.vertexBuffer = out;
                c.direct.bufferStride = PORT_IM2D_VERTEX_BYTES;
            } else {
                Emit(c, GPUREG_ATTRIBBUFFER0_OFFSET, 0xF, vertPhys - BUFFER_BASE);
                c.direct.vertexBuffer = out;
                if (c.direct.bufferStride != PORT_IM2D_VERTEX_BYTES) {
                    u32 layout[2] = {IM2D_BUFFER_PERMUTATION, IM2D_BUFFER_CONFIG};
                    EmitWrites(c, GPUREG_ATTRIBBUFFER0_CONFIG1, true, layout, 2);
                    c.direct.bufferStride = PORT_IM2D_VERTEX_BYTES;
                }
            }
            c.native.bufferValid = false;
            if (c.main)
                PortCountersChange(PORT_CHANGE_BUFFER);
            u8 units = (u8)(c.boundUnits | BIT(0));
            if (c.direct.cachePending || c.direct.units != units) {
                if (c.direct.units != units) {
                    Emit(c, GPUREG_TEXUNIT_CONFIG, 0x1, units);
                    c.direct.units = units;
                }
                Emit(c, GPUREG_TEXUNIT_CONFIG, 0x4, BIT(16));
                c.direct.cachePending = false;
            }
            WriteDirectBools(c);
            if (drawIndices) {
                Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x2, GPU_GEOMETRY_PRIM);
                Emit(c, GPUREG_RESTART_PRIMITIVE, 0xF, 1);
                Emit(c, GPUREG_INDEXBUFFER_CONFIG, 0xF,
                     (indexPhys - BUFFER_BASE) | ((u32)C3D_UNSIGNED_SHORT << 31));
                Emit(c, GPUREG_NUMVERTICES, 0xF, (u32)listed);
                Emit(c, GPUREG_VERTEX_OFFSET, 0xF, 0);
                Emit(c, GPUREG_GEOSTAGE_CONFIG, 0x2, 0x100);
                Emit(c, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0x100);
                Emit(c, GPUREG_START_DRAW_FUNC0, 0x1, 0);
                Emit(c, GPUREG_DRAWELEMENTS, 0xF, 1);
                Emit(c, GPUREG_START_DRAW_FUNC0, 0x1, 1);
                Emit(c, GPUREG_GEOSTAGE_CONFIG, 0x2, 0);
                Emit(c, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0);
                Emit(c, GPUREG_VTX_FUNC, 0xF, 1);
                Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
                Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
            } else {
                Emit(c, GPUREG_PRIMITIVE_CONFIG, 0x2, GPU_TRIANGLES);
                Emit(c, GPUREG_RESTART_PRIMITIVE, 0xF, 1);
                Emit(c, GPUREG_INDEXBUFFER_CONFIG, 0xF, 0x80000000u);
                Emit(c, GPUREG_NUMVERTICES, 0xF, (u32)listed);
                Emit(c, GPUREG_VERTEX_OFFSET, 0xF, 0);
                Emit(c, GPUREG_GEOSTAGE_CONFIG2, 0x1, 1);
                Emit(c, GPUREG_START_DRAW_FUNC0, 0x1, 0);
                Emit(c, GPUREG_DRAWARRAYS, 0xF, 1);
                Emit(c, GPUREG_START_DRAW_FUNC0, 0x1, 1);
                Emit(c, GPUREG_GEOSTAGE_CONFIG2, 0x1, 0);
                Emit(c, GPUREG_VTX_FUNC, 0xF, 1);
            }
            c.direct.drawn = true;
            return true;
        }
        ExitDirect(c);
    }
    if (!c.native.scissorValid)
        ApplyScissor(c, !bottomPassActive && !c.view.offscreenTarget &&
                            (im2dProjectionLeft < 0.0f || im2dProjectionRight > DISPLAY_WIDTH));

    C3D_BufInfo *buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, out, sizeof(RwIm2DVertex), PORT_IM2D_BUFFER_COMPONENTS, PORT_IM2D_BUFFER_PERMUTATION);
    // The world paths bind theirs again
    c.native.bufferValid = false;
    c.direct.bufferValid = false;
    if (c.main)
        PortCountersChange(PORT_CHANGE_BUFFER);
    if (drawIndices)
        C3D_DrawElements(GPU_TRIANGLES, listed, C3D_UNSIGNED_SHORT, drawIndices);
    else
        C3D_DrawArrays(GPU_TRIANGLES, 0, listed);
    return true;
}

void DrawIm2D(RenderContext &c, RwPrimitiveType type, const RwIm2DVertex *vertices, const RwImVertexIndex *indices,
              RwInt32 numVertices, RwInt32 count, const PortCameraCopyLayout *uvRemap)
{
    if (im2dBuffer && DrawIm2DBuffer(c, type, vertices, indices, numVertices, count, uvRemap))
        return;
    // Record transient ring exhaustion and fall back to immediate Im2D submission
    if (im2dBuffer)
        im2dRingRefused++;
    if (c.direct.active)
        ExitDirect(c);
    if (!ReserveCommands(c, count))
        return;
    if (PortIm2DIsExpandedPrimitive(type)) {
        RwInt32 primitives = PortIm2DPrimitiveCount(type, count);
        if (primitives <= 0)
            return;
        float pixelX = Im2DPixelX();
        C3D_ImmDrawBegin(GPU_TRIANGLES);
        for (RwInt32 p = 0; p < primitives; p++) {
            RwIm2DVertex quad[6];
            PortIm2DExpandPrimitive(type, vertices, indices, p, pixelX, 1.0f, quad);
            for (int k = 0; k < 6; k++)
                SendVertex(&quad[k], uvRemap);
        }
        C3D_ImmDrawEnd();
        return;
    }
    C3D_ImmDrawBegin(PrimitiveType(type));
    for (RwInt32 i = 0; i < count; i++)
        SendVertex(&vertices[indices ? indices[i] : i], uvRemap);
    C3D_ImmDrawEnd();
}

#ifdef GTASA_3DS_RUN_REPORTS
void CountType(unsigned long *types, RwPrimitiveType type)
{
    types[type >= rwPRIMTYPELINELIST && type <= rwPRIMTYPEPOINTLIST ? type : 0]++;
}
#else
void CountType(unsigned long *, RwPrimitiveType) {}
#endif

// Skip and count a camera-texture draw lacking a copy
bool SkipCameraTextureWithData(RenderContext &c, RwRaster *raster, const RasterData *data)
{
    if (!CameraTexture(raster) || CameraCopyLayoutData(data) || HasOffscreenTargetData(data))
        return false;
    c.frameStats.cameraTextureDraws++;
    return true;
}

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
bool FxBlended(const RenderState &state, bool vertexAlpha)
{
    return vertexAlpha || state.sourceBlend != rwBLENDONE || state.destBlend != rwBLENDZERO;
}

PortFxClass FxClass()
{
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_RENDER_STAGES)
    return PortFxClassCurrent(PortRenderStageCurrent());
#else
    return PortFxClassCurrent(PORT_RENDER_OTHER);
#endif
}

unsigned FxTriangles(RwPrimitiveType type, RwUInt32 count)
{
    if (type == rwPRIMTYPETRILIST)
        return count / 3;
    if (type == rwPRIMTYPETRISTRIP || type == rwPRIMTYPETRIFAN)
        return count > 2 ? count - 2 : 0;
    return 0;
}

void Im2DClip(const RwIm2DVertex &vertex, float clip[4])
{
    clip[0] = 2.0f * (vertex.x - im2dProjectionLeft) / (im2dProjectionRight - im2dProjectionLeft) - 1.0f;
    clip[1] = 1.0f - 2.0f * vertex.y / DISPLAY_HEIGHT;
    clip[2] = vertex.z;
    clip[3] = 1.0f;
}

bool MeterIm2D(RenderContext &c, RwPrimitiveType type, const RwIm2DVertex *vertices, const RwImVertexIndex *indices,
               RwUInt32 count)
{
    if (c.view.offscreenTarget)
        return true;
    if (!FxBlended(c.state, c.state.vertexAlpha))
        return true;
    PortFxClass cls = FxClass();
    unsigned triangles = (unsigned)PortIm2DTriangleCount(type, (RwInt32)count);
    if (!PortFxClassDraw(cls, triangles))
        return false;
    if (!PortFxMeterOn() || !triangles)
        return true;
    float screens = 0.0f;
    if (PortIm2DIsExpandedPrimitive(type)) {
        float pixelX = Im2DPixelX();
        RwInt32 primitives = PortIm2DPrimitiveCount(type, (RwInt32)count);
        for (RwInt32 p = 0; p < primitives; p++) {
            RwIm2DVertex quad[6];
            PortIm2DExpandPrimitive(type, vertices, indices, p, pixelX, 1.0f, quad);
            for (int tri = 0; tri < 2; tri++) {
                float clip[3][4];
                for (int corner = 0; corner < 3; corner++)
                    Im2DClip(quad[tri * 3 + corner], clip[corner]);
                screens += PortFxTriangleScreens(clip[0], clip[1], clip[2]);
            }
        }
    } else {
        for (unsigned triangle = 0; triangle < triangles; triangle++) {
            float clip[3][4];
            for (unsigned corner = 0; corner < 3; corner++) {
                RwUInt32 listed = triangle * 3 + corner;
                RwUInt32 source = (RwUInt32)ListedVertex(type, (RwInt32)listed);
                const RwIm2DVertex &vertex = vertices[indices ? indices[source] : source];
                Im2DClip(vertex, clip[corner]);
            }
            screens += PortFxTriangleScreens(clip[0], clip[1], clip[2]);
        }
    }
    PortFxClassFill(cls, screens);
    return true;
}

void Im3DClip(const RxObjSpace3DVertex &vertex, const RwMatrix *ltm, float clip[4])
{
    float relative[3];
    const float input[3] = {vertex.objVertex.x, vertex.objVertex.y, vertex.objVertex.z};
    const float origin[3] = {mainContext.view.origin.x, mainContext.view.origin.y, mainContext.view.origin.z};
    for (int i = 0; i < 3; i++) {
        relative[i] = input[i] - origin[i];
        // RenderWare RwMatrix rows store right, up, at, and pos in contiguous order
        if (ltm)
            relative[i] = (&ltm->right.x)[i] * input[0] + (&ltm->up.x)[i] * input[1] + (&ltm->at.x)[i] * input[2] +
                          (&ltm->pos.x)[i] - origin[i];
    }
    float view[3];
    for (int i = 0; i < 3; i++)
        view[i] = mainContext.view.rotation[i][0] * relative[0] + mainContext.view.rotation[i][1] * relative[1] +
                  mainContext.view.rotation[i][2] * relative[2];
    const C3D_Mtx &projection = mainContext.view.projection[0];
    for (int i = 0; i < 4; i++)
        clip[i] = projection.r[i].x * view[0] + projection.r[i].y * view[1] + projection.r[i].z * view[2] +
                  projection.r[i].w;
}
#endif

inline bool IsIdentity3x3(const float m[3][3])
{
    return m[0][0] == 1.0f && m[0][1] == 0.0f && m[0][2] == 0.0f &&
           m[1][0] == 0.0f && m[1][1] == 1.0f && m[1][2] == 0.0f &&
           m[2][0] == 0.0f && m[2][1] == 0.0f && m[2][2] == 1.0f;
}

void UploadNormalMatrix(RenderContext &c)
{
    C3D_FVec rows[3];
    for (int i = 0; i < 3; i++) {
        rows[i].x = c.objectModel[0][i];
        rows[i].y = c.objectModel[1][i];
        rows[i].z = c.objectModel[2][i];
        rows[i].w = 0.0f;
    }
    SetFloatUniforms(c, worldUniforms.normalMatrix, rows, 3);
    c.objectNormalsValid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(3);
}

void UploadCameraNormalMatrix(RenderContext &c)
{
    C3D_FVec rows[3];
    if (IsIdentity3x3(c.objectModel)) {
        for (int i = 0; i < 3; i++) {
            rows[i].x = c.view.rotation[i][0];
            rows[i].y = c.view.rotation[i][1];
            rows[i].z = c.view.rotation[i][2];
            rows[i].w = 0.0f;
        }
    } else {
        float cameraNormal[3][3];
        PortCameraNormalMatrix(c.view.rotation, c.objectModel, cameraNormal);
        for (int i = 0; i < 3; i++) {
            rows[i].x = cameraNormal[i][0];
            rows[i].y = cameraNormal[i][1];
            rows[i].z = cameraNormal[i][2];
            rows[i].w = 0.0f;
        }
    }
    SetFloatUniforms(c, worldUniforms.cameraNormalMatrix, rows, 3);
    c.objectCameraNormalsValid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(3);
}

inline bool CanUseWorldMvp(const RenderContext &c, bool grass, bool pedFrag, bool locals, bool cameraNormal, bool rows)
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (gpuCost.world != WORLD_START)
        return false;
#endif
    return worldUniforms.mvp >= 0 && worldUniforms.useMvp >= 0x68 && c.activeProgram == PROGRAM_WORLD &&
           c.view.perspective && c.view.eyes == 1 && !grass && !pedFrag && !locals && !cameraNormal && !rows;
}

void UploadMvpMatrix(RenderContext &c)
{
    C3D_FVec rows[4];
    if (c.view.viewProjValid && !c.objectModelViewValid) {
        const float (*m)[3] = c.objectModel;
        float effT[3];
        if (c.objectUnpacked) {
            effT[0] = c.objectTranslation[0];
            effT[1] = c.objectTranslation[1];
            effT[2] = c.objectTranslation[2];
        } else {
            effT[0] = c.objectTranslation[0] + m[0][0] * c.objectPosOffset[0] + m[1][0] * c.objectPosOffset[1] +
                      m[2][0] * c.objectPosOffset[2];
            effT[1] = c.objectTranslation[1] + m[0][1] * c.objectPosOffset[0] + m[1][1] * c.objectPosOffset[1] +
                      m[2][1] * c.objectPosOffset[2];
            effT[2] = c.objectTranslation[2] + m[0][2] * c.objectPosOffset[0] + m[1][2] * c.objectPosOffset[1] +
                      m[2][2] * c.objectPosOffset[2];
        }
        const float *vp0 = c.view.viewProj[0];
        const float *vp1 = c.view.viewProj[1];
        const float *r2 = c.view.rotation[2];
        if (c.objectUnpacked && c.objectIdentity) {
            rows[0].x = vp0[0];
            rows[0].y = vp0[1];
            rows[0].z = vp0[2];
            rows[1].x = vp1[0];
            rows[1].y = vp1[1];
            rows[1].z = vp1[2];
            rows[3].x = r2[0];
            rows[3].y = r2[1];
            rows[3].z = r2[2];
        } else if (c.objectUnpacked) {
            rows[0].x = vp0[0] * m[0][0] + vp0[1] * m[0][1] + vp0[2] * m[0][2];
            rows[0].y = vp0[0] * m[1][0] + vp0[1] * m[1][1] + vp0[2] * m[1][2];
            rows[0].z = vp0[0] * m[2][0] + vp0[1] * m[2][1] + vp0[2] * m[2][2];
            rows[1].x = vp1[0] * m[0][0] + vp1[1] * m[0][1] + vp1[2] * m[0][2];
            rows[1].y = vp1[0] * m[1][0] + vp1[1] * m[1][1] + vp1[2] * m[1][2];
            rows[1].z = vp1[0] * m[2][0] + vp1[1] * m[2][1] + vp1[2] * m[2][2];
            rows[3].x = r2[0] * m[0][0] + r2[1] * m[0][1] + r2[2] * m[0][2];
            rows[3].y = r2[0] * m[1][0] + r2[1] * m[1][1] + r2[2] * m[1][2];
            rows[3].z = r2[0] * m[2][0] + r2[1] * m[2][1] + r2[2] * m[2][2];
        } else {
            const float sx = c.objectPosScale[0];
            const float sy = c.objectPosScale[1];
            const float sz = c.objectPosScale[2];
            rows[0].x = (vp0[0] * m[0][0] + vp0[1] * m[0][1] + vp0[2] * m[0][2]) * sx;
            rows[0].y = (vp0[0] * m[1][0] + vp0[1] * m[1][1] + vp0[2] * m[1][2]) * sy;
            rows[0].z = (vp0[0] * m[2][0] + vp0[1] * m[2][1] + vp0[2] * m[2][2]) * sz;
            rows[1].x = (vp1[0] * m[0][0] + vp1[1] * m[0][1] + vp1[2] * m[0][2]) * sx;
            rows[1].y = (vp1[0] * m[1][0] + vp1[1] * m[1][1] + vp1[2] * m[1][2]) * sy;
            rows[1].z = (vp1[0] * m[2][0] + vp1[1] * m[2][1] + vp1[2] * m[2][2]) * sz;
            rows[3].x = (r2[0] * m[0][0] + r2[1] * m[0][1] + r2[2] * m[0][2]) * sx;
            rows[3].y = (r2[0] * m[1][0] + r2[1] * m[1][1] + r2[2] * m[1][2]) * sy;
            rows[3].z = (r2[0] * m[2][0] + r2[1] * m[2][1] + r2[2] * m[2][2]) * sz;
        }
        rows[0].w = vp0[0] * effT[0] + vp0[1] * effT[1] + vp0[2] * effT[2];
        rows[1].w = vp1[0] * effT[0] + vp1[1] * effT[1] + vp1[2] * effT[2];
        rows[3].w = r2[0] * effT[0] + r2[1] * effT[1] + r2[2] * effT[2];
        const float p2z = c.view.projection[0].r[2].z;
        const float p2w = c.view.projection[0].r[2].w;
        rows[2].x = p2z * rows[3].x;
        rows[2].y = p2z * rows[3].y;
        rows[2].z = p2z * rows[3].z;
        rows[2].w = p2z * rows[3].w + p2w;
    } else {
        EnsureObjectModelView(c);
        const C3D_Mtx &p = c.view.projection[0];
        const C3D_FVec *mv = c.objectModelView;
        // Sparse 12-mul fast path for standard tilted top-screen perspective projection.
        if (p.r[0].x == 0.0f && p.r[0].z == 0.0f && p.r[0].w == 0.0f && p.r[1].y == 0.0f && p.r[1].z == 0.0f &&
            p.r[1].w == 0.0f && p.r[2].x == 0.0f && p.r[2].y == 0.0f) {
            const float p0y = p.r[0].y;
            const float p1x = p.r[1].x;
            const float p2z = p.r[2].z;
            const float p2w = p.r[2].w;
            rows[0].x = p0y * mv[1].x;
            rows[0].y = p0y * mv[1].y;
            rows[0].z = p0y * mv[1].z;
            rows[0].w = p0y * mv[1].w;
            rows[1].x = p1x * mv[0].x;
            rows[1].y = p1x * mv[0].y;
            rows[1].z = p1x * mv[0].z;
            rows[1].w = p1x * mv[0].w;
            rows[2].x = p2z * mv[2].x;
            rows[2].y = p2z * mv[2].y;
            rows[2].z = p2z * mv[2].z;
            rows[2].w = p2z * mv[2].w + p2w;
        } else {
            for (int i = 0; i < 3; i++) {
                const float px = p.r[i].x;
                const float py = p.r[i].y;
                const float pz = p.r[i].z;
                rows[i].x = px * mv[0].x + py * mv[1].x + pz * mv[2].x;
                rows[i].y = px * mv[0].y + py * mv[1].y + pz * mv[2].y;
                rows[i].z = px * mv[0].z + py * mv[1].z + pz * mv[2].z;
                rows[i].w = px * mv[0].w + py * mv[1].w + pz * mv[2].w + p.r[i].w;
            }
        }
        // Perspective projection row 3 is (0, 0, 1, 0), so clip w equals view z directly.
        rows[3] = mv[2];
    }
    SetFloatUniforms(c, worldUniforms.mvp, rows, 4);
    c.objectMvpUploaded = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(4);
}

// Lazily upload MVP or modelview plus required normal matrices before a draw reads them.
inline void EnsureObjectTransform(RenderContext &c, bool useMvp, bool needNormals, bool needCameraNormals)
{
    if (!c.objectValid)
        return;
    if (useMvp) {
        if (!c.objectMvpUploaded)
            UploadMvpMatrix(c);
        if (needNormals && !c.objectNormalsValid)
            UploadNormalMatrix(c);
    } else {
        EnsureObjectModelView(c);
        if (!c.objectModelViewUploaded) {
            if (needNormals && !c.objectNormalsValid && worldUniforms.normalMatrix == worldUniforms.modelview + 3) {
                C3D_FVec rows[6];
                memcpy(rows, c.objectModelView, 3 * sizeof(C3D_FVec));
                for (int i = 0; i < 3; i++) {
                    rows[3 + i].x = c.objectModel[0][i];
                    rows[3 + i].y = c.objectModel[1][i];
                    rows[3 + i].z = c.objectModel[2][i];
                    rows[3 + i].w = 0.0f;
                }
                SetFloatUniforms(c, worldUniforms.modelview, rows, 6);
                c.objectModelViewUploaded = true;
                c.objectNormalsValid = true;
                c.worldUniformsCached = true;
                if (c.main)
                    PortCountersUniforms(6);
            } else {
                SetFloatUniforms(c, worldUniforms.modelview, c.objectModelView, 3);
                c.objectModelViewUploaded = true;
                c.worldUniformsCached = true;
                if (c.main)
                    PortCountersUniforms(3);
            }
        }
        if (needNormals && !c.objectNormalsValid)
            UploadNormalMatrix(c);
    }
    if (needCameraNormals && !c.objectCameraNormalsValid)
        UploadCameraNormalMatrix(c);
}

void SubmitFarOrMainObject(const float model[3][3], const float translation[3], const float posOffset[3],
                           const float posScale[3])
{
    if (farVerify.listActive && farVerify.recording) {
        FarAppendObject(model, translation, posOffset, posScale);
        if (farVerify.recording) {
            memcpy(mainContext.objectModel, model, sizeof(mainContext.objectModel));
            memcpy(mainContext.objectTranslation, translation, sizeof(mainContext.objectTranslation));
            memcpy(mainContext.objectPosOffset, posOffset, sizeof(mainContext.objectPosOffset));
            memcpy(mainContext.objectPosScale, posScale, sizeof(mainContext.objectPosScale));
            mainContext.objectLtmPtr = NULL;
            mainContext.objectViewSerial = mainContext.viewSerial;
            mainContext.objectUnpacked = posScale[0] == 1.0f && posScale[1] == 1.0f && posScale[2] == 1.0f &&
                                         posOffset[0] == 0.0f && posOffset[1] == 0.0f && posOffset[2] == 0.0f;
            mainContext.objectIdentity = mainContext.objectUnpacked && IsIdentity3x3(model);
            mainContext.objectValid = true;
            mainContext.objectModelViewValid = false;
            mainContext.objectModelViewUploaded = false;
            mainContext.objectMvpUploaded = false;
            mainContext.objectNormalsValid = false;
            mainContext.objectCameraNormalsValid = false;
            return;
        }
    } else {
        FarAppendObject(model, translation, posOffset, posScale);
    }
    SetObjectMatrix(mainContext, model, translation, posOffset, posScale);
}

inline void SetMaterialColor(RenderContext &c, RwRGBA color)
{
    u32 rgba;
    memcpy(&rgba, &color, sizeof(rgba));
    if (c.uniformCache.materialValid && c.uniformCache.materialRgba == rgba)
        return;
    C3D_FVec value;
    value.x = BYTE_TO_FLOAT[color.red];
    value.y = BYTE_TO_FLOAT[color.green];
    value.z = BYTE_TO_FLOAT[color.blue];
    value.w = BYTE_TO_FLOAT[color.alpha];
    SetFloatUniforms(c, worldUniforms.materialColor, &value, 1);
    c.uniformCache.material = value;
    c.uniformCache.materialRgba = rgba;
    c.uniformCache.materialValid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(1);
}

void SetUniform(RenderContext &c, int id, C3D_FVec &cached, bool &valid, float x, float y, float z, float w)
{
    C3D_FVec value;
    value.x = x;
    value.y = y;
    value.z = z;
    value.w = w;
    if (valid && !memcmp(&value, &cached, sizeof(value)))
        return;
    SetFloatUniforms(c, id, &value, 1);
    cached = value;
    valid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(1);
}

// Pack and cache world shader boolean flags as a bitmask before updating registers
void SetBoolUniforms(RenderContext &c, bool lit, bool directionals, bool dayNight, bool fog, bool locals,
                     bool infinityDepth, bool useMvp)
{
    u16 bits = (lit ? 1 : 0) | (directionals ? 2 : 0) | (dayNight ? 4 : 0) | (fog ? 8 : 0) | (locals ? 16 : 0) |
               (infinityDepth ? 32 : 0) | (useMvp ? 64 : 0);
    if (c.uniformCache.boolsValid && c.uniformCache.bools == bits)
        return;
    SetBoolUniform(c, worldUniforms.lit, lit);
    SetBoolUniform(c, worldUniforms.directionals, directionals);
    SetBoolUniform(c, worldUniforms.locals, locals);
    SetBoolUniform(c, worldUniforms.dayNight, dayNight);
    SetBoolUniform(c, worldUniforms.fog, fog);
    if (worldUniforms.stereoInfinity >= 0x68)
        SetBoolUniform(c, worldUniforms.stereoInfinity, infinityDepth);
    if (worldUniforms.useMvp >= 0x68)
        SetBoolUniform(c, worldUniforms.useMvp, useMvp);
    c.uniformCache.bools = bits;
    c.uniformCache.boolsValid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(1);
}

// World draw: split the command part before dropping when room is low.
bool ReserveWorldCommands(RenderContext &c)
{
    if (!PortCmdBufferHasRoom(PortGpuWords(c.writer), *c.writer.size, GX_WORDS_PER_WORLD_DRAW, GX_RESERVED_WORDS) &&
        c.main && frameActive)
        EnsurePartRoom(GX_WORDS_PER_WORLD_DRAW);
    if (PortCmdBufferHasRoom(PortGpuWords(c.writer), *c.writer.size, GX_WORDS_PER_WORLD_DRAW, GX_RESERVED_WORDS))
        return true;
    u32 needed = GX_WORDS_PER_WORLD_DRAW + GX_RESERVED_WORDS;
    if (!c.droppedDraws)
        PortDiagFailure("gx command buffer", NULL, (int)(needed * 4));
    c.droppedDraws++;
    return false;
}

// Skin draw: reserve command words for worst-case 24-bone palette uploads.
bool ReserveSkinCommands(RenderContext &c)
{
    if (!PortCmdBufferHasRoom(PortGpuWords(c.writer), *c.writer.size, GX_WORDS_PER_SKIN_DRAW, GX_RESERVED_WORDS) &&
        c.main && frameActive)
        EnsurePartRoom(GX_WORDS_PER_SKIN_DRAW);
    if (PortCmdBufferHasRoom(PortGpuWords(c.writer), *c.writer.size, GX_WORDS_PER_SKIN_DRAW, GX_RESERVED_WORDS))
        return true;
    u32 needed = GX_WORDS_PER_SKIN_DRAW + GX_RESERVED_WORDS;
    if (!c.droppedDraws)
        PortDiagFailure("gx command buffer", NULL, (int)(needed * 4));
    c.droppedDraws++;
    return false;
}

int Milli(float value)
{
    return (int)(value * 1000.0f + (value < 0.0f ? -0.5f : 0.5f));
}

// Debug builds: frame inputs and per-class state
// - colours and factors in thousandths
// - own file, replaced each frame
void ReportDebug(RenderContext &c)
{
    static const char *names[PORT_DRAW_CLASSES] = {"sector", "atomic", "building", "buildingDN", "im3d"};
    char path[160];
    char temporary[160];
    snprintf(path, sizeof(path), "%s/colour.log", PortGameUserDirectory());
    snprintf(temporary, sizeof(temporary), "%s/colour.tmp", PortGameUserDirectory());
    FILE *file = fopen(temporary, "wb");
    if (!file)
        return;
    char detail[400];
    PortPipeDescribeFrame(detail, sizeof(detail));
    fprintf(file, "colour frame: %s\n", detail);
    snprintf(detail, sizeof(detail), "clear=%u,%u,%u,%u mode=%ld fogScale=%d fogOffset=%d debug=%d",
             debugClearColor.red, debugClearColor.green, debugClearColor.blue, debugClearColor.alpha,
             (long)debugClearMode, Milli(c.view.fogScale * 1000.0f), Milli(c.view.fogOffset), RENDER_DEBUG);
    fprintf(file, "colour view: %s\n", detail);
    for (int i = 0; i < debugDrawCount; i++) {
        const DebugDraw &d = debugDraws[i];
        fprintf(file,
                "colour draw %d: %s vertex=%u,%u,%u,%u material=%u,%u,%u,%u lit=%d ambient=%d surfaceA=%d "
                "indices=%lu fog=%d valpha=%d tex=%d talpha=%d blend=%d/%d z=%d/%d\n",
                i, names[d.drawClass], d.vertex.red, d.vertex.green, d.vertex.blue, d.vertex.alpha, d.material.red,
                d.material.green, d.material.blue, d.material.alpha, d.lit, Milli(d.ambient),
                Milli(d.surfaceAmbient), (unsigned long)d.indices, d.fog, d.vertexAlpha, d.textured,
                d.textureAlpha, (int)d.sourceBlend, (int)d.destBlend, d.depthTest, d.depthWrite);
    }
    static const RwV3d ZERO_DIR = {0.0f, 0.0f, 0.0f};
    static const RwRGBAReal ZERO_COL = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int i = 0; i < PORT_DRAW_CLASSES; i++) {
        const DebugClass &record = debugClasses[i];
        if (!record.draws)
            continue;
        const RwV3d &dir0 = record.lights.directionals > 0 ? record.lights.direction[0] : ZERO_DIR;
        const RwRGBAReal &col0 = record.lights.directionals > 0 ? record.lights.color[0] : ZERO_COL;
        snprintf(detail, sizeof(detail),
                 "%s draws=%u lit=%d dirs=%d ambient=%d,%d,%d dir0=%d,%d,%d col0=%d,%d,%d surface=%d,%d "
                 "material=%u,%u,%u,%u balance=%d fog=%d valpha=%d talpha=%d tex=%d blend=%d/%d atest=%d/%lu "
                 "z=%d/%d cull=%d",
                 names[i], record.draws, record.lit, record.lights.directionals, Milli(record.lights.ambient.red),
                 Milli(record.lights.ambient.green), Milli(record.lights.ambient.blue),
                 Milli(dir0.x), Milli(dir0.y), Milli(dir0.z), Milli(col0.red), Milli(col0.green), Milli(col0.blue),
                 record.color.red, record.color.green, record.color.blue, record.color.alpha, Milli(record.balance),
                 record.fog, record.vertexAlpha, record.textureAlpha, record.textured, (int)record.sourceBlend,
                 (int)record.destBlend, (int)record.alphaFunction, (unsigned long)record.alphaReference,
                 record.depthTest, record.depthWrite, (int)record.cullMode);
        fprintf(file, "colour class: %s\n", detail);
    }
    fclose(file);
    // Whole files only: a capture may stop mid-write
    remove(path);
    rename(temporary, path);
    memset(debugClasses, 0, sizeof(debugClasses));
}

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
void Im3DClipCameraRelative(const float rel[3], float clip[4])
{
    float view[3];
    for (int i = 0; i < 3; i++)
        view[i] = mainContext.view.rotation[i][0] * rel[0] + mainContext.view.rotation[i][1] * rel[1] +
                  mainContext.view.rotation[i][2] * rel[2];
    const C3D_Mtx &projection = mainContext.view.projection[0];
    for (int i = 0; i < 4; i++)
        clip[i] = projection.r[i].x * view[0] + projection.r[i].y * view[1] + projection.r[i].z * view[2] +
                  projection.r[i].w;
}

void Im3DMeterEndpoint(const void *vertices, RwInt32 stride, RwUInt32 index, const RwMatrix *ltm, PortIm3DEndpoint *out)
{
    const RxObjSpace3DVertex &vertex = *(const RxObjSpace3DVertex *)((const RwUInt8 *)vertices + index * stride);
    const RwV3d &origin = mainContext.view.origin;
    float x = vertex.objVertex.x;
    float y = vertex.objVertex.y;
    float z = vertex.objVertex.z;
    if (ltm) {
        out->pos[0] = ltm->right.x * x + ltm->up.x * y + ltm->at.x * z + ltm->pos.x - origin.x;
        out->pos[1] = ltm->right.y * x + ltm->up.y * y + ltm->at.y * z + ltm->pos.y - origin.y;
        out->pos[2] = ltm->right.z * x + ltm->up.z * y + ltm->at.z * z + ltm->pos.z - origin.z;
    } else {
        out->pos[0] = x - origin.x;
        out->pos[1] = y - origin.y;
        out->pos[2] = z - origin.z;
    }
    out->u = 0.0f;
    out->v = 0.0f;
    memset(&out->color, 0, sizeof(out->color));
}
#endif

void LogPass(RenderContext &c, PassLog kind, RwTexture *texture, const RasterData *data)
{
    static const char *const kinds[PASS_LOGS] = {"env map at camera normal", "env map at second uv", "specular",
                                                  "env map without gpu texture"};
    static const char *const formats[] = {"rgba8", "rgb8", "rgba5551", "rgb565", "rgba4", "la8", "hilo8",
                                          "l8", "a8", "la4", "l4", "a4", "etc1", "etc1a4"};
    if (c.passLogged[kind])
        return;
    c.passLogged[kind] = true;
    char detail[128];
    if (data && data->allocated) {
        unsigned format = (unsigned)data->texture.fmt;
        snprintf(detail, sizeof(detail), "vehicle %s: %s %ux%u %s", kinds[kind], RwTextureGetName(texture),
                 (unsigned)data->texture.width, (unsigned)data->texture.height,
                 format < sizeof(formats) / sizeof(formats[0]) ? formats[format] : "?");
    } else {
        snprintf(detail, sizeof(detail), "vehicle %s%s%s", kinds[kind], texture ? ": " : "",
                 texture ? RwTextureGetName(texture) : "");
    }
    PortDiagEvent("renderer", detail);
}

// TEV constant: grey of a 0..1 factor
u32 CombinerGrey(float value)
{
    float scaled = value * 255.0f + 0.5f;
    u32 grey = scaled <= 0.0f ? 0 : scaled >= 255.0f ? 255 : (u32)scaled;
    return 0xff000000 | grey | (grey << 8) | (grey << 16);
}

// Env stages: map blended, added, or dual-layer cross-rippled water
// - the fog stage follows, then pass-through
void SetPassStages(RenderContext &c, const PortRenderPass &pass)
{
    if (pass.dualTex) {
        const bool sparkleOn = pass.waterSparkleColor != 0u && !PortVfxGetOldModelLimits() && !PortRenderStereoActive();
        const RwUInt32 sparkleColor = sparkleOn ? pass.waterSparkleColor : 0u;
        if (c.passStages && c.passDualTex && c.passDualOpaqueTex == c.native.opaqueTex && c.passFog == c.native.fog &&
            c.passFogColor == c.native.fogColor && c.passDualSparkleOn == sparkleOn &&
            c.passDualSparkleColor == sparkleColor)
            return;
        C3D_TexEnv stages[4];
        // Stage 0: average TU0 and TU2 equally to match two-pass cross-rippling water.
        C3D_TexEnv *env = &stages[0];
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE2, GPU_TEXTURE0, GPU_CONSTANT);
        C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
        if (c.native.opaqueTex) {
            C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
        } else {
            C3D_TexEnvSrc(env, C3D_Alpha, GPU_TEXTURE2, GPU_TEXTURE0, GPU_CONSTANT);
            C3D_TexEnvFunc(env, C3D_Alpha, GPU_INTERPOLATE);
        }
        C3D_TexEnvColor(env, Port3dsWaterDualLayerBlendConst());

        // Stage 1: modulate combined water ripple texels by wave-shaded vertex color.
        env = &stages[1];
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
        if (c.native.opaqueTex) {
            C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
        } else {
            C3D_TexEnvSrc(env, C3D_Alpha, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
        }

        int stageIdx = 2;
        if (sparkleOn) {
            // Stage 2: add subtle sun and sky crest shimmer from TU2 before fog.
            env = &stages[stageIdx++];
            C3D_TexEnvInit(env);
            C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE2, GPU_CONSTANT, GPU_PREVIOUS);
            C3D_TexEnvFunc(env, C3D_RGB, GPU_MULTIPLY_ADD);
            C3D_TexEnvColor(env, sparkleColor);
        }

        // Linear distance fog follows crest shimmer so distant water stays calm.
        if (c.native.fog) {
            env = &stages[stageIdx++];
            C3D_TexEnvInit(env);
            C3D_TexEnvSrc(env, C3D_RGB, GPU_CONSTANT, GPU_PREVIOUS, GPU_TEXTURE1);
            C3D_TexEnvOpRgb(env, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
            C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
            C3D_TexEnvColor(env, CombinerColor(c.native.fogColor));
        }
        for (; stageIdx < 4; stageIdx++)
            C3D_TexEnvInit(&stages[stageIdx]);
        for (int stage = 0; stage < 4; stage++)
            SetStage(c, stage, stages[stage]);
        c.passStages = true;
        c.passDualTex = true;
        c.passDualOpaqueTex = c.native.opaqueTex;
        c.passDualSparkleOn = sparkleOn;
        c.passDualSparkleColor = sparkleColor;
        c.native.pedCombinerValid = false;
        c.passBlend = 0.0f;
        c.passCoefficient = 0.0f;
        c.passDiffuseEnv = false;
        c.passFog = c.native.fog;
        c.passFogColor = c.native.fogColor;
        c.passHasBlend = false;
        c.passHasCoefficient = false;
        return;
    }

    // Reuse existing TEV stages and update only constant colours when blend toggles match
    u32 blendGrey = CombinerGrey(pass.blend);
    u32 coefficientGrey = CombinerGrey(pass.coefficient);
    bool hasBlend = pass.blend > 0.0f;
    bool hasCoefficient = pass.coefficient > 0.0f;
    if (c.passStages && !c.passDualTex && c.passFog == c.native.fog && c.passFogColor == c.native.fogColor &&
        c.passHasBlend == hasBlend && c.passHasCoefficient == hasCoefficient && c.passDiffuseEnv == pass.diffuseEnv) {
        int constant = 1;
        if (hasBlend)
            c.passChain[constant++].color = blendGrey;
        if (hasCoefficient)
            c.passChain[constant++].color = coefficientGrey;
        if (blendGrey != c.passBlendGrey || coefficientGrey != c.passCoefficientGrey) {
            for (int unit = 1; unit < constant; unit++)
                SetStage(c, unit, c.passChain[unit]);
        }
        c.passBlend = pass.blend;
        c.passCoefficient = pass.coefficient;
        c.passBlendGrey = blendGrey;
        c.passCoefficientGrey = coefficientGrey;
        return;
    }
    if (c.passDualTex) {
        SetStage(c, 0, c.baseStages[0]);
        c.passDualTex = false;
    }
    int stage = 1;
    C3D_TexEnv stages[4];
    C3D_TexEnv *environment;
    if (pass.blend > 0.0f) {
        // map * blend + previous * (1 - blend)
        environment = &stages[stage++];
        C3D_TexEnvInit(environment);
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_TEXTURE2, GPU_PREVIOUS, GPU_CONSTANT);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_INTERPOLATE);
        C3D_TexEnvColor(environment, CombinerGrey(pass.blend));
    }
    if (pass.coefficient > 0.0f) {
        // map * coefficient + previous
        environment = &stages[stage++];
        C3D_TexEnvInit(environment);
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_TEXTURE2, GPU_CONSTANT, GPU_PREVIOUS);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_MULTIPLY_ADD);
        C3D_TexEnvColor(environment, CombinerGrey(pass.coefficient));
    }
    // CustomBuildingDNPipeline adds environment map modulated by vertex diffuse colour
    if (pass.diffuseEnv && stage < 4) {
        environment = &stages[stage++];
        C3D_TexEnvInit(environment);
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_TEXTURE2, GPU_PRIMARY_COLOR, GPU_PREVIOUS);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_MULTIPLY_ADD);
    }
    if (c.native.fog && stage < 4) {
        // As ApplyCombiner's fog stage
        environment = &stages[stage++];
        C3D_TexEnvInit(environment);
        C3D_TexEnvSrc(environment, C3D_RGB, GPU_CONSTANT, GPU_PREVIOUS, GPU_TEXTURE1);
        C3D_TexEnvOpRgb(environment, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvFunc(environment, C3D_RGB, GPU_INTERPOLATE);
        C3D_TexEnvColor(environment, CombinerColor(c.native.fogColor));
    }
    // Stages a longer chain used
    for (; stage < 4; stage++)
        C3D_TexEnvInit(&stages[stage]);
    for (stage = 1; stage < 4; stage++)
        SetStage(c, stage, stages[stage]);
    c.passStages = true;
    c.native.pedCombinerValid = false;
    c.passBlend = pass.blend;
    c.passCoefficient = pass.coefficient;
    c.passDiffuseEnv = pass.diffuseEnv;
    c.passFog = c.native.fog;
    c.passFogColor = c.native.fogColor;
    memcpy(c.passChain + 1, stages + 1, 3 * sizeof(C3D_TexEnv));
    c.passBlendGrey = blendGrey;
    c.passCoefficientGrey = coefficientGrey;
    c.passHasBlend = hasBlend;
    c.passHasCoefficient = hasCoefficient;
}

void RestoreStages(RenderContext &c, bool fog)
{
    if (!c.passStages)
        return;
    // This draw's ApplyCombiner made the base current
    if (c.native.fixedValid) {
        RestoreBaseStages(c);
        return;
    }
    c.passStages = false;
    c.passDualTex = false;
    ApplyCombiner(c, fog, true);
}

void RestoreStages(RenderContext &c)
{
    RestoreStages(c, FogStage(c));
}

void SetPassBools(RenderContext &c, bool envMap, bool envNormal, bool cameraNormal, bool specular)
{
    u16 bits = (envMap ? 1 : 0) | (envNormal ? 2 : 0) | (cameraNormal ? 4 : 0) | (specular ? 8 : 0);
    if (c.uniformCache.passBoolsValid && c.uniformCache.passBools == bits)
        return;
    SetBoolUniform(c, worldUniforms.envMap, envMap);
    SetBoolUniform(c, worldUniforms.envNormal, envNormal);
    SetBoolUniform(c, worldUniforms.cameraNormal, cameraNormal);
    SetBoolUniform(c, worldUniforms.specular, specular);
    c.uniformCache.passBools = bits;
    c.uniformCache.passBoolsValid = true;
    c.worldUniformsCached = true;
}

void ApplyPlainPass(RenderContext &c, bool fog)
{
    RestoreStages(c, fog);
    if (c.passUniforms) {
        SetBoolUniform(c, worldUniforms.envMap, false);
        SetBoolUniform(c, worldUniforms.cameraNormal, false);
        SetBoolUniform(c, worldUniforms.specular, false);
        c.passUniforms = false;
        // Invalidate passBools cache because envNormal stays untouched when clearing vehicle pass bools
        c.uniformCache.passBoolsValid = false;
    }
}

inline void SetPassFloat4(RenderContext &c, int id, C3D_FVec &cached, bool &valid, const float v[4])
{
    if (valid && cached.x == v[0] && cached.y == v[1] && cached.z == v[2] && cached.w == v[3])
        return;
    C3D_FVec value;
    value.x = v[0];
    value.y = v[1];
    value.z = v[2];
    value.w = v[3];
    SetFloatUniforms(c, id, &value, 1);
    cached = value;
    valid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(1);
}

// The car pipeline terms of one draw
// - env map: unit 2 and TEV stage 1
// - specular: shader only, lit draws
// - state stays until a draw without it
void ApplyPass(RenderContext &c, bool lit, bool hasLocals)
{
    if (!c.renderPassSet) {
        ApplyPlainPass(c, FogStage(c));
        return;
    }
    const PortRenderPass &pass = *c.renderPass;
    RwRaster *raster = pass.envTexture ? RwTextureGetRaster(pass.envTexture) : NULL;
    if (raster != c.passRaster) {
        c.passRasterData = GetRasterData(raster);
        c.passRaster = raster;
    }
    RasterData *data = c.passRasterData;
    bool envMap = data && data->allocated;
    if (pass.envTexture && !envMap)
        LogPass(c, PASS_LOG_MISSING, pass.envTexture, data);
    // Zero shininess adds nothing unless dual-layer sampling is requested
    envMap = envMap && (pass.coefficient > 0.0f || pass.blend > 0.0f || pass.diffuseEnv || pass.dualTex);
    bool specular = pass.specular && lit;
    if (envMap) {
        if (c.main && frameActive)
            NoteVramTextureUse(data);
        if (!pass.dualTex)
            LogPass(c, pass.envNormal ? PASS_LOG_NORMAL : PASS_LOG_UV, pass.envTexture, data);
        C3D_Tex *texture = &data->texture;
        const RwUInt32 filterAddr = pass.envTexture->filterAddressing | (pass.dualTex ? 0x80000000u : 0u);
        if (!c.passTextureValid || texture != c.passTexture || filterAddr != c.passTextureFilterAddr) {
            RwTextureFilterMode filter = RwTextureGetFilterMode(pass.envTexture);
            bool linear = pass.dualTex || filter == rwFILTERLINEAR || filter == rwFILTERMIPLINEAR ||
                          filter == rwFILTERLINEARMIPLINEAR;
            bool mipLinear = !PortVfxGetBilinearMip() && data->levels > 1 &&
                             (filter == rwFILTERLINEARMIPNEAREST || filter == rwFILTERLINEARMIPLINEAR);
            GPU_TEXTURE_FILTER_PARAM filt = linear ? GPU_LINEAR : GPU_NEAREST;
            GPU_TEXTURE_FILTER_PARAM mipFilt = mipLinear ? GPU_LINEAR : GPU_NEAREST;
            GPU_TEXTURE_WRAP_PARAM wrapU = pass.dualTex ? GPU_REPEAT : WrapMode(RwTextureGetAddressingU(pass.envTexture));
            GPU_TEXTURE_WRAP_PARAM wrapV = pass.dualTex ? GPU_REPEAT : WrapMode(RwTextureGetAddressingV(pass.envTexture));
            u32 param = ComputeTexParam(data->baseParam, filt, filt, mipFilt, wrapU, wrapV);
            if (!c.passTextureValid || texture != c.passTexture || param != c.passTextureParam) {
                if (c.direct.active) {
                    c.boundUnits |= (u8)BIT(2);
                    u32 addr = data->physAddress ? data->physAddress : osConvertVirtToPhys(texture->data);
                    EmitTextureWords(c, 2, texture, texture->border, texture->dim, param, texture->lodParam,
                                     (u8)(texture->fmt & 0xF), addr);
                } else {
                    c.boundTexCopy[2] = *texture;
                    c.boundTexCopy[2].param = param;
                    BindTexture(c, 2, &c.boundTexCopy[2]);
                }
                c.passTexture = texture;
                c.passTextureParam = param;
                c.passTextureValid = true;
            }
            c.passTextureFilterAddr = filterAddr;
        }
        SetPassFloat4(c, worldUniforms.envU, c.uniformCache.envU, c.uniformCache.envUValid, pass.envU);
        SetPassFloat4(c, worldUniforms.envV, c.uniformCache.envV, c.uniformCache.envVValid, pass.envV);
        SetPassFloat4(c, worldUniforms.envW, c.uniformCache.envW, c.uniformCache.envWValid, pass.envW);
        // ApplyCombiner rebuilds on a fog change
        const bool passSparkleOn = pass.dualTex && pass.waterSparkleColor != 0u && !PortVfxGetOldModelLimits() &&
                                   !PortRenderStereoActive();
        const RwUInt32 passSparkleColor = passSparkleOn ? pass.waterSparkleColor : 0u;
        if (!c.passStages || !c.lastEnvColorValid || c.lastEnvColor[0] != pass.blend ||
            c.lastEnvColor[1] != pass.coefficient || c.passDiffuseEnv != pass.diffuseEnv ||
            c.passDualTex != pass.dualTex ||
            (pass.dualTex && (c.passDualOpaqueTex != c.native.opaqueTex || c.passDualSparkleOn != passSparkleOn ||
                              c.passDualSparkleColor != passSparkleColor)) ||
            c.passFog != c.native.fog || c.passFogColor != c.native.fogColor) {
            SetPassStages(c, pass);
            c.lastEnvColor[0] = pass.blend;
            c.lastEnvColor[1] = pass.coefficient;
            c.lastEnvColorValid = true;
            c.worldUniformsCached = true;
        }
    } else {
        RestoreStages(c);
    }
    if (specular) {
        LogPass(c, PASS_LOG_SPECULAR, NULL, NULL);
        // Camera space, as the view rotation
        const RwV3d &toLight = pass.specularToLight;
        if (!c.lastSpecToLightValid || !c.passLight.valid || c.passLight.view != c.viewSerial ||
            c.lastSpecToLight.x != toLight.x || c.lastSpecToLight.y != toLight.y || c.lastSpecToLight.z != toLight.z) {
            float *l = c.passLight.direction;
            float *h = c.passLight.half;
            if (!c.passLight.valid || c.passLight.view != c.viewSerial || c.passLight.toLight.x != toLight.x ||
                c.passLight.toLight.y != toLight.y || c.passLight.toLight.z != toLight.z) {
                for (int i = 0; i < 3; i++)
                    l[i] = c.view.rotation[i][0] * toLight.x + c.view.rotation[i][1] * toLight.y +
                           c.view.rotation[i][2] * toLight.z;
                float length = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
                if (length > 0.0f)
                    for (int i = 0; i < 3; i++)
                        l[i] /= length;
                // Viewer at infinity: toward -z
                h[0] = l[0];
                h[1] = l[1];
                h[2] = l[2] - 1.0f;
                length = sqrtf(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
                if (length > 0.0f)
                    for (int i = 0; i < 3; i++)
                        h[i] /= length;
                c.passLight.toLight = toLight;
                c.passLight.view = c.viewSerial;
                c.passLight.valid = true;
            }
            const float dirVec[4] = {l[0], l[1], l[2], 0.0f};
            const float halfVec[4] = {h[0], h[1], h[2], 0.0f};
            SetPassFloat4(c, worldUniforms.specularDirection, c.uniformCache.specularDirection,
                          c.uniformCache.specularDirectionValid, dirVec);
            SetPassFloat4(c, worldUniforms.specularHalf, c.uniformCache.specularHalf, c.uniformCache.specularHalfValid,
                          halfVec);
            c.lastSpecToLight = toLight;
            c.lastSpecToLightValid = true;
            c.worldUniformsCached = true;
        }
        if (!c.lastSpecColorValid || c.lastSpecColor[0] != pass.specularColor[0] ||
            c.lastSpecColor[1] != pass.specularColor[1] || c.lastSpecColor[2] != pass.specularColor[2] ||
            c.lastSpecColor[3] != pass.specularPower) {
            const float specVec[4] = {pass.specularColor[0], pass.specularColor[1], pass.specularColor[2],
                                      pass.specularPower};
            SetPassFloat4(c, worldUniforms.specularColor, c.uniformCache.specularColor,
                          c.uniformCache.specularColorValid, specVec);
            c.lastSpecColor[0] = specVec[0];
            c.lastSpecColor[1] = specVec[1];
            c.lastSpecColor[2] = specVec[2];
            c.lastSpecColor[3] = specVec[3];
            c.lastSpecColorValid = true;
            c.worldUniformsCached = true;
        }
    }
    bool envNormal = envMap && (pass.envNormal || pass.dualTex);
    bool cameraNormal = ((envMap && pass.envNormal) || specular) && !hasLocals;
    SetPassBools(c, envMap, envNormal, cameraNormal, specular);
    c.passUniforms = true;
}

void ResolveDraw(RenderContext &c, const PortWorldMesh &mesh, const DrawTexture &texture, bool grass,
                 ResolvedDraw &draw)
{
    c.state.vertexAlpha = mesh.vertexAlpha;
#ifdef GTASA_3DS_TEST_HARNESS
    draw.plain = c.direct.active && !c.renderPassSet && vpath.pack == VERTEX_PATH_START.pack &&
                 vpath.vram == VERTEX_PATH_START.vram && vpath.indexBits == VERTEX_PATH_START.indexBits &&
                 vpath.lists == VERTEX_PATH_START.lists;
#else
    draw.plain = c.direct.active && !c.renderPassSet;
#endif
    if (!draw.plain)
        return;
    if (c.main && frameActive)
        NoteVramTextureUse(texture.data);
    ResolvedTexture resolvedTex;
    ResolveTexture(texture, resolvedTex);
    ResolveDrawWithTexture(c, mesh, resolvedTex, grass, draw);
}

RwRGBA MeshVertexColor(const PortWorldMesh &mesh, RwUInt16 index)
{
    if (mesh.vertexLayout == PORT_WORLD_LAYOUT_PACKED_20)
        return ((const PortWorldPackedVertex *)mesh.vertices)[index].color;
    if (mesh.vertexLayout == PORT_WORLD_LAYOUT_PACKED_24)
        return ((const PortWorldPackedNormalVertex *)mesh.vertices)[index].color;
    return ((const PortWorldVertex *)mesh.vertices)[index].color;
}

void SetUvTransform(RenderContext &c, const PortWorldMesh &mesh)
{
    if (worldUniforms.uvTransform < 0)
        return;
    if (PortWorldLayoutPacked(mesh.vertexLayout)) {
        SetUniform(c, worldUniforms.uvTransform, c.uniformCache.uvTransform, c.uniformCache.uvTransformValid,
                   mesh.uvScale[0], mesh.uvScale[1], mesh.uvOffset[0], mesh.uvOffset[1]);
    } else {
        SetUniform(c, worldUniforms.uvTransform, c.uniformCache.uvTransform, c.uniformCache.uvTransformValid,
                   1.0f, 1.0f, 0.0f, 0.0f);
    }
}

void RecordDebugDraw(RenderContext &c, const PortWorldMesh &mesh, bool lit, bool textureAlpha, bool textured)
{
    if (!RENDER_DEBUG)
        return;
    SetBoolUniform(c, worldUniforms.lightOnly, RENDER_DEBUG == 4);
    // Worker replay contexts leave debug state untouched and never dereference mesh pointers
    if (!c.main)
        return;
    DebugClass &record = debugClasses[mesh.drawClass];
    record.draws++;
    record.lit = lit;
    record.directionals = lit && mesh.directionals && c.lightsDirectional;
    record.lights = debugLights;
    record.color = mesh.color;
    record.surfaceAmbient = mesh.surfaceAmbient;
    record.surfaceDiffuse = mesh.surfaceDiffuse;
    record.balance = c.dayNightBalance;
    record.fog = c.state.fog;
    record.vertexAlpha = c.state.vertexAlpha;
    record.textureAlpha = textureAlpha;
    record.textured = textured;
    record.sourceBlend = c.state.sourceBlend;
    record.destBlend = c.state.destBlend;
    record.alphaFunction = c.state.alphaFunction;
    record.alphaReference = c.state.alphaReference;
    record.depthTest = c.state.depthTest;
    record.depthWrite = c.state.depthWrite;
    record.cullMode = c.state.cullMode;
    if (debugDrawCount < DEBUG_DRAWS) {
        DebugDraw &draw = debugDraws[debugDrawCount++];
        draw.drawClass = mesh.drawClass;
        draw.vertex = MeshVertexColor(mesh, mesh.indices[0]);
        draw.material = mesh.color;
        draw.ambient = lit ? debugLights.ambient.red : -1.0f;
        draw.surfaceAmbient = mesh.surfaceAmbient;
        draw.indices = mesh.numIndices;
        draw.lit = lit;
        draw.fog = c.state.fog;
        draw.vertexAlpha = c.state.vertexAlpha;
        draw.textured = textured;
        draw.textureAlpha = textureAlpha;
        draw.sourceBlend = c.state.sourceBlend;
        draw.destBlend = c.state.destBlend;
        draw.depthTest = c.state.depthTest;
        draw.depthWrite = c.state.depthWrite;
    }
}

bool AccountListedDraw(RenderContext &c, const PortWorldMesh &mesh, const ResolvedDraw &draw)
{
    if (draw.geometry.indexAddress < BUFFER_BASE)
        return false;
    RecordDebugDraw(c, mesh, draw.lit, draw.textureAlpha, draw.textured);
    c.native.cullMode = draw.cull;
    c.submitted.primitive = draw.geometry.primitive;
    c.submitted.indices = draw.geometry.drawn;
#ifdef GTASA_3DS_TEST_HARNESS
    c.submitted.repeats = draw.geometry.repeats;
    c.pathFigures.draws += draw.geometry.repeats;
    c.pathFigures.vertices += mesh.numVertices;
    c.pathFigures.fetched += (unsigned long long)mesh.numVertices * draw.geometry.fetchedBytes;
    c.pathFigures.footprint += (unsigned long long)mesh.numVertices * draw.geometry.stride;
    c.pathFigures.indices +=
        (unsigned long long)draw.geometry.drawn * draw.geometry.repeats * (draw.geometry.narrow ? 1 : 2);
    c.pathFigures.arenaDraws += draw.geometry.indices != mesh.indices;
#else
    c.submitted.repeats = 1;
#endif
    if (draw.geometry.four) {
        c.components.fourDraws++;
        c.components.fourVertices += mesh.numVertices;
    } else {
        c.components.fiveDraws++;
        c.components.fiveVertices += mesh.numVertices;
    }
    PortCountersDirectDraw();
    return true;
}

}  // namespace

namespace Render3ds {

void SetMatrixUniform(RenderContext &c, int id, const C3D_Mtx *matrix, int rows)
{
    SetFloatUniforms(c, id, matrix->r, rows);
}

void EmitTexture(RenderContext &c, int unit, const C3D_Tex *texture)
{
    u32 address = texture == &whiteTexture ? whiteTexturePhysAddress
                  : texture == &fogRamp    ? fogRampPhysAddress
                                           : 0;
    if (!address)
        address = osConvertVirtToPhys(texture->data);
    EmitTextureWords(c, unit, texture, texture->border, texture->dim, texture->param, texture->lodParam,
                     (u8)(texture->fmt & 0xF), address);
}

void EnterDirect(RenderContext &c)
{
    if (c.direct.active)
        return;
    static bool openLogged;
    if (c.writer.open && !openLogged) {
        PortDiagEvent("gpu writer", "already open entering direct mode");
        openLogged = true;
    }
    // Sync citro3d to FLOAT_5 when layout or component validity requires refresh
    if (c.native.vertexLayout != PORT_WORLD_LAYOUT_FLOAT_5 || !c.direct.componentsValid) {
        SetWorldAttributes();
        c.native.vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
    }
    C3Di_UpdateContext();
    c.direct.layout = PORT_WORLD_LAYOUT_FLOAT_5;
    c.direct.componentsValid = true;
    c.direct.fixedNormalValid = false;
    // Open direct writer only after C3Di_UpdateContext advances citro3d's command offset
    PortGpuOpen(c.writer);
    c.direct.active = true;
    c.direct.drawn = false;
    // citro3d enables each unit holding a texture
    c.direct.units = c.boundUnits;
    if (c.main) {
        directGpuProgram = c.activeProgram;
        directC3dProgram = c.activeProgram;
        directProgramSwitched = false;
        PortCountersChange(PORT_CHANGE_HANDOVER);
    }
}

// Back to citro3d: its context takes the GPU's state
// - rebinds and stages are sent again: harmless
void ExitDirect(RenderContext &c)
{
    if (!c.direct.active)
        return;
    // Flush any active far recording while the direct command writer is still open.
    if (c.main)
        FarBreak(FAR_BREAK_DIRECT);
    // Stop if flushing the far list re-entered ExitDirect and ended direct mode.
    if (!c.direct.active)
        return;
    // Restore FLOAT_5 vertex attributes only when exiting a world or grass direct pass.
#ifdef GTASA_3DS_TEST_HARNESS
    bool worldOrGrass = directGpuProgram == PROGRAM_WORLD || directGpuProgram == PROGRAM_GRASS;
#else
    bool worldOrGrass = directGpuProgram == PROGRAM_WORLD;
#endif
    if ((!c.main || worldOrGrass) &&
        (!c.direct.componentsValid || c.direct.layout != PORT_WORLD_LAYOUT_FLOAT_5) && DirectRoom(c, 14))
        WriteDirectComponents(c, PORT_WORLD_LAYOUT_FLOAT_5);
    // Publish direct commands to citro3d's offset before citro3d emits further commands
    if (c.writer.open)
        PortGpuCommit(c.writer);
    c.direct.active = false;
    // Sync citro3d program and attribute descriptors if direct mode switched within shared DVLP.
    if (c.main && (directGpuProgram != directC3dProgram || directProgramSwitched)) {
        if (directGpuProgram == PROGRAM_IM2D) {
            C3D_BindProgram(&im2dProgram);
            SetIm2DAttributes();
            c.native.vertexLayout = VERTEX_LAYOUT_IM2D;
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projectionUniform, &im2dProjection);
            if (im2dDepthParamsUniform >= 0)
                C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, im2dDepthParamsUniform, 1);
        } else {
            C3D_BindProgram(WorldVariantProgram());
            SetWorldAttributes();
            c.native.vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projectionUniform, &c.view.projection[0]);
        }
        directC3dProgram = directGpuProgram;
        InvalidateUniformCache(c);
        c.native.fixedValid = false;
        c.native.cullValid = false;
        C3D_BoolUnifsDirty[GPU_VERTEX_SHADER] = true;
    }
    if (c.main)
        directProgramSwitched = false;
    // Invalidate uniform and native state caches when dropped direct writes desynced GPU state.
    if (c.direct.lost) {
        InvalidateUniformCache(c);
        c.native.textureValid = false;
        c.native.cullValid = false;
        c.native.blendValid = false;
        c.native.alphaValid = false;
        c.native.depthValid = false;
        c.native.stencilValid = false;
        c.native.fixedValid = false;
        c.native.pedCombinerValid = false;
        c.native.bufferValid = false;
        c.native.vertexLayout = -3;
        c.native.scissorValid = false;
        c.direct.stageValid = 0;
        c.direct.bufferValid = false;
        c.direct.componentsValid = false;
        c.passTextureValid = false;
        c.projectionProgram = PROGRAM_NONE;
        c.globalLightsOnlyValid = false;
        c.stateDirty = STATE_DIRTY_ALL;
        C3D_BoolUnifsDirty[GPU_VERTEX_SHADER] = true;
    }
    // As C3D_DrawElements: the target needs a flush
    if (c.direct.drawn)
        __C3D_Context.flags |= BIT(1);
    for (int unit = 0; unit < 3; unit++)
        if (c.direct.changedUnits & BIT(unit))
            C3D_TexBind(unit, c.direct.unitTexture[unit] ? c.direct.unitTexture[unit] : &whiteTexture);
    if (c.direct.farDirty) {
        if (!(c.direct.changedUnits & BIT(0)))
            C3D_TexBind(0, c.native.texture ? c.native.texture : &whiteTexture);
        if (!(c.direct.changedUnits & BIT(1)))
            C3D_TexBind(1, &fogRamp);
        if (!(c.direct.changedUnits & BIT(2)))
            C3D_TexBind(2, c.passTexture ? c.passTexture : &whiteTexture);
    } else if (c.direct.cachePending && !(c.direct.changedUnits & BIT(0))) {
        C3D_TexBind(0, c.native.texture ? c.native.texture : &whiteTexture);
    }
    for (int id = 0; id < 6; id++)
        if (c.direct.changedStages & BIT(id))
            C3D_SetTexEnv(id, &c.direct.stage[id]);
    if (c.direct.changedStages)
        c.native.pedCombinerValid = false;
    // The native cache holds what was written
    if (c.direct.effects & EFFECT_CULL)
        C3D_CullFace(c.native.cullMode);
    if (c.direct.effects & EFFECT_BLEND)
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, c.native.sourceBlend, c.native.destBlend, c.native.sourceBlend,
                       c.native.destBlend);
    if (c.direct.effects & EFFECT_ALPHA)
        C3D_AlphaTest(c.native.alphaTest, c.native.alphaFunction, c.native.alphaReference);
    if (c.direct.effects & EFFECT_DEPTH)
        C3D_DepthTest(c.native.depthTest, c.native.depthFunction, c.native.writeMask);
    if (c.direct.effects & EFFECT_STENCIL) {
        C3D_StencilTest(c.native.stencil, c.native.stencilFunction, c.native.stencilReference & 0xff,
                        c.native.stencilMask & 0xff, c.native.stencilWriteMask & 0xff);
        C3D_StencilOp(c.native.stencilFail, c.native.stencilZFail, c.native.stencilPass);
    }
    // Not on the GPU yet: citro3d sends it
    if (c.direct.boolsPending)
        C3D_BoolUnifsDirty[GPU_VERTEX_SHADER] = true;
    // citro3d's buffer info and direct sampler params are not synced with GPU
    if ((c.direct.changedUnits & BIT(0)) || c.direct.farDirty || c.direct.cachePending)
        c.native.textureValid = false;
    if ((c.direct.changedUnits & BIT(2)) || c.direct.farDirty)
        c.passTextureValid = false;
    c.native.bufferValid = false;
    c.objectModelViewUploaded = false;
    c.objectMvpUploaded = false;
    c.objectNormalsValid = false;
    c.objectCameraNormalsValid = false;
    c.lastSpecToLightValid = false;
    c.lastSpecColorValid = false;
    c.lastEnvColorValid = false;
    c.direct.changedUnits = 0;
    c.direct.changedStages = 0;
    c.direct.effects = 0;
    c.direct.boolsPending = false;
    c.direct.cachePending = false;
    c.direct.farDirty = false;
    c.direct.fixedNormalValid = false;
}

#ifdef GTASA_3DS_TEST_HARNESS
void CloseCopies()
{
    if (!copies.arena)
        return;
    unsigned frames = copies.frames ? copies.frames : 1;
    char detail[200];
    snprintf(detail, sizeof(detail),
             "copies %s frames=%u draws=%u copied=%u fallback=%u narrow=%u lists=%u gone=%u bytes=%lu/%lu stride=%lu",
             copies.vram ? "vram" : "linear", copies.frames, copies.draws / frames, copies.copied,
             copies.fallbacks / frames, copies.narrowed, copies.listed, copies.gone, (unsigned long)copies.used,
             (unsigned long)copies.size, (unsigned long)copies.stride);
    PortDiagEvent("gpu cost", detail);
    if (copies.vram)
        vramFree(copies.arena);
    else
        linearFree(copies.arena);
    free(copies.indices);
    free(copies.vertices);
    memset(&copies, 0, sizeof(copies));
}
#endif

bool CommandPartsForFrame()
{
    if (parts.overridden)
        return parts.enabled;
    if (!parts.enabled)
        return false;
    static bool checked = false;
    static bool oldHardware = false;
    if (!checked) {
        bool new3ds = false;
        oldHardware = R_FAILED(APT_CheckNew3DS(&new3ds)) || !new3ds;
        checked = true;
    }
    return !oldHardware;
}

// Initialize direct rendering mode and clear GPU shadow caches at frame start:
// - shadow caches must reset every frame because APT suspend/restore loses GPU state
void BeginDirectFrame(RenderContext &c)
{
    // Layout check: C3D_FrameBegin set this buffer
    if (!c.direct.refused && (!(__C3D_Context.flags & BIT(0)) || __C3D_Context.cmdBuf != *c.writer.buffer)) {
        c.direct.refused = true;
        PortDiagFailure("direct draws", "citro3d context layout", 0);
    }
    const bool frameParts = CommandPartsForFrame();
#ifdef GTASA_3DS_TEST_HARNESS
    if (compare.pending)
        LogCompareHash(c);
    compare.pending = compare.set && compare.label >= 0;
    compare.pendingDirect = compare.direct;
    compare.pendingLabel = compare.label;
    bool worldCompare = compare.set && !compareIm2D && !compareParts;
    c.direct.frame = (worldCompare ? compare.direct : c.direct.enabled) && !c.direct.refused;
    im2dBuffer = compare.set && compareIm2D ? compare.direct : im2dEnabled;
    parts.frame = compare.set && compareParts ? compare.direct : frameParts;
#else
    c.direct.frame = c.direct.enabled && !c.direct.refused;
    im2dBuffer = im2dEnabled;
    parts.frame = frameParts;
#endif
    parts.count = 0;
    parts.tailFrame = parts.tail;
    parts.tailSent = 0;
    parts.nextDraws = PARTS_FIRST_DRAWS;
    parts.flushed = 0;
#ifdef GTASA_3DS_TEST_HARNESS
    c.frameDrawOrder = 2166136261u;
    c.frameDrawCount = 0;
    BeginCostFrame(c);
    compare.set = false;
#endif
    c.direct.stageValid = 0;
    c.direct.bufferValid = false;
    c.direct.fixedNormalValid = false;
    c.direct.lost = false;
    texParamBilinearMip = PortVfxGetBilinearMip() ? 1u : 0u;
}

void InitPedLightEnv()
{
    C3D_LightEnvInit(&pedLightEnv);
    C3D_LightEnvClampHighlights(&pedLightEnv, true);
    C3D_LightEnvLut(&pedLightEnv, GPU_LUT_D0, GPU_LUTINPUT_NH, false, NULL);
    C3D_LightEnvLut(&pedLightEnv, GPU_LUT_FR, GPU_LUTINPUT_NV, false, NULL);
    C3D_LightEnvFresnel(&pedLightEnv, GPU_NO_FRESNEL);
    for (int i = 0; i < PED_MAX_LOCAL_LIGHTS; i++) {
        LightLutDA_Create(&pedLutDistAttn[i], PedLinearDistAttn, 0.0f, 1.0f, 0.0f, 0.0f);
        pedLocalScale[i] = -1.0f;
    }
    for (int i = 0; i < PED_MAX_LIGHTS; i++) {
        C3D_LightInit(&pedLights[i], &pedLightEnv);
        C3D_LightAmbient(&pedLights[i], 0.0f, 0.0f, 0.0f);
        C3D_LightDiffuse(&pedLights[i], 0.0f, 0.0f, 0.0f);
        C3D_LightSpecular0(&pedLights[i], 0.0f, 0.0f, 0.0f);
        C3D_LightSpecular1(&pedLights[i], 0.0f, 0.0f, 0.0f);
        C3D_LightEnable(&pedLights[i], false);
    }
    pedLightCache.valid = false;
    pedLightReady = true;
}

void UnbindPedLightEnv(RenderContext &c)
{
    if (!c.pedLightBound)
        return;
    C3D_LightEnvBind(NULL);
    c.pedLightBound = false;
    c.native.fixedValid = false;
    c.native.pedCombinerValid = false;
    c.passStages = false;
    c.passDualTex = false;
}

void InvalidateNativeState(RenderContext &c)
{
    if (c.main) {
        UnbindPedLightEnv(c);
        pedLightCache.valid = false;
    }
    InvalidateUniformCache(c);
    c.native.textureValid = false;
    c.native.fixedValid = false;
    c.native.pedCombinerValid = false;
    c.native.blendValid = false;
    c.native.alphaValid = false;
    c.native.depthValid = false;
    c.native.stencilValid = false;
    c.native.cullValid = false;
    c.native.bufferValid = false;
    // Force hardware scissor re-evaluation after full native state invalidation
    c.native.scissorValid = false;
    c.passTextureValid = false;
    c.globalLightsOnlyValid = false;
    c.stateDirty = STATE_DIRTY_ALL;
}

void MarkWorldUniforms();

// Reset shadow GPU state on main context after replaying an isolated far command list
void InvalidateFarState(RenderContext &c)
{
    InvalidateNativeState(c);
    c.direct.stageValid = 0;
    c.direct.bufferValid = false;
    c.direct.componentsValid = false;
    c.direct.boolsPending = true;
    c.direct.cachePending = true;
    c.direct.farDirty = true;
    c.direct.units = 0xff;
    c.direct.fixedNormalValid = false;
    c.projectionProgram = PROGRAM_NONE;
    c.objectValid = false;
    c.objectLtmPtr = NULL;
    c.objectModelViewValid = false;
    c.globalLightsOnlyValid = false;
    c.passUniforms = true;
    if (c.localCount == 0)
        c.localCount = 1;
    MarkWorldUniforms();
    C3D_BoolUnifsDirty[GPU_VERTEX_SHADER] = true;
}

void SetIm2DAttributes()
{
    C3D_AttrInfo *attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attributes, 1, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(attributes, 2, GPU_FLOAT, 2);
}

void PrepareDirectComponents()
{
    for (int i = 0; i < PORT_WORLD_LAYOUT_COUNT; i++) {
        BuildWorldAttributes(&directComponentLayouts[i], i, false);
        PortWorldLayoutBuffer(i, &kLayoutPerm[i], &kLayoutCfg[i], &kLayoutStride[i], NULL);
    }
    AttrInfo_Init(&im2dAttrInfo);
    AttrInfo_AddLoader(&im2dAttrInfo, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(&im2dAttrInfo, 1, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(&im2dAttrInfo, 2, GPU_FLOAT, 2);
    const u32 values[4] = {f32tof24(0.0f), f32tof24(0.0f), f32tof24(127.0f), f32tof24(0.0f)};
    PortWorldPackFixed(values, directFixedNormal);
}

void FindWorldUniforms()
{
    worldUniforms.projection = WorldUniform("projection");
    worldUniforms.modelview = WorldUniform("modelview");
    worldUniforms.normalMatrix = WorldUniform("normalMatrix");
    worldUniforms.cameraNormalMatrix = WorldUniform("cameraNormalMatrix");
    // Wheel set matrices require wheelRows to sit immediately after modelview and normalMatrix
    wheelRowsUniform = WorldUniform("wheelRows");
    if (wheelRowsUniform != worldUniforms.normalMatrix + 3 || worldUniforms.normalMatrix != worldUniforms.modelview + 3)
        wheelRowsUniform = -1;
    worldUniforms.lightDirection = WorldUniform("lightDirection");
    worldUniforms.lightColor = WorldUniform("lightColor");
    worldUniforms.ambient = WorldUniform("ambient");
    worldUniforms.surface = WorldUniform("surface");
    worldUniforms.materialColor = WorldUniform("materialColor");
    worldUniforms.shading = WorldUniform("shading");
    worldUniforms.lightLoop = WorldUniform("lightLoop");
    worldUniforms.localPosition = WorldUniform("localPosition");
    worldUniforms.localDirection = WorldUniform("localDirection");
    worldUniforms.localColor = WorldUniform("localColor");
    worldUniforms.localLoop = WorldUniform("localLoop");
    worldUniforms.lit = WorldUniform("lit");
    worldUniforms.dayNight = WorldUniform("dayNight");
    worldUniforms.fog = WorldUniform("fog");
    worldUniforms.directionals = WorldUniform("directionals");
    worldUniforms.locals = WorldUniform("locals");
    worldUniforms.lightOnly = WorldUniform("lightOnly");
    worldUniforms.envU = WorldUniform("envU");
    worldUniforms.envV = WorldUniform("envV");
    worldUniforms.envW = WorldUniform("envW");
    worldUniforms.specularDirection = WorldUniform("specularDirection");
    worldUniforms.specularHalf = WorldUniform("specularHalf");
    worldUniforms.specularColor = WorldUniform("specularColor");
    worldUniforms.envMap = WorldUniform("envMap");
    worldUniforms.envNormal = WorldUniform("envNormal");
    worldUniforms.cameraNormal = WorldUniform("cameraNormal");
    worldUniforms.specular = WorldUniform("specular");
    worldUniforms.uvTransform = WorldUniform("uvTransform");
    worldUniforms.stereoParams = WorldUniform("stereoParams");
    worldUniforms.stereoInfinity = WorldUniform("stereoInfinity");
    worldUniforms.mvp = WorldUniform("mvp");
    worldUniforms.useMvp = WorldUniform("useMvp");
}

// Touch uniform write pointers so citro3d marks them dirty for program rebinds:
// - citro3d only re-emits uniforms written through its API, not direct command writes
void MarkWorldUniforms()
{
    const int floats[][2] = {
        {worldUniforms.modelview, 3},
        {worldUniforms.normalMatrix, 3},
        {worldUniforms.cameraNormalMatrix, 3},
        {worldUniforms.lightDirection, PORT_MAX_DIRECTIONALS},
        {worldUniforms.lightColor, PORT_MAX_DIRECTIONALS},
        {worldUniforms.localPosition, PORT_MAX_LOCALS},
        {worldUniforms.localDirection, PORT_MAX_LOCALS},
        {worldUniforms.localColor, PORT_MAX_LOCALS},
        {worldUniforms.ambient, 1},
        {worldUniforms.surface, 1},
        {worldUniforms.materialColor, 1},
        {worldUniforms.shading, 1},
        {worldUniforms.envU, 1},
        {worldUniforms.envV, 1},
        {worldUniforms.envW, 1},
        {worldUniforms.specularDirection, 1},
        {worldUniforms.specularHalf, 1},
        {worldUniforms.specularColor, 1},
        {worldUniforms.uvTransform, 1},
        {worldUniforms.mvp, 4},
        // Omit stereoParams so stereo slice recording never re-emits left-eye parallax into right-eye replay.
        {im2dDepthParamsUniform, 1},
#ifdef GTASA_3DS_TEST_HARNESS
        {grassBendUniform, 1},
#endif
    };
    for (unsigned i = 0; i < sizeof(floats) / sizeof(floats[0]); i++)
        if (floats[i][0] >= 0 && floats[i][0] + floats[i][1] <= C3D_FVUNIF_COUNT)
            C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, floats[i][0], floats[i][1]);
    if (worldUniforms.lightLoop >= 0x60)
        C3D_IVUnifWritePtr(GPU_VERTEX_SHADER, worldUniforms.lightLoop);
    if (worldUniforms.localLoop >= 0x60)
        C3D_IVUnifWritePtr(GPU_VERTEX_SHADER, worldUniforms.localLoop);
}

void UpdateIm2DProjection(RenderContext &c)
{
    if (bottomPassActive) {
        bool same = !im2dProjectionOffscreen && im2dProjectionLeft == 0.0f && im2dProjectionRight == 320.0f;
        if (!same) {
            Mtx_OrthoTilt(&im2dProjection, 0.0f, 320.0f, 240.0f, 0.0f, 0.0f, 1.0f, true);
            im2dProjectionOffscreen = false;
            im2dProjectionLeft = 0.0f;
            im2dProjectionRight = 320.0f;
        }
        if (c.activeProgram != PROGRAM_IM2D) {
            if (!same)
                c.projectionProgram = PROGRAM_NONE;
            return;
        }
        if (same && c.projectionProgram == PROGRAM_IM2D)
            return;
        SetMatrixUniform(c, projectionUniform, &im2dProjection, 4);
        c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_IM2D : PROGRAM_NONE;
        if (c.main)
            PortCountersUniforms(4);
        return;
    }
    if (c.view.offscreenTarget) {
        bool same = im2dProjectionOffscreen && im2dProjectionOffscreenW == c.view.offscreenWidth &&
                    im2dProjectionOffscreenH == c.view.offscreenHeight;
        if (!same) {
            Mtx_Ortho(&im2dProjection, 0.0f, (float)c.view.offscreenWidth, 0.0f, (float)c.view.offscreenHeight, 0.0f,
                      1.0f, true);
            im2dProjectionOffscreen = true;
            im2dProjectionOffscreenW = c.view.offscreenWidth;
            im2dProjectionOffscreenH = c.view.offscreenHeight;
        }
        if (c.activeProgram != PROGRAM_IM2D) {
            if (!same)
                c.projectionProgram = PROGRAM_NONE;
            return;
        }
        if (same && c.projectionProgram == PROGRAM_IM2D)
            return;
        SetMatrixUniform(c, projectionUniform, &im2dProjection, 4);
        c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_IM2D : PROGRAM_NONE;
        if (c.main)
            PortCountersUniforms(4);
        return;
    }
    float left;
    float right;
    PortHudSqueezeRange(DISPLAY_WIDTH, DISPLAY_HEIGHT, PortHudFrontendActive(), &left, &right);
    bool same = !im2dProjectionOffscreen && left == im2dProjectionLeft && right == im2dProjectionRight;
    if (!same) {
        Mtx_OrthoTilt(&im2dProjection, left, right, 240.0f, 0.0f, 0.0f, 1.0f, true);
        im2dProjectionOffscreen = false;
        im2dProjectionLeft = left;
        im2dProjectionRight = right;
    }
    if (c.activeProgram != PROGRAM_IM2D) {
        if (!same)
            c.projectionProgram = PROGRAM_NONE;
        return;
    }
    if (same && c.projectionProgram == PROGRAM_IM2D)
        return;
    SetMatrixUniform(c, projectionUniform, &im2dProjection, 4);
    c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_IM2D : PROGRAM_NONE;
    if (c.main)
        PortCountersUniforms(4);
}

void RecordHardwareScissorReset(RenderContext &c)
{
    c.native.scissorMode = SCISSOR_OFF;
    c.native.scissorLeft = 0;
    c.native.scissorTop = 0;
    c.native.scissorRight = 0;
    c.native.scissorBottom = 0;
    c.native.scissorValid = true;
}

// Clip squeezed frontend Im2D or preserve a 1-pixel transparent shadow-map border.
void ApplyScissor(RenderContext &c, bool squeezed)
{
    if (bottomPassActive) {
        int mode = bottomScissorActive ? SCISSOR_BOTTOM : SCISSOR_OFF;
        if (c.native.scissorValid && c.native.scissorMode == mode)
            return;
        if (c.direct.active)
            ExitDirect(c);
        if (bottomScissorActive)
            C3D_SetScissor(GPU_SCISSOR_NORMAL, bottomScissorLeft, bottomScissorTop, bottomScissorRight,
                           bottomScissorBottom);
        else
            C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        c.native.scissorMode = mode;
        c.native.scissorLeft = 0;
        c.native.scissorTop = 0;
        c.native.scissorRight = 0;
        c.native.scissorBottom = 0;
        c.native.scissorValid = true;
        return;
    }
    int mode = SCISSOR_OFF;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    if (c.view.offscreenTarget) {
        if (c.view.offscreenTileActive) {
            mode = SCISSOR_OFFSCREEN_BORDER;
            left = c.view.offscreenScissorLeft;
            top = c.view.offscreenScissorTop;
            right = c.view.offscreenScissorRight;
            bottom = c.view.offscreenScissorBottom;
        } else if (c.view.offscreenWidth > 2 && c.view.offscreenHeight > 2) {
            mode = SCISSOR_OFFSCREEN_BORDER;
            left = 1;
            top = 1;
            right = c.view.offscreenWidth - 1;
            bottom = c.view.offscreenHeight - 1;
        }
#ifdef GTASA_3DS_TEST_HARNESS
    } else if (squeezed && gpuCost.viewSide >= 1000) {
#else
    } else if (squeezed) {
#endif
        mode = SCISSOR_SQUEEZED;
    }
    if (c.native.scissorValid && c.native.scissorMode == mode &&
        (mode != SCISSOR_OFFSCREEN_BORDER ||
         (c.native.scissorLeft == left && c.native.scissorTop == top && c.native.scissorRight == right &&
          c.native.scissorBottom == bottom)))
        return;
    if (c.direct.active)
        ExitDirect(c);
    if (mode == SCISSOR_OFFSCREEN_BORDER)
        C3D_SetScissor(GPU_SCISSOR_NORMAL, (u32)left, (u32)top, (u32)right, (u32)bottom);
    else if (mode == SCISSOR_SQUEEZED) {
        u32 sLeft = 0, sTop = 0, sRight = 0, sBottom = 0;
        PortTop2DScissorSqueezedBounds(activeTop2DMode, &sLeft, &sTop, &sRight, &sBottom);
        C3D_SetScissor(GPU_SCISSOR_NORMAL, sLeft, sTop, sRight, sBottom);
    } else
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    c.native.scissorMode = mode;
    c.native.scissorLeft = left;
    c.native.scissorTop = top;
    c.native.scissorRight = right;
    c.native.scissorBottom = bottom;
    c.native.scissorValid = true;
}

void UpdateIm2DDepthParams(RenderContext &c)
{
    if (worldUniforms.stereoInfinity >= 0x68) {
        bool im2dInfinity = !bottomPassActive && !c.view.offscreenTarget && c.infinityDepth;
        u16 bit = (u16)BIT(worldUniforms.stereoInfinity - 0x68);
        bool current = (C3D_BoolUnifs[GPU_VERTEX_SHADER] & bit) != 0;
        if (current != im2dInfinity) {
            SetBoolUniform(c, worldUniforms.stereoInfinity, im2dInfinity);
            c.uniformCache.boolsValid = false;
        }
    }
    if (im2dDepthParamsUniform < 0)
        return;
    C3D_FVec value;
    if (!bottomPassActive && !c.view.offscreenTarget && c.view.valid && c.view.nearPlane > 0.0f &&
        c.view.farPlane > c.view.nearPlane) {
        const float invNear = c.view.invNearPlane;
        const float invFar = c.view.invFarPlane;
        value.x = invNear;
        value.y = -(invNear - invFar);
        value.z = 0.005f;
        value.w = invFar;
    } else {
        value.x = 0.0f;
        value.y = 0.0f;
        value.z = 2.0f;
        value.w = 0.0f;
    }
    if (c.uniformCache.im2dDepthValid && !memcmp(&value, &c.uniformCache.im2dDepthParams, sizeof(value)))
        return;
    SetFloatUniforms(c, im2dDepthParamsUniform, &value, 1);
    c.uniformCache.im2dDepthParams = value;
    c.uniformCache.im2dDepthValid = true;
    c.worldUniformsCached = true;
    if (c.main)
        PortCountersUniforms(1);
}

// Programs share one DVLP: switching skips code upload
// - the shared projection register is reloaded
// - attribute layouts differ per program
void UseProgram(RenderContext &c, ShaderProgram program)
{
    if (program == PROGRAM_IM2D && c.activeProgram == PROGRAM_IM2D) {
        const bool offscreen = c.view.offscreenTarget != NULL;
        const bool frontend = !bottomPassActive && !offscreen && PortHudFrontendActive();
        const int hudLayout = (!bottomPassActive && !offscreen) ? PortHudLayoutMode() : 0;
        const bool infinity = !bottomPassActive && !offscreen && c.infinityDepth;
        if (c.uniformCache.im2dFastValid && c.projectionProgram == PROGRAM_IM2D && c.native.scissorValid &&
            c.uniformCache.im2dDepthValid && c.uniformCache.im2dFastBottom == bottomPassActive &&
            c.uniformCache.im2dFastOffscreen == offscreen && c.uniformCache.im2dFastFrontend == frontend &&
            c.uniformCache.im2dFastHudLayout == hudLayout && c.uniformCache.im2dFastInfinity == infinity)
            return;
        UpdateIm2DProjection(c);
        ApplyScissor(c, !bottomPassActive && !offscreen &&
                            (im2dProjectionLeft < 0.0f || im2dProjectionRight > DISPLAY_WIDTH));
        UpdateIm2DDepthParams(c);
        c.uniformCache.im2dFastBottom = bottomPassActive;
        c.uniformCache.im2dFastOffscreen = offscreen;
        c.uniformCache.im2dFastFrontend = frontend;
        c.uniformCache.im2dFastHudLayout = hudLayout;
        c.uniformCache.im2dFastInfinity = infinity;
        c.uniformCache.im2dFastValid = true;
        return;
    }
    if (program == PROGRAM_IM2D) {
        UpdateIm2DProjection(c);
        ApplyScissor(c, !bottomPassActive && !c.view.offscreenTarget &&
                            (im2dProjectionLeft < 0.0f || im2dProjectionRight > DISPLAY_WIDTH));
    } else {
        ApplyScissor(c, false);
    }
    if (program == c.activeProgram) {
        if (program != PROGRAM_IM2D && c.projectionProgram != PROGRAM_WORLD) {
            if (c.direct.active && c.direct.lost)
                ExitDirect(c);
            SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
            if (!c.direct.active || !c.direct.lost)
                c.projectionProgram = PROGRAM_WORLD;
            if (c.main)
                PortCountersUniforms(4);
        }
        return;
    }
    if (c.main)
        FarBreak(FAR_BREAK_PROGRAM);
    // Switch direct Im2D back to World within the shared DVLP without leaving direct mode.
    const PortDirectShaderDesc *worldDesc = NULL;
    if (program == PROGRAM_WORLD && c.main && c.direct.active && !c.direct.lost &&
        directGpuProgram == PROGRAM_IM2D && !c.pedLightBound && c.native.scissorValid &&
        c.native.scissorMode == SCISSOR_OFF && DefaultVertexPath() && WorldVariantDirectDesc(&worldDesc) &&
        DirectRoom(c, 112)) {
        EmitDirectProgramSwitch(c, WorldVariantProgram(), *worldDesc,
                                directComponentLayouts[PORT_WORLD_LAYOUT_FLOAT_5]);
        u32 layout[2];
        u32 stride;
        PortWorldLayoutBuffer(PORT_WORLD_LAYOUT_FLOAT_5, &layout[0], &layout[1], &stride, NULL);
        EmitWrites(c, GPUREG_ATTRIBBUFFER0_CONFIG1, true, layout, 2);
        c.direct.layout = PORT_WORLD_LAYOUT_FLOAT_5;
        c.direct.componentsValid = true;
        c.direct.bufferStride = stride;
        directGpuProgram = PROGRAM_WORLD;
        c.activeProgram = PROGRAM_WORLD;
        InvalidateWorldUniformCache(c);
        SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
        c.projectionProgram = PROGRAM_WORLD;
        PortCountersChange(PORT_CHANGE_PROGRAM);
        PortCountersUniforms(4);
        return;
    }
    // Return GPU control to citro3d and ensure command-part room before switching programs.
    ExitDirect(c);
    if (c.main && frameActive)
        EnsurePartRoom(PORT_CMD_PART_MIN_ROOM_WORDS);
    bool wasPed = c.activeProgram == PROGRAM_PED || c.activeProgram == PROGRAM_SKIN_PED;
    bool isPed = program == PROGRAM_PED || program == PROGRAM_SKIN_PED;
    if (wasPed && !isPed)
        UnbindPedLightEnv(c);
    if (program == PROGRAM_WORLD) {
        C3D_BindProgram(WorldVariantProgram());
        SetWorldAttributes();
        c.native.vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
#ifdef GTASA_3DS_TEST_HARNESS
    } else if (program == PROGRAM_GRASS) {
        // Grass shader shares world attributes and DVLP while adding vertex wind bend
        C3D_BindProgram(&grassProgram);
        SetWorldAttributes();
        c.native.vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
#endif
    } else if (program == PROGRAM_PED) {
        // Ped lighting shader shares world attributes while routing lighting to C3D_LightEnv
        C3D_BindProgram(&pedProgram);
        SetWorldAttributes();
        c.native.vertexLayout = PORT_WORLD_LAYOUT_FLOAT_5;
    } else if (program == PROGRAM_SKIN_WORLD) {
        C3D_BindProgram(&skinWorldProgram);
        SetSkinAttributes();
        c.native.vertexLayout = VERTEX_LAYOUT_SKIN;
    } else if (program == PROGRAM_SKIN_PED) {
        C3D_BindProgram(&skinPedProgram);
        SetSkinAttributes();
        c.native.vertexLayout = VERTEX_LAYOUT_SKIN;
    } else {
        C3D_BindProgram(&im2dProgram);
        SetIm2DAttributes();
        c.native.vertexLayout = VERTEX_LAYOUT_IM2D;
    }
    c.activeProgram = program;
    c.native.fixedValid = false;
    c.native.pedCombinerValid = false;
    c.native.cullValid = false;
    c.native.bufferValid = false;
    // Preserve freshly staged world normal matrices across world program binds.
    bool keepObjectNormals = program == PROGRAM_WORLD && c.objectValid && c.objectNormalsValid;
    bool keepObjectCameraNormals = program == PROGRAM_WORLD && c.objectValid && c.objectCameraNormalsValid;
    // Binding reloads shader bools and constants
    InvalidateUniformCache(c);
    if (keepObjectNormals)
        c.objectNormalsValid = true;
    if (keepObjectCameraNormals)
        c.objectCameraNormalsValid = true;
    if (c.main)
        PortCountersChange(PORT_CHANGE_PROGRAM);
    // All non-Im2D programs share the camera view projection matrix
    ShaderProgram projection = program == PROGRAM_IM2D ? PROGRAM_IM2D : PROGRAM_WORLD;
    if (c.projectionProgram != projection) {
        SetMatrixUniform(c, projectionUniform,
                         projection == PROGRAM_WORLD ? &c.view.projection[0] : &im2dProjection, 4);
        c.projectionProgram = projection;
        if (c.main)
            PortCountersUniforms(4);
    }
    if (program == PROGRAM_IM2D) {
        UpdateIm2DDepthParams(c);
        const bool offscreen = c.view.offscreenTarget != NULL;
        c.uniformCache.im2dFastBottom = bottomPassActive;
        c.uniformCache.im2dFastOffscreen = offscreen;
        c.uniformCache.im2dFastFrontend = !bottomPassActive && !offscreen && PortHudFrontendActive();
        c.uniformCache.im2dFastHudLayout = (!bottomPassActive && !offscreen) ? PortHudLayoutMode() : 0;
        c.uniformCache.im2dFastInfinity = !bottomPassActive && !offscreen && c.infinityDepth;
        c.uniformCache.im2dFastValid = true;
    }
}

// Bind a texture, never NULL
// - citro3d reads a unit's type through the pointer
// - a NULL there aborts on the console
void BindTexture(RenderContext &c, int unit, C3D_Tex *texture)
{
    C3D_Tex *bound = texture ? texture : &whiteTexture;
    c.boundUnits |= (u8)BIT(unit);
    if (c.direct.active)
        EmitTexture(c, unit, bound);
    else
        C3D_TexBind(unit, bound);
}

// Resolve texture pointer and compute immutable sampler words without mutating RasterData
void ResolveTexture(const DrawTexture &source, ResolvedTexture &resolved)
{
    RasterData *data = source.data;
    if (data && data->allocated) {
        const C3D_Tex *tex = &data->texture;
        resolved.texture = &data->texture;
        resolved.alpha = data->alpha;
        resolved.allocated = true;
        resolved.opaqueTex = data->cameraCopy && !data->alpha;
        resolved.alphaOnly = data->alphaOnly;
        const u32 key = ((u32)source.filter & 0xFu) | (((u32)source.addressU & 0xFu) << 4) |
                        (((u32)source.addressV & 0xFu) << 8) | ((data->levels > 1 ? 1u : 0u) << 12) |
                        ((data->cameraCopy ? 1u : 0u) << 13) | ((data->nearestOnly ? 1u : 0u) << 14) |
                        ((data->alphaOnly ? 1u : 0u) << 15) | ((texParamBilinearMip & 1u) << 16);
        const unsigned slot = ((u32)((uintptr_t)data >> 6) ^ ((u32)(uintptr_t)data >> 14)) & TEX_PARAM_CACHE_MASK;
        TexParamCacheEntry &entry = texParamCache[slot];
        u32 param;
        if (entry.data == data && entry.baseParam == data->baseParam && entry.key == key) {
            param = entry.param;
        } else {
            bool linear = source.filter == rwFILTERLINEAR || source.filter == rwFILTERMIPLINEAR ||
                          source.filter == rwFILTERLINEARMIPLINEAR;
            bool mipLinear = !texParamBilinearMip && data->levels > 1 &&
                             (source.filter == rwFILTERLINEARMIPNEAREST || source.filter == rwFILTERLINEARMIPLINEAR);
            GPU_TEXTURE_FILTER_PARAM filt = linear ? GPU_LINEAR : GPU_NEAREST;
            GPU_TEXTURE_FILTER_PARAM mipFilt = mipLinear ? GPU_LINEAR : GPU_NEAREST;
            GPU_TEXTURE_WRAP_PARAM wrapS = data->cameraCopy ? WrapMode(source.addressV) : WrapMode(source.addressU);
            GPU_TEXTURE_WRAP_PARAM wrapT = data->cameraCopy ? WrapMode(source.addressU) : WrapMode(source.addressV);
            if (data->nearestOnly) {
                filt = GPU_NEAREST;
                mipFilt = GPU_NEAREST;
                wrapS = GPU_CLAMP_TO_EDGE;
                wrapT = GPU_CLAMP_TO_EDGE;
            } else if (data->alphaOnly) {
                if (data->levels > 1 && linear)
                    mipFilt = GPU_LINEAR;
                wrapS = GPU_CLAMP_TO_EDGE;
                wrapT = GPU_CLAMP_TO_EDGE;
            }
            param = ComputeTexParam(data->baseParam, filt, filt, mipFilt, wrapS, wrapT);
            entry.data = data;
            entry.baseParam = data->baseParam;
            entry.key = key;
            entry.param = param;
        }
        resolved.border = tex->border;
        resolved.dim = tex->dim;
        resolved.param = param;
        resolved.lodParam = tex->lodParam;
        resolved.fmt = (u8)(tex->fmt & 0xF);
        resolved.address = data->physAddress ? data->physAddress : osConvertVirtToPhys(tex->data);
    } else {
        resolved.texture = &whiteTexture;
        resolved.alpha = data && data->alpha;
        resolved.allocated = false;
        resolved.opaqueTex = false;
        resolved.alphaOnly = false;
        resolved.border = whiteTexture.border;
        resolved.dim = whiteTexture.dim;
        resolved.param = whiteTexture.param;
        resolved.lodParam = whiteTexture.lodParam;
        resolved.fmt = (u8)(whiteTexture.fmt & 0xF);
        resolved.address = whiteTexturePhysAddress ? whiteTexturePhysAddress : osConvertVirtToPhys(whiteTexture.data);
    }
}

// Reserve command-buffer room for 2D vertices, state, and a possible program change.
bool ReserveCommands(RenderContext &c, RwInt32 vertices)
{
    u32 needed = (u32)vertices * GX_WORDS_PER_VERTEX + PORT_CMD_IM2D_OVERHEAD_WORDS;
    if (!PortCmdBufferHasRoom(PortGpuWords(c.writer), *c.writer.size, needed, GX_RESERVED_WORDS) && c.main &&
        frameActive && !c.direct.active)
        EnsurePartRoom(needed);
    if (PortCmdBufferHasRoom(PortGpuWords(c.writer), *c.writer.size, needed, GX_RESERVED_WORDS))
        return true;
    if (!c.droppedDraws)
        PortDiagFailure("gx command buffer", NULL, (int)((needed + GX_RESERVED_WORDS) * 4));
    c.droppedDraws++;
    return false;
}

#ifdef GTASA_3DS_TEST_HARNESS
// Shrink active 3D viewport about its center to isolate fill-rate cost without changing geometry
void ApplyViewSide()
{
    if (gpuCost.viewSide >= 1000)
        return;
    int width = (int)(topTargetWidth * gpuCost.viewSide / 1000);
    int height = (int)(topTargetHeight * gpuCost.viewSide / 1000);
    C3D_SetViewport((topTargetWidth - width) / 2, (topTargetHeight - height) / 2, width, height);
    // Record that C3D_SetViewport cleared the hardware scissor register
    RecordHardwareScissorReset(mainContext);
    mainContext.uniformCache.im2dFastValid = false;
}

// Draw diagnostic full-screen blended quads to measure alpha-blending fill cost
void DrawFillScreens(RenderContext &c)
{
    static const float corners[6][2] = {{0, 0}, {400, 0}, {0, 240}, {400, 0}, {400, 240}, {0, 240}};
    if (gpuCost.fillScreens > 0)
        EnsureTopTargetBound();
    if (gpuCost.fillScreens <= 0 || !frameActive)
        return;
    ExitDirect(c);
    RenderState saved = c.state;
    c.state.texture = NULL;
    c.state.colorWriteMask = GPU_WRITE_COLOR;
    c.state.vertexAlpha = true;
    c.state.fog = false;
    c.state.depthTest = false;
    c.state.depthWrite = false;
    c.state.stencil = false;
    c.state.alphaFunction = rwALPHATESTFUNCTIONALWAYS;
    c.state.sourceBlend = rwBLENDSRCALPHA;
    c.state.destBlend = rwBLENDINVSRCALPHA;
    c.stateDirty = STATE_DIRTY_ALL;
    DrawTexture texture = {NULL, rwFILTERNEAREST, rwTEXTUREADDRESSCLAMP, rwTEXTUREADDRESSCLAMP};
    UseProgram(c, PROGRAM_IM2D);
    ApplyRenderState(c, texture, false);
    for (int screen = 0; screen < gpuCost.fillScreens && ReserveCommands(c, 6); screen++) {
        C3D_ImmDrawBegin(GPU_TRIANGLES);
        for (int i = 0; i < 6; i++) {
            RwIm2DVertex vertex;
            memset(&vertex, 0, sizeof(vertex));
            vertex.x = corners[i][0];
            vertex.y = corners[i][1];
            vertex.z = 0.5f;
            vertex.emissiveColor = FILL_COLOUR;
            SendVertex(&vertex);
        }
        C3D_ImmDrawEnd();
        if (c.main)
            PortCountersDraw(GPU_TRIANGLES, 6, 6, true);
    }
    c.state = saved;
    c.stateDirty = STATE_DIRTY_ALL;
}
#endif

// Enter or stay in direct mono Im2D mode sharing the loaded DVLP; false falls back to citro3d.
bool PrepareDirectIm2D(RenderContext &c)
{
    if (!c.direct.frame || !im2dBuffer || stereoOutputActive || c.view.eyes != 1 || c.view.offscreenTarget ||
        bottomPassActive || bottomLeftBound || RENDER_DEBUG || c.pedLightBound)
        return false;
    const bool frontend = PortHudFrontendActive();
    const int hudLayout = PortHudLayoutMode();
    const bool infinity = c.infinityDepth;
    if (c.activeProgram == PROGRAM_IM2D && c.direct.active && !c.direct.lost) {
        if (c.uniformCache.im2dFastValid && c.projectionProgram == PROGRAM_IM2D && c.native.scissorValid &&
            c.native.scissorMode == SCISSOR_OFF && c.uniformCache.im2dDepthValid && !c.uniformCache.im2dFastBottom &&
            !c.uniformCache.im2dFastOffscreen && c.uniformCache.im2dFastFrontend == frontend &&
            c.uniformCache.im2dFastHudLayout == hudLayout && c.uniformCache.im2dFastInfinity == infinity)
            return true;
        UpdateIm2DProjection(c);
        if (c.direct.lost)
            return false;
        if (im2dProjectionLeft < 0.0f || im2dProjectionRight > DISPLAY_WIDTH || !c.native.scissorValid ||
            c.native.scissorMode != SCISSOR_OFF)
            return false;
        UpdateIm2DDepthParams(c);
        if (c.direct.lost)
            return false;
        c.uniformCache.im2dFastBottom = false;
        c.uniformCache.im2dFastOffscreen = false;
        c.uniformCache.im2dFastFrontend = frontend;
        c.uniformCache.im2dFastHudLayout = hudLayout;
        c.uniformCache.im2dFastInfinity = infinity;
        c.uniformCache.im2dFastValid = true;
        return true;
    }
    const PortDirectShaderDesc *worldDesc = NULL;
    if (c.activeProgram == PROGRAM_WORLD && c.direct.active && !c.direct.lost && directGpuProgram == PROGRAM_WORLD &&
        im2dDirectDescReady && WorldVariantDirectDesc(&worldDesc) && c.native.scissorValid &&
        c.native.scissorMode == SCISSOR_OFF) {
        UpdateIm2DProjection(c);
        if (im2dProjectionLeft < 0.0f || im2dProjectionRight > DISPLAY_WIDTH || !DirectRoom(c, 128))
            return false;
        EmitDirectProgramSwitch(c, &im2dProgram, im2dDirectDesc, im2dAttrInfo);
        directGpuProgram = PROGRAM_IM2D;
        c.activeProgram = PROGRAM_IM2D;
        c.direct.componentsValid = false;
        c.uniformCache.im2dDepthValid = false;
        SetMatrixUniform(c, projectionUniform, &im2dProjection, 4);
        c.projectionProgram = PROGRAM_IM2D;
        UpdateIm2DDepthParams(c);
        c.uniformCache.im2dFastBottom = false;
        c.uniformCache.im2dFastOffscreen = false;
        c.uniformCache.im2dFastFrontend = frontend;
        c.uniformCache.im2dFastHudLayout = hudLayout;
        c.uniformCache.im2dFastInfinity = infinity;
        c.uniformCache.im2dFastValid = true;
        if (c.main) {
            PortCountersChange(PORT_CHANGE_PROGRAM);
            PortCountersUniforms(4);
        }
        return true;
    }
    // Enter direct Im2D cleanly after citro3d or non-world passes when no scissor squeeze is active.
    float left = 0.0f;
    float right = DISPLAY_WIDTH;
    PortHudSqueezeRange(DISPLAY_WIDTH, DISPLAY_HEIGHT, frontend, &left, &right);
    if (left < 0.0f || right > DISPLAY_WIDTH)
        return false;
    ExitDirect(c);
    UseProgram(c, PROGRAM_IM2D);
    if (!c.native.scissorValid || c.native.scissorMode != SCISSOR_OFF)
        return false;
    EnterDirectProgram(c, PROGRAM_IM2D);
    return c.direct.active;
}

RwBool SubmitIndexed(RenderContext &c, RwPrimitiveType type, const RwIm2DVertex *vertices, RwInt32 numVertices,
                     const RwImVertexIndex *indices, RwInt32 numIndices)
{
    if (c.main)
        FarBreak(FAR_BREAK_IM);
    CountType(im2dTypes, type);
    if (!frameActive || !vertices || !indices || numVertices <= 0 || numIndices <= 0 || numVertices > MAX_VERTICES ||
        numIndices > MAX_INDICES)
        return FALSE;
    if (!PortIm2DSupportedPrimitive(type))
        return FALSE;
    RwUInt32 maxIndex = 0;
    for (RwInt32 i = 0; i < numIndices; i++) {
        const RwUInt32 idx = indices[i];
        if (idx > maxIndex)
            maxIndex = idx;
    }
    if (maxIndex >= (RwUInt32)numVertices)
        return FALSE;
    if (c.view.offscreen) {
        c.frameStats.offscreen++;
        return TRUE;
    }
#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
    // Drop the entire Im2D draw when its FX budget class is disabled
    if (!MeterIm2D(c, type, vertices, indices, (RwUInt32)numIndices))
        return TRUE;
#endif
    bool expanded = PortIm2DIsExpandedPrimitive(type);
    RwInt32 submitted = expanded ? PortIm2DTriangleCount(type, numIndices) * 3 : numIndices;
    if (expanded && submitted <= 0)
        return TRUE;
    GPU_Primitive_t gpuType = expanded ? GPU_TRIANGLES : PrimitiveType(type);
    RasterData *stateData = GetRasterData(c.state.texture);
    if (SkipCameraTextureWithData(c, c.state.texture, stateData))
        return TRUE;
    bool directIm2D = PrepareDirectIm2D(c);
    if (directIm2D) {
        if (!ReserveWorldCommands(c))
            return FALSE;
    } else {
        ExitDirect(c);
        if (bottomLeftBound)
            EnsureTopTargetBound();
        if (!ReserveCommands(c, submitted))
            return FALSE;
        UseProgram(c, PROGRAM_IM2D);
    }
    DrawTexture texture;
    texture.data = stateData;
    texture.filter = c.state.filter;
    texture.addressU = c.state.addressU;
    texture.addressV = c.state.addressV;
    ApplyRenderState(c, texture, false);
    if (directIm2D && c.direct.lost) {
        ExitDirect(c);
        ApplyRenderState(c, texture, false);
    }
    DrawIm2D(c, type, vertices, indices, numVertices, numIndices, CameraCopyLayoutData(stateData));
    if (c.main)
        PortCountersDraw(gpuType, (unsigned)submitted, (unsigned)submitted, true);
    NoteDraw(c, gpuType, (u32)submitted, c.state.texture);
    return TRUE;
}

RwBool SubmitPrimitive(RenderContext &c, RwPrimitiveType type, RwIm2DVertex *vertices, RwInt32 numVertices)
{
    if (c.main)
        FarBreak(FAR_BREAK_IM);
    CountType(im2dTypes, type);
    if (!frameActive || !vertices || numVertices <= 0 || numVertices > MAX_VERTICES)
        return FALSE;
    if (!PortIm2DSupportedPrimitive(type))
        return FALSE;
    if (c.view.offscreen) {
        c.frameStats.offscreen++;
        return TRUE;
    }
#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
    // Drop the entire Im2D draw when its FX budget class is disabled
    if (!MeterIm2D(c, type, vertices, NULL, (RwUInt32)numVertices))
        return TRUE;
#endif
    bool expanded = PortIm2DIsExpandedPrimitive(type);
    RwInt32 submitted = expanded ? PortIm2DTriangleCount(type, numVertices) * 3 : numVertices;
    if (expanded && submitted <= 0)
        return TRUE;
    GPU_Primitive_t gpuType = expanded ? GPU_TRIANGLES : PrimitiveType(type);
    RasterData *stateData = GetRasterData(c.state.texture);
    if (SkipCameraTextureWithData(c, c.state.texture, stateData))
        return TRUE;
    bool directIm2D = PrepareDirectIm2D(c);
    if (directIm2D) {
        if (!ReserveWorldCommands(c))
            return FALSE;
    } else {
        ExitDirect(c);
        if (bottomLeftBound)
            EnsureTopTargetBound();
        if (!ReserveCommands(c, submitted))
            return FALSE;
        UseProgram(c, PROGRAM_IM2D);
    }
    DrawTexture texture;
    texture.data = stateData;
    texture.filter = c.state.filter;
    texture.addressU = c.state.addressU;
    texture.addressV = c.state.addressV;
    ApplyRenderState(c, texture, false);
    if (directIm2D && c.direct.lost) {
        ExitDirect(c);
        ApplyRenderState(c, texture, false);
    }
    DrawIm2D(c, type, vertices, NULL, numVertices, numVertices, CameraCopyLayoutData(stateData));
    if (c.main)
        PortCountersDraw(gpuType, (unsigned)submitted, (unsigned)submitted, true);
    NoteDraw(c, gpuType, (u32)submitted, c.state.texture);
    return TRUE;
}

void ApplyProjectionZShift(const RwCamera *camera, float nearPlane, float farPlane, float d3dW2, float d3dW3,
                           float &r2z, float &r2w)
{
    float zOutInf = RwIm2DGetNearScreenZ();
    float zOutSup = RwIm2DGetFarScreenZ();
    float zInInf = camera->projectionType == rwPARALLEL ? nearPlane : (nearPlane != 0.0f ? 1.0f / nearPlane : 0.0f);
    float zInSup = camera->projectionType == rwPARALLEL ? farPlane : (farPlane != 0.0f ? 1.0f / farPlane : 0.0f);
    float zDelta = (zOutSup - zOutInf) * 0.0001f;
    zOutSup -= zDelta;
    zOutInf += zDelta;
    float zInWid = zInSup - zInInf;
    if (fabsf(zInWid) > 1e-12f) {
        float zScale = (zOutSup - zOutInf) / zInWid;
        float baselineZShift = 0.5f * ((zOutSup + zOutInf) - (zScale * (zInSup + zInInf)));
        float delta = camera->zShift - baselineZShift;
        if (fabsf(delta) > 1e-4f) {
            // Reversed depth (near 1, far 0): negative delta pushes farther
            float bias = delta / 16777216.0f;
            if (bias < -1e-3f)
                bias = -1e-3f;
            else if (bias > 1e-3f)
                bias = 1e-3f;
            r2z -= bias * d3dW2;
            r2w -= bias * d3dW3;
        }
    }
}

// Camera view and projection, as D3D9 builds them
// - rotation only: object origins arrive camera-relative
// - PICA rows from D3D clip rows:
//   x = y, y = -x, z = z - w, w = w
// - depth is reversed: near 1, far 0
void SetupView(RenderContext &c, RwCamera *camera)
{
    bool recordingView = c.main && farVerify.recording;
    RwV3d prevOrigin = c.view.origin;
    float prevRotation[3][3];
    bool prevOffscreen = c.view.offscreen;
    C3D_RenderTarget *prevOffscreenTarget = c.view.offscreenTarget;
    if (recordingView)
        memcpy(prevRotation, c.view.rotation, sizeof(prevRotation));
    RwMatrix *ltm = RwFrameGetLTM(RwCameraGetFrame(camera));
    RwMatrix inverse;
    RwMatrixInvert(&inverse, ltm);
    const RwV3d *rows[3] = {&inverse.right, &inverse.up, &inverse.at};
    for (int k = 0; k < 3; k++) {
        c.view.rotation[0][k] = -rows[k]->x;
        c.view.rotation[1][k] = rows[k]->y;
        c.view.rotation[2][k] = rows[k]->z;
    }
    c.view.origin = *RwMatrixGetPos(ltm);
    c.viewSerial++;

    float nearPlane = camera->nearPlane;
    float farPlane = camera->farPlane;
    float range = farPlane - nearPlane;
    float d3dX[4] = {camera->recipViewWindow.x, 0.0f, camera->viewOffset.x * camera->recipViewWindow.x,
                     -(camera->viewOffset.x * camera->recipViewWindow.x)};
    float d3dY[4] = {0.0f, camera->recipViewWindow.y, camera->viewOffset.y * camera->recipViewWindow.y,
                     -(camera->viewOffset.y * camera->recipViewWindow.y)};
    float d3dZ[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float d3dW[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (camera->projectionType == rwPARALLEL) {
        d3dZ[2] = 1.0f / range;
        d3dW[3] = 1.0f;
    } else {
        d3dZ[2] = farPlane / range;
        d3dW[2] = 1.0f;
    }
    d3dZ[3] = -d3dZ[2] * nearPlane;
    C3D_Mtx &projection = c.view.projection[0];
    if (c.view.offscreenTarget) {
        // Offscreen render targets are unrotated, matching texture (u, v) coordinates without tilt
        projection.r[0].x = d3dX[0];
        projection.r[0].y = d3dX[1];
        projection.r[0].z = d3dX[2];
        projection.r[0].w = d3dX[3];
        projection.r[1].x = -d3dY[0];
        projection.r[1].y = -d3dY[1];
        projection.r[1].z = -d3dY[2];
        projection.r[1].w = -d3dY[3];
    } else {
        projection.r[0].x = d3dY[0];
        projection.r[0].y = d3dY[1];
        projection.r[0].z = d3dY[2];
        projection.r[0].w = d3dY[3];
        projection.r[1].x = -d3dX[0];
        projection.r[1].y = -d3dX[1];
        projection.r[1].z = -d3dX[2];
        projection.r[1].w = -d3dX[3];
    }
    projection.r[2].x = d3dZ[0] - d3dW[0];
    projection.r[2].y = d3dZ[1] - d3dW[1];
    projection.r[2].z = d3dZ[2] - d3dW[2];
    projection.r[2].w = d3dZ[3] - d3dW[3];
    projection.r[3].x = d3dW[0];
    projection.r[3].y = d3dW[1];
    projection.r[3].z = d3dW[2];
    projection.r[3].w = d3dW[3];
    // Apply camera zShift as a reversed-depth projection bias for overlapping LOD passes
    ApplyProjectionZShift(camera, nearPlane, farPlane, d3dW[2], d3dW[3], projection.r[2].z, projection.r[2].w);
#ifdef GTASA_3DS_TEST_HARNESS
    // Diagnostic clip override maps every vertex to (2, 2, 2, 1) to skip rasterization
    if (vpath.clip) {
        for (int row = 0; row < 4; row++) {
            projection.r[row].x = 0.0f;
            projection.r[row].y = 0.0f;
            projection.r[row].z = 0.0f;
            projection.r[row].w = row == 3 ? 1.0f : 2.0f;
        }
    }
#endif
    c.view.projection[1] = projection;
    c.view.perspective = projection.r[3].x == 0.0f && projection.r[3].y == 0.0f &&
                         projection.r[3].z == 1.0f && projection.r[3].w == 0.0f;
    UpdateViewProj(c.view);
    c.view.viewWindowX = camera->viewWindow.x;
    c.view.viewWindowY = camera->viewWindow.y;
    c.view.nearPlane = nearPlane;

    // RW linear fog: fogPlane to farPlane
    float fogRange = farPlane - camera->fogPlane;
    c.view.fogScale = fogRange > 0.0f ? 1.0f / fogRange : 0.0f;
    c.view.fogOffset = -camera->fogPlane * c.view.fogScale;
    c.view.fogStart = camera->fogPlane;
    c.view.farPlane = farPlane;
    c.view.invNearPlane = nearPlane > 0.0f ? 1.0f / nearPlane : 0.0f;
    c.view.invFarPlane = farPlane > 0.0f ? 1.0f / farPlane : 0.0f;
    // Skip unbacked camera-texture views while allowing backed offscreen render targets to draw
    RwRaster *raster = RwCameraGetRaster(camera);
    c.view.offscreen = !c.view.offscreenTarget && raster && RwRasterGetType(raster) == rwRASTERTYPECAMERATEXTURE;
    c.view.valid = !c.view.offscreen;
    c.objectValid = false;
    c.objectLtmPtr = NULL;
    c.objectModelViewValid = false;
    c.objectModelViewUploaded = false;
    c.objectMvpUploaded = false;
    c.objectNormalsValid = false;
    c.objectCameraNormalsValid = false;
    if (recordingView) {
        bool viewUnchanged = !c.view.offscreen && !prevOffscreen && c.view.offscreenTarget == prevOffscreenTarget &&
                             !memcmp(&c.view.origin, &prevOrigin, sizeof(prevOrigin)) &&
                             !memcmp(c.view.rotation, prevRotation, sizeof(prevRotation));
        if (!viewUnchanged)
            FarBreak(FAR_BREAK_PART);
    }
#ifdef GTASA_3DS_TEST_HARNESS
    bool isWorldProgram = c.activeProgram == PROGRAM_WORLD || c.activeProgram == PROGRAM_GRASS ||
                          c.activeProgram == PROGRAM_PED || IsSkinProgram(c.activeProgram);
#else
    bool isWorldProgram = c.activeProgram == PROGRAM_WORLD || c.activeProgram == PROGRAM_PED ||
                          IsSkinProgram(c.activeProgram);
#endif
    if (isWorldProgram) {
        if (c.main && farVerify.recording) {
            FarProjectionRecord projRec;
            projRec.projection = c.view.projection[0];
            projRec.fogScale = c.view.fogScale;
            projRec.fogOffset = c.view.fogOffset;
            FarAppend(FAR_RECORD_PROJECTION, projRec);
            if (farVerify.listActive && farVerify.recording) {
                c.projectionProgram = PROGRAM_WORLD;
                farVerify.projectionDirty = true;
            } else {
                SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
                c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_WORLD : PROGRAM_NONE;
                PortCountersUniforms(4);
            }
        } else {
            SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
            c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_WORLD : PROGRAM_NONE;
            if (c.main)
                PortCountersUniforms(4);
        }
    } else if (c.projectionProgram == PROGRAM_WORLD) {
        c.projectionProgram = PROGRAM_NONE;
    }
    c.uniformCache.im2dDepthValid = false;
    c.uniformCache.im2dFastValid = false;
    if (c.activeProgram == PROGRAM_IM2D)
        UpdateIm2DDepthParams(c);
}

// Precompute sparse tilted projection times view rotation for mono MVP fast path.
void UpdateViewProj(RenderView &view)
{
    const C3D_Mtx &p = view.projection[0];
    if (view.perspective && view.eyes == 1 && p.r[0].x == 0.0f && p.r[0].z == 0.0f && p.r[0].w == 0.0f &&
        p.r[1].y == 0.0f && p.r[1].z == 0.0f && p.r[1].w == 0.0f && p.r[2].x == 0.0f && p.r[2].y == 0.0f) {
        const float p0y = p.r[0].y;
        const float p1x = p.r[1].x;
        const float p2z = p.r[2].z;
        for (int k = 0; k < 3; k++) {
            view.viewProj[0][k] = p0y * view.rotation[1][k];
            view.viewProj[1][k] = p1x * view.rotation[0][k];
            view.viewProj[2][k] = p2z * view.rotation[2][k];
        }
        view.viewProjValid = true;
    } else {
        view.viewProjValid = false;
    }
}

void EnsureObjectModelView(RenderContext &c)
{
    if (!c.objectValid || c.objectModelViewValid)
        return;
    const float (*effectiveModel)[3] = c.objectModel;
    const float *effectiveTranslation = c.objectTranslation;
    float scaledModel[3][3];
    float shiftedTranslation[3];
    if (!c.objectUnpacked) {
        PortWorldComposeModel(c.objectModel, c.objectTranslation, c.objectPosOffset, c.objectPosScale, scaledModel,
                              shiftedTranslation);
        effectiveModel = scaledModel;
        effectiveTranslation = shiftedTranslation;
    }
    if (c.objectUnpacked && c.objectIdentity) {
        for (int i = 0; i < 3; i++) {
            c.objectModelView[i].x = c.view.rotation[i][0];
            c.objectModelView[i].y = c.view.rotation[i][1];
            c.objectModelView[i].z = c.view.rotation[i][2];
            c.objectModelView[i].w = c.view.rotation[i][0] * effectiveTranslation[0] +
                                     c.view.rotation[i][1] * effectiveTranslation[1] +
                                     c.view.rotation[i][2] * effectiveTranslation[2];
        }
    } else {
        for (int i = 0; i < 3; i++) {
            c.objectModelView[i].x = c.view.rotation[i][0] * effectiveModel[0][0] +
                                     c.view.rotation[i][1] * effectiveModel[0][1] +
                                     c.view.rotation[i][2] * effectiveModel[0][2];
            c.objectModelView[i].y = c.view.rotation[i][0] * effectiveModel[1][0] +
                                     c.view.rotation[i][1] * effectiveModel[1][1] +
                                     c.view.rotation[i][2] * effectiveModel[1][2];
            c.objectModelView[i].z = c.view.rotation[i][0] * effectiveModel[2][0] +
                                     c.view.rotation[i][1] * effectiveModel[2][1] +
                                     c.view.rotation[i][2] * effectiveModel[2][2];
            c.objectModelView[i].w = c.view.rotation[i][0] * effectiveTranslation[0] +
                                     c.view.rotation[i][1] * effectiveTranslation[1] +
                                     c.view.rotation[i][2] * effectiveTranslation[2];
        }
    }
    c.objectModelViewValid = true;
}

// Store raw object transform and defer modelview or MVP math until draw dispatch.
void SetObjectMatrix(RenderContext &c, const float model[3][3], const float translation[3], const float posOffset[3],
                     const float posScale[3])
{
    if (c.objectValid && !c.objectLtmPtr && c.objectViewSerial == c.viewSerial &&
        translation[0] == c.objectTranslation[0] && translation[1] == c.objectTranslation[1] &&
        translation[2] == c.objectTranslation[2] && !memcmp(model, c.objectModel, sizeof(c.objectModel)) &&
        !memcmp(posOffset, c.objectPosOffset, sizeof(c.objectPosOffset)) &&
        !memcmp(posScale, c.objectPosScale, sizeof(c.objectPosScale)))
        return;
    const bool unpacked = posScale[0] == 1.0f && posScale[1] == 1.0f && posScale[2] == 1.0f &&
                          posOffset[0] == 0.0f && posOffset[1] == 0.0f && posOffset[2] == 0.0f;
    memcpy(c.objectModel, model, sizeof(c.objectModel));
    memcpy(c.objectTranslation, translation, sizeof(c.objectTranslation));
    memcpy(c.objectPosOffset, posOffset, sizeof(c.objectPosOffset));
    memcpy(c.objectPosScale, posScale, sizeof(c.objectPosScale));
    c.objectLtmPtr = NULL;
    c.objectViewSerial = c.viewSerial;
    c.objectUnpacked = unpacked;
    c.objectIdentity = unpacked && IsIdentity3x3(model);
    c.objectValid = true;
    c.objectModelViewValid = false;
    c.objectModelViewUploaded = false;
    c.objectMvpUploaded = false;
    c.objectNormalsValid = false;
    c.objectCameraNormalsValid = false;
    if (c.main && (IsSkinProgram(c.activeProgram) || skinCachePopulated))
        InvalidateSkinCache();
}

static void SetObjectMatrixRw(RenderContext &c, const RwMatrix *ltm, const float posOffset[3], const float posScale[3])
{
    const float tx = (ltm ? ltm->pos.x : 0.0f) - c.view.origin.x;
    const float ty = (ltm ? ltm->pos.y : 0.0f) - c.view.origin.y;
    const float tz = (ltm ? ltm->pos.z : 0.0f) - c.view.origin.z;
    const bool unpacked = !posOffset || (posScale[0] == 1.0f && posScale[1] == 1.0f && posScale[2] == 1.0f &&
                                         posOffset[0] == 0.0f && posOffset[1] == 0.0f && posOffset[2] == 0.0f);
    if (c.objectValid && c.objectLtmPtr == ltm && c.objectViewSerial == c.viewSerial &&
        c.objectUnpacked == unpacked && tx == c.objectTranslation[0] && ty == c.objectTranslation[1] &&
        tz == c.objectTranslation[2]) {
        const bool samePack =
            unpacked || (memcmp(posOffset, c.objectPosOffset, sizeof(c.objectPosOffset)) == 0 &&
                         memcmp(posScale, c.objectPosScale, sizeof(c.objectPosScale)) == 0);
        if (samePack) {
            if (!ltm) {
                if (c.objectIdentity)
                    return;
            } else if (c.objectModel[0][0] == ltm->right.x && c.objectModel[0][1] == ltm->right.y &&
                       c.objectModel[0][2] == ltm->right.z && c.objectModel[1][0] == ltm->up.x &&
                       c.objectModel[1][1] == ltm->up.y && c.objectModel[1][2] == ltm->up.z &&
                       c.objectModel[2][0] == ltm->at.x && c.objectModel[2][1] == ltm->at.y &&
                       c.objectModel[2][2] == ltm->at.z) {
                return;
            }
        }
    }
    if (ltm) {
        c.objectModel[0][0] = ltm->right.x;
        c.objectModel[0][1] = ltm->right.y;
        c.objectModel[0][2] = ltm->right.z;
        c.objectModel[1][0] = ltm->up.x;
        c.objectModel[1][1] = ltm->up.y;
        c.objectModel[1][2] = ltm->up.z;
        c.objectModel[2][0] = ltm->at.x;
        c.objectModel[2][1] = ltm->at.y;
        c.objectModel[2][2] = ltm->at.z;
        c.objectIdentity = unpacked && IsIdentity3x3(c.objectModel);
    } else {
        c.objectModel[0][0] = 1.0f;
        c.objectModel[0][1] = 0.0f;
        c.objectModel[0][2] = 0.0f;
        c.objectModel[1][0] = 0.0f;
        c.objectModel[1][1] = 1.0f;
        c.objectModel[1][2] = 0.0f;
        c.objectModel[2][0] = 0.0f;
        c.objectModel[2][1] = 0.0f;
        c.objectModel[2][2] = 1.0f;
        c.objectIdentity = unpacked;
    }
    c.objectTranslation[0] = tx;
    c.objectTranslation[1] = ty;
    c.objectTranslation[2] = tz;
    if (unpacked) {
        c.objectPosOffset[0] = c.objectPosOffset[1] = c.objectPosOffset[2] = 0.0f;
        c.objectPosScale[0] = c.objectPosScale[1] = c.objectPosScale[2] = 1.0f;
    } else {
        memcpy(c.objectPosOffset, posOffset, sizeof(c.objectPosOffset));
        memcpy(c.objectPosScale, posScale, sizeof(c.objectPosScale));
    }
    c.objectLtmPtr = ltm;
    c.objectViewSerial = c.viewSerial;
    c.objectUnpacked = unpacked;
    c.objectValid = true;
    c.objectModelViewValid = false;
    c.objectModelViewUploaded = false;
    c.objectMvpUploaded = false;
    c.objectNormalsValid = false;
    c.objectCameraNormalsValid = false;
    if (c.main && (IsSkinProgram(c.activeProgram) || skinCachePopulated))
        InvalidateSkinCache();
}

bool SameLights(const PortWorldLights &a, const PortWorldLights &b, int count)
{
    if (a.directionals != b.directionals || a.locals != b.locals || a.hasSunDir != b.hasSunDir ||
        a.sunIndex != b.sunIndex || memcmp(&a.ambient, &b.ambient, 3 * sizeof(RwReal)))
        return false;
    for (int i = 0; i < count; i++)
        if (memcmp(&a.direction[i], &b.direction[i], sizeof(RwV3d)) ||
            memcmp(&a.color[i], &b.color[i], 3 * sizeof(RwReal)))
            return false;
    for (int i = 0; i < a.locals; i++)
        if (memcmp(&a.local[i], &b.local[i], sizeof(PortLocalLight)))
            return false;
    return true;
}

void ReportScene(RenderContext &c)
{
    c.sceneTotals.rejected += c.frameStats.rejected;
#ifdef GTASA_3DS_RUN_REPORTS
    c.sceneTotals.draws += c.frameStats.draws;
    c.sceneTotals.vertices += c.frameStats.vertices;
    c.sceneTotals.indices += c.frameStats.indices;
    c.sceneTotals.whiteDraws += c.frameStats.whiteDraws;
    rejectedTotal += c.frameStats.rejected;
    c.sceneTotals.offscreen += c.frameStats.offscreen;
    c.sceneTotals.cameraTextureDraws += c.frameStats.cameraTextureDraws;
    c.sceneTotals.cameraCopies += c.frameStats.cameraCopies;
    c.sceneTotals.cameraCopyUs += c.frameStats.cameraCopyUs;
    c.sceneTotals.locals += c.frameStats.locals;
    c.sceneTotals.localsDropped += c.frameStats.localsDropped;
    c.sceneTotals.directionalsDropped += c.frameStats.directionalsDropped;
#endif
    if (!c.frameStats.draws && !c.frameStats.rejected)
        return;
    if (RENDER_DEBUG)
        ReportDebug(c);
#ifdef GTASA_3DS_RUN_REPORTS
    if (!sceneFrames)
        sceneStartTick = svcGetSystemTick();
    u64 ticks = svcGetSystemTick() - sceneStartTick;
    if (++sceneFrames < 2 || ticks < SCENE_REPORT_TICKS)
        return;
    unsigned long frameUs = (unsigned long)(ticks / (SYSCLOCK_ARM11 / 1000000) / (sceneFrames - 1));
    PortMemoryUsage usage;
    PortMemoryGetUsage(&usage);
    char detail[352];
    snprintf(detail, sizeof(detail),
             "scene draws=%u vertices=%u indices=%u white=%u rejected=%u offscreen=%u gx=%lu geometry=%lu/%lu "
             "transient=%lu frameUs=%lu degraded=%u texLinear=%u fog=%d/%d/%08lx camtex=%u "
             "four=%u/%u five=%u/%u locals=%u dropped=%u/%u camcopy=%u/%u",
             c.sceneTotals.draws / sceneFrames, c.sceneTotals.vertices / sceneFrames, c.sceneTotals.indices / sceneFrames,
             c.sceneTotals.whiteDraws / sceneFrames, c.sceneTotals.rejected, c.sceneTotals.offscreen / sceneFrames,
             (unsigned long)(C3D_GetCmdBufUsage() * GX_COMMAND_BUFFER_BYTES), (unsigned long)geometryBytes,
             (unsigned long)geometryPeak, (unsigned long)transientPeak, frameUs, usage.degradedTextures,
             textureLinearFails, (int)c.view.fogStart, (int)c.view.farPlane, (unsigned long)c.state.fogColor,
             c.sceneTotals.cameraTextureDraws / sceneFrames,
             c.components.fourDraws, c.components.fourVertices, c.components.fiveDraws, c.components.fiveVertices,
             c.sceneTotals.locals / sceneFrames, c.sceneTotals.localsDropped, c.sceneTotals.directionalsDropped,
             c.sceneTotals.cameraCopies / sceneFrames, c.sceneTotals.cameraCopyUs / sceneFrames);
    PortDiagReport("renderer", detail);
    // Log received RenderWare primitive type counts prior to list expansion
    snprintf(detail, sizeof(detail), "primitives im2d=%lu/%lu/%lu/%lu/%lu/%lu im3d=%lu/%lu/%lu/%lu/%lu/%lu",
             im2dTypes[rwPRIMTYPETRILIST], im2dTypes[rwPRIMTYPETRISTRIP], im2dTypes[rwPRIMTYPETRIFAN],
             im2dTypes[rwPRIMTYPELINELIST], im2dTypes[rwPRIMTYPEPOLYLINE],
             im2dTypes[rwPRIMTYPEPOINTLIST] + im2dTypes[0], im3dTypes[rwPRIMTYPETRILIST],
             im3dTypes[rwPRIMTYPETRISTRIP], im3dTypes[rwPRIMTYPETRIFAN], im3dTypes[rwPRIMTYPELINELIST],
             im3dTypes[rwPRIMTYPEPOLYLINE], im3dTypes[rwPRIMTYPEPOINTLIST] + im3dTypes[0]);
    PortDiagReport("renderer", detail);
    FormatVramTexReport(detail, sizeof(detail));
    PortDiagReport("renderer", detail);
    memset(&c.sceneTotals, 0, sizeof(c.sceneTotals));
    sceneFrames = 0;
#endif
}

// Keep extra GX queue entries free when front-buffer copy and bloom remain
int PartsQueueReserve()
{
    int reserve = PARTS_QUEUE_RESERVE + (farVerify.listPending ? 1 : 0);
    if (!PortVfxGetBloom() || bloomUsedThisFrame)
        return reserve;
    return reserve + 6;
}

// Flush accumulated commands and transient data as an early GPU command list part:
// - the first part starts citro3d's GX command queue running immediately
void SendPart(RenderContext &c, gxCmdQueue_s *queue)
{
    PORT_RENDER_BEGIN(sendPart, PORT_RENDER_PART_TAIL);
    // Join any active async far-list job first so GPU order is preserved
    if (c.main)
        CollectFarList();
    if (c.main)
        FarBreak(FAR_BREAK_PART);
    unsigned long long start = PortCountersNow();
    // Direct draws: the split flushes the framebuffer
    // - direct writes follow gpuCmdBuf: path stays
    if (c.direct.active && c.direct.drawn) {
        __C3D_Context.flags |= BIT(1);
        c.direct.drawn = false;
    }
    PortSkinJobsJoinDrawn();
    FlushForGpu(transientBuffer + parts.flushed, transientUsed - parts.flushed);
    parts.flushed = transientUsed;
    // Blanket mode: the whole heap, per part
    PortGpuFrameFlush();
    // Exit a lost direct writer before splitting so the next part can re-enter cleanly.
    if (c.direct.active && c.direct.lost)
        ExitDirect(c);
    // Commit direct command writer around C3D_FrameSplit so buffer offsets stay synchronized
    bool reopen = c.writer.open;
    if (reopen)
        PortGpuCommit(c.writer);
    EnsureGxQueueRoom(2);
    C3D_FrameSplit(GX_CMDLIST_FLUSH);
    c.direct.lost = false;
    if (reopen)
        PortGpuOpen(c.writer);
    if (!parts.count) {
        if (!firstGpuSubmitTick)
            firstGpuSubmitTick = svcGetSystemTick();
        parts.firstTick = start;
    }
    gxCmdQueueRun(queue);
    parts.count++;
    parts.nextDraws = c.frameStats.draws + PARTS_STEP_DRAWS;
    PORT_RENDER_END(sendPart);
}

void SetWorldLights(RenderContext &c, const PortWorldLights *lights)
{
    c.globalLightsOnlyValid = false;
    bool hadLocals = c.localCount > 0;
    c.lightsLit = lights != NULL;
    c.lightsDirectional = lights && lights->directionals > 0;
    c.lightsLocal = lights && lights->locals > 0;
    c.localCount = lights ? lights->locals : 0;
    if (!lights) {
        c.currentLightsValid = false;
        if (hadLocals) {
            SetIntUniform(c, worldUniforms.localLoop, 0, 0, 1, 0);
            c.uniformCache.lightsValid = false;
            if (c.main)
                InvalidateSkinCache();
        }
        return;
    }
    int count = lights->directionals < PORT_MAX_DIRECTIONALS ? lights->directionals : PORT_MAX_DIRECTIONALS;
    if (c.uniformCache.lightsValid && SameLights(*lights, c.uniformCache.lights, count)) {
        if (!c.currentLightsValid) {
            CopyActiveLights(c.currentLights, *lights);
            c.currentLightsValid = true;
            c.currentLightsSerial++;
        }
        return;
    }
    CopyActiveLights(c.currentLights, *lights);
    c.currentLightsValid = true;
    c.currentLightsSerial++;
    CopyActiveLights(c.uniformCache.lights, *lights);
    c.uniformCache.lightsValid = true;
    c.worldUniformsCached = true;
    if (c.main)
        InvalidateSkinCache();
    SetFloatUniform(c, worldUniforms.ambient, lights->ambient.red, lights->ambient.green, lights->ambient.blue, 0.0f);
    C3D_FVec directions[PORT_MAX_DIRECTIONALS];
    C3D_FVec colors[PORT_MAX_DIRECTIONALS];
    for (int i = 0; i < count; i++) {
        directions[i] = FVec4_New(lights->direction[i].x, lights->direction[i].y, lights->direction[i].z, 0.0f);
        colors[i] = FVec4_New(lights->color[i].red, lights->color[i].green, lights->color[i].blue, 0.0f);
    }
    if (count > 0) {
        SetFloatUniforms(c, worldUniforms.lightDirection, directions, count);
        SetFloatUniforms(c, worldUniforms.lightColor, colors, count);
        SetIntUniform(c, worldUniforms.lightLoop, count - 1, 0, 1, 0);
    }
    if (lights->locals > 0) {
        C3D_FVec positions[PORT_MAX_LOCALS];
        C3D_FVec localDirections[PORT_MAX_LOCALS];
        C3D_FVec localColors[PORT_MAX_LOCALS];
        for (int i = 0; i < lights->locals; i++) {
            positions[i] = FVec4_New(lights->local[i].position[0], lights->local[i].position[1],
                                     lights->local[i].position[2], lights->local[i].position[3]);
            localDirections[i] = FVec4_New(lights->local[i].direction[0], lights->local[i].direction[1],
                                           lights->local[i].direction[2], lights->local[i].direction[3]);
            localColors[i] = FVec4_New(lights->local[i].color[0], lights->local[i].color[1],
                                       lights->local[i].color[2], lights->local[i].color[3]);
        }
        SetFloatUniforms(c, worldUniforms.localPosition, positions, lights->locals);
        SetFloatUniforms(c, worldUniforms.localDirection, localDirections, lights->locals);
        SetFloatUniforms(c, worldUniforms.localColor, localColors, lights->locals);
        SetIntUniform(c, worldUniforms.localLoop, lights->locals - 1, 0, 1, 0);
    } else if (hadLocals)
        SetIntUniform(c, worldUniforms.localLoop, 0, 0, 1, 0);
    if (c.main)
        PortCountersUniforms(1 + 2 * count + (count > 0) + 3 * lights->locals + (lights->locals > 0));
}

void SetDayNight(RenderContext &c, RwReal balance)
{
    c.dayNightBalance = balance;
}

void ResolveDrawWithTexture(RenderContext &c, const PortWorldMesh &mesh, const ResolvedTexture &resolvedTex,
                            bool grass, ResolvedDraw &draw)
{
    c.state.vertexAlpha = mesh.vertexAlpha;
#ifdef GTASA_3DS_TEST_HARNESS
    draw.plain = c.direct.active && !c.renderPassSet && vpath.pack == VERTEX_PATH_START.pack &&
                 vpath.vram == VERTEX_PATH_START.vram && vpath.indexBits == VERTEX_PATH_START.indexBits &&
                 vpath.lists == VERTEX_PATH_START.lists;
#else
    (void)grass;
    draw.plain = c.direct.active && !c.renderPassSet;
#endif
    if (!draw.plain)
        return;
    draw.texture = resolvedTex;
    draw.textureAlpha = draw.texture.alpha;
    draw.textured = draw.texture.allocated;
    draw.lit = mesh.lit && c.lightsLit;
    draw.directionals = draw.lit && mesh.directionals && c.lightsDirectional;
    draw.locals = draw.lit && mesh.directionals && c.lightsLocal;
#ifdef GTASA_3DS_TEST_HARNESS
    draw.grass = grass;
#endif
    draw.fogStage = c.state.fog && PortDrawPassOn(PORT_PASS_FOG);
    draw.blendPass = PortDrawPassOn(PORT_PASS_BLEND);
    draw.cull = CullMode(c.state.cullMode);
#ifdef GTASA_3DS_TEST_HARNESS
    if (vpath.cull)
        draw.cull = vpath.cull == 1 ? CullMode(rwCULLMODECULLBACK) : GPU_CULL_NONE;
#endif
    draw.geometry.vertices = mesh.vertices;
    draw.geometry.indices = mesh.indices;
    draw.geometry.count = mesh.numIndices;
    draw.geometry.drawn = mesh.numIndices;
    draw.geometry.primitive = mesh.primitive;
    draw.geometry.stride = sizeof(PortWorldVertex);
#ifdef GTASA_3DS_TEST_HARNESS
    if (vpath.percent == 50) {
        RwUInt32 half = mesh.primitive == GPU_TRIANGLES ? mesh.numIndices / 6 * 3 : mesh.numIndices / 2;
        if (half >= 3)
            draw.geometry.drawn = half;
    }
    draw.geometry.repeats = vpath.percent == 200 ? 2 : 1;
    draw.geometry.narrow = false;
#endif
    draw.geometry.vertexAddress = mesh.vertexPhysAddr ? mesh.vertexPhysAddr : osConvertVirtToPhys(mesh.vertices);
    draw.geometry.indexAddress = mesh.indexPhysAddr ? mesh.indexPhysAddr : osConvertVirtToPhys(mesh.indices);
    // Packed vertex layouts fix stride and component count; float meshes select 4 or 5
    if (PortWorldLayoutPacked(mesh.vertexLayout)) {
        draw.geometry.layout = mesh.vertexLayout;
        draw.geometry.four = PortWorldLayoutFour(mesh.vertexLayout);
        draw.geometry.permutation = kLayoutPerm[draw.geometry.layout];
        draw.geometry.config = kLayoutCfg[draw.geometry.layout];
        draw.geometry.stride = kLayoutStride[draw.geometry.layout];
#ifdef GTASA_3DS_TEST_HARNESS
        draw.geometry.fetchedBytes = kLayoutStride[draw.geometry.layout];
#endif
    } else {
#ifdef GTASA_3DS_TEST_HARNESS
        draw.geometry.four = vpath.four && draw.plain && !grass && !draw.directionals && !draw.locals && !mesh.rows &&
                             DefaultVertexPath();
        draw.geometry.layout = draw.geometry.four ? PORT_WORLD_LAYOUT_FLOAT_4 : PORT_WORLD_LAYOUT_FLOAT_5;
        WorldBufferLayout(sizeof(PortWorldVertex), &draw.geometry.permutation, &draw.geometry.config);
        if (draw.geometry.four)
            PortWorldComponentLayout(true, &draw.geometry.permutation, &draw.geometry.config);
        draw.geometry.fetchedBytes = WorldFetchedBytes();
#else
        draw.geometry.four = draw.plain && !draw.directionals && !draw.locals && !mesh.rows;
        draw.geometry.layout = draw.geometry.four ? PORT_WORLD_LAYOUT_FLOAT_4 : PORT_WORLD_LAYOUT_FLOAT_5;
        draw.geometry.permutation = kLayoutPerm[draw.geometry.layout];
        draw.geometry.config = kLayoutCfg[draw.geometry.layout];
#endif
    }
#ifdef GTASA_3DS_TEST_HARNESS
    draw.geometry.unitOff = gpuCost.unitOff;
#endif
}

bool WriteDraw(RenderContext &c, const PortWorldMesh &mesh, const ResolvedDraw &draw)
{
    c.state.vertexAlpha = mesh.vertexAlpha;
    ApplyResolvedRenderState(c, draw.texture, true, draw.fogStage, draw.cull, draw.blendPass);
#ifdef GTASA_3DS_TEST_HARNESS
    const bool drawGrass = draw.grass;
#else
    const bool drawGrass = false;
#endif
    const bool useMvp = CanUseWorldMvp(c, drawGrass, false, draw.locals, false, mesh.rows);
    SetBoolUniforms(c, draw.lit, draw.directionals, c.dayNightBalance >= 0.0f, c.state.fog, draw.locals,
                    mesh.infinityDepth, useMvp);
    SetMaterialColor(c, mesh.color);
    SetUniform(c, worldUniforms.surface, c.uniformCache.surface, c.uniformCache.surfaceValid,
               mesh.surfaceAmbient, mesh.surfaceDiffuse, 0.0f, 0.0f);
    SetUniform(c, worldUniforms.shading, c.uniformCache.shading, c.uniformCache.shadingValid, c.dayNightBalance,
               c.view.fogScale, c.view.fogOffset, 0.0f);
    // Grass vertices carry raw float UVs and skip packed 16-bit UV scaling
    if (!drawGrass)
        SetUvTransform(c, mesh);
    ApplyPlainPass(c, draw.fogStage);
#ifdef GTASA_3DS_TEST_HARNESS
    if (draw.grass)
        SetFloatUniform(c, grassBendUniform, mesh.bend, mesh.bend, 0.0f, 0.0f);
#endif
    EnsureObjectTransform(c, useMvp, draw.directionals, draw.locals);
    RecordDebugDraw(c, mesh, draw.lit, draw.textureAlpha, draw.textured);
    return WriteDirect(c, mesh, draw.geometry);
}

#ifdef GTASA_3DS_TEST_HARNESS
bool DefaultVertexPath()
{
    return vpath.attributes == VERTEX_PATH_START.attributes && vpath.fields == VERTEX_PATH_START.fields &&
           vpath.pack == VERTEX_PATH_START.pack && vpath.vram == VERTEX_PATH_START.vram &&
           vpath.indexBits == VERTEX_PATH_START.indexBits && vpath.lists == VERTEX_PATH_START.lists &&
           vpath.cull == VERTEX_PATH_START.cull && vpath.clip == VERTEX_PATH_START.clip &&
           vpath.percent == VERTEX_PATH_START.percent;
}
#endif

}  // namespace Render3ds

void PortRenderSetDirectDraws(bool enabled)
{
    mainContext.direct.enabled = enabled;
}

void PortRenderSetMipFilter(bool bilinear)
{
    const u32 want = bilinear ? 1u : 0u;
    if (PortVfxGetBilinearMip() == bilinear && texParamBilinearMip == want)
        return;
    PortVfxSetBilinearMip(bilinear);
    texParamBilinearMip = want;
    mainContext.native.textureValid = false;
    mainContext.passTextureValid = false;
}

#ifdef GTASA_3DS_TEST_HARNESS
// Must be called before InitializeGraphics because shader selection occurs once at startup
void PortRenderSetWorldApart(bool apart)
{
    worldApartRequested = apart;
}

bool PortDrawPassOn(int pass)
{
    return !(gpuCost.passesOff & (1u << pass));
}

void PortDrawPassSet(int pass, bool on)
{
    if (pass < 0 || pass >= PORT_PASSES)
        return;
    if (on)
        gpuCost.passesOff &= ~(1u << pass);
    else
        gpuCost.passesOff |= 1u << pass;
}

void PortRenderSetViewSide(unsigned thousandths)
{
    gpuCost.viewSide = thousandths < 1000 ? thousandths : 1000;
}

void PortRenderSetFillScreens(int screens)
{
    gpuCost.fillScreens = screens > 0 ? screens : 0;
}

// Stage vertex-path override for the next frame; returns false on invalid inputs
bool PortRenderSetVertexPath(int part, int value)
{
    VertexPathSwitches &want = vpathWanted;
    bool flag = value == 0 || value == 1;
    switch (part) {
    case PORT_VPATH_ATTRIBUTES:
        if (value < 1 || value > 5)
            return false;
        want.attributes = value;
        return true;
    case PORT_VPATH_FIELDS:
        if (value < 0 || value > 31 || want.pack)
            return false;
        want.fields = value;
        return true;
    case PORT_VPATH_PACK:
        want.pack = flag ? value != 0 : want.pack;
        if (want.pack)
            want.fields = 0;
        return flag;
    case PORT_VPATH_VRAM:
        want.vram = flag ? value != 0 : want.vram;
        return flag;
    case PORT_VPATH_INDEX:
        if (value != 8 && value != 16)
            return false;
        want.indexBits = value;
        return true;
    case PORT_VPATH_LIST:
        want.lists = flag ? value != 0 : want.lists;
        return flag;
    case PORT_VPATH_CULL:
        if (value < 0 || value > 2)
            return false;
        want.cull = value;
        return true;
    case PORT_VPATH_CLIP:
        want.clip = flag ? value != 0 : want.clip;
        return flag;
    case PORT_VPATH_TRIS:
        if (value != 50 && value != 100 && value != 200)
            return false;
        want.percent = value;
        return true;
    case PORT_VPATH_FOUR:
        want.four = flag ? value != 0 : want.four;
        return flag;
    default:
        return false;
    }
}

// Tombstone copy-cache entries before freed source addresses can be reused by new allocations
void PortRenderGeometryGone(const void *storage, size_t bytes)
{
    if (!copies.arena)
        return;
    uintptr_t start = (uintptr_t)storage;
    for (unsigned i = 0; i < COPY_SLOTS; i++) {
        if ((uintptr_t)copies.indices[i].source - start < bytes) {
            copies.indices[i].source = COPY_GONE;
            copies.gone++;
        }
        if ((uintptr_t)copies.vertices[i].source - start < bytes) {
            copies.vertices[i].source = (const PortWorldVertex *)COPY_GONE;
            copies.gone++;
        }
    }
}

bool PortRenderSetWorldVariant(int variant)
{
    if (variant < WORLD_START || variant > WORLD_SHORT || !worldVariantReady[variant])
        return false;
    gpuCost.worldWanted = variant;
    return true;
}
#endif

void PortRenderSetIm2DBuffer(bool enabled)
{
    im2dEnabled = enabled;
    im2dBuffer = enabled;
}

#ifdef GTASA_3DS_TEST_HARNESS
void PortRenderCompareIm2D(bool im2d)
{
    compareIm2D = im2d;
}
#endif

void PortRenderCountIm3DType(RwPrimitiveType type)
{
    CountType(im3dTypes, type);
}

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
bool PortRenderIm3DMeter(RwPrimitiveType type, const void *vertices, RwInt32 stride, const RwImVertexIndex *indices,
                         RwUInt32 count, const RwMatrix *ltm, bool vertexAlpha)
{
    if (!FxBlended(mainContext.state, vertexAlpha))
        return true;
    PortFxClass cls = FxClass();
    bool expanded = PortIm3DIsExpandedPrimitive(type);
    unsigned triangles = expanded ? (unsigned)PortIm3DExpandedTriangleCount(type, count) : FxTriangles(type, count);
    if (!PortFxClassDraw(cls, triangles))
        return false;
    if (!PortFxMeterOn() || !triangles)
        return true;
    float screens = 0.0f;
    if (expanded) {
        PortIm3DViewBasis view;
        PortRenderGetViewBasis(&view);
        RwUInt32 prims = PortIm3DCappedPrimitiveCount(type, count);
        for (RwUInt32 p = 0; p < prims; p++) {
            RwUInt32 s0 = 0, s1 = 0;
            if (!PortIm3DPrimitiveIndices(type, indices, p, &s0, &s1))
                continue;
            PortIm3DEndpoint quad[4];
            bool ok = false;
            if (type == rwPRIMTYPEPOINTLIST) {
                PortIm3DEndpoint pt;
                Im3DMeterEndpoint(vertices, stride, s0, ltm, &pt);
                ok = PortIm3DExpandPoint(pt, view, quad);
            } else {
                PortIm3DEndpoint a, b;
                Im3DMeterEndpoint(vertices, stride, s0, ltm, &a);
                Im3DMeterEndpoint(vertices, stride, s1, ltm, &b);
                ok = PortIm3DExpandSegment(a, b, view, quad);
            }
            if (!ok)
                continue;
            float clip[4][4];
            for (int c = 0; c < 4; c++)
                Im3DClipCameraRelative(quad[c].pos, clip[c]);
            screens += PortFxTriangleScreens(clip[0], clip[1], clip[2]);
            screens += PortFxTriangleScreens(clip[0], clip[2], clip[3]);
        }
    } else {
        for (unsigned triangle = 0; triangle < triangles; triangle++) {
            float clip[3][4];
            for (unsigned corner = 0; corner < 3; corner++) {
                RwUInt32 listed = triangle * 3 + corner;
                RwUInt32 source = (RwUInt32)ListedVertex(type, (RwInt32)listed);
                RwUInt32 index = indices ? indices[source] : source;
                const RxObjSpace3DVertex &vertex =
                    *(const RxObjSpace3DVertex *)((const RwUInt8 *)vertices + index * stride);
                Im3DClip(vertex, ltm, clip[corner]);
            }
            screens += PortFxTriangleScreens(clip[0], clip[1], clip[2]);
        }
    }
    PortFxClassFill(cls, screens);
    return true;
}
#endif

void PortRenderSetTransientBytes(size_t bytes)
{
    // Startup only: the ring is allocated once
    if (!transientBuffer)
        transientBytes = bytes;
}

#ifdef GTASA_3DS_TEST_HARNESS
bool PortRenderGrassProgramReady()
{
    return grassProgramReady;
}
#endif

RwUInt32 PortRenderFrameSerial()
{
    return frameSerial;
}

#ifdef GTASA_3DS_TEST_HARNESS
// Schedule A/B path override for the next frame; non-negative labels log colour-buffer hashes
void PortRenderCompareFrame(int label, bool directPath)
{
    compare.set = true;
    compare.label = label;
    compare.direct = directPath;
}
#endif

void PortRenderSetCommandParts(bool enabled)
{
    parts.enabled = enabled;
    parts.overridden = false;
}

#ifdef GTASA_3DS_TEST_HARNESS
void PortRenderOverrideCommandParts(int mode)
{
    if (mode < 0) {
        parts.overridden = false;
        parts.enabled = true;
    } else {
        parts.overridden = true;
        parts.enabled = mode != 0;
    }
}

void PortRenderSetCommandChecksum(bool enabled)
{
    commandChecksum.enabled = enabled;
    commandChecksum.frame = 0;
    commandChecksum.lists = 0;
    commandChecksum.words = 0;
    commandChecksum.sum = 2166136261u;
    memset(commandChecksum.parts, 0, sizeof(commandChecksum.parts));
}

void PortRenderCompareParts(bool enabled)
{
    compareParts = enabled;
}
#endif

void PortRenderSetPartTail(bool enabled)
{
    parts.tail = enabled;
}

// Split command list between whole entities once the per-part draw threshold is reached:
// - skipped while recording far lists
void PortRenderPartPoint()
{
    if (farVerify.recording)
        return;
    int maxParts = stereoOutputActive ? STEREO_PARTS_MAX : PARTS_MAX;
    if (!parts.frame || !frameActive || mainContext.view.offscreenTarget ||
        mainContext.frameStats.draws < parts.nextDraws || parts.count >= maxParts)
        return;
    gxCmdQueue_s *queue = &__C3D_Context.gxQueue;
    if (queue->numEntries + PartsQueueReserve() > queue->maxEntries)
        return;
    // Skin jobs still on core 2: a later entity
    // - half a step late: main thread finishes them
    if (!PortSkinJobsDrawnDone() && mainContext.frameStats.draws < parts.nextDraws + PARTS_STEP_DRAWS / 2)
        return;
    SendPart(mainContext, queue);
}

// Split command list between render passes when buffered commands exceed PARTS_TAIL_MIN_WORDS:
// - waits for skin jobs only at PORT_PART_BEFORE_2D
void PortRenderPartTail(int point)
{
    if (point == PORT_PART_BEFORE_2D)
        PortRenderEnd3D();
    const int maxParts = stereoOutputActive ? STEREO_PARTS_MAX : PARTS_MAX;
    if (!parts.frame || !parts.tailFrame || !frameActive || parts.count >= maxParts)
        return;
    gxCmdQueue_s *queue = &__C3D_Context.gxQueue;
    if (queue->numEntries + PartsQueueReserve() > queue->maxEntries)
        return;
    if (point != PORT_PART_BEFORE_2D && !PortSkinJobsDrawnDone())
        return;
    if (PortGpuWords(mainContext.writer) < PARTS_TAIL_MIN_WORDS)
        return;
    SendPart(mainContext, queue);
    parts.tailSent |= 1u << point;
}

bool PortRenderWorldReady()
{
    if (frameActive && mainContext.view.offscreen)
        mainContext.frameStats.offscreen++;
    return frameActive && mainContext.view.valid;
}

void PortRenderUpdateCameraZShift(RwCamera *camera)
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (!camera || !frameActive || !mainContext.view.valid || vpath.clip)
        return;
#else
    if (!camera || !frameActive || !mainContext.view.valid)
        return;
#endif
    RenderContext &c = mainContext;
    const float nearPlane = camera->nearPlane;
    const float farPlane = camera->farPlane;
    const float range = farPlane - nearPlane;
    float d3dZ2 = 0.0f;
    float d3dW2 = 0.0f;
    float d3dW3 = 0.0f;
    if (camera->projectionType == rwPARALLEL) {
        d3dZ2 = 1.0f / range;
        d3dW3 = 1.0f;
    } else {
        d3dZ2 = farPlane / range;
        d3dW2 = 1.0f;
    }
    const float d3dZ3 = -d3dZ2 * nearPlane;
    float r2z = d3dZ2 - d3dW2;
    float r2w = d3dZ3 - d3dW3;
    ApplyProjectionZShift(camera, nearPlane, farPlane, d3dW2, d3dW3, r2z, r2w);
    C3D_Mtx &projection = c.view.projection[0];
    if (projection.r[2].z == r2z && projection.r[2].w == r2w)
        return;
    projection.r[2].z = r2z;
    projection.r[2].w = r2w;
    c.view.projection[1].r[2].z = r2z;
    c.view.projection[1].r[2].w = r2w;
    UpdateViewProj(c.view);
    c.objectMvpUploaded = false;
#ifdef GTASA_3DS_TEST_HARNESS
    bool isWorldProgram = c.activeProgram == PROGRAM_WORLD || c.activeProgram == PROGRAM_GRASS ||
                          c.activeProgram == PROGRAM_PED || IsSkinProgram(c.activeProgram);
#else
    bool isWorldProgram = c.activeProgram == PROGRAM_WORLD || c.activeProgram == PROGRAM_PED ||
                          IsSkinProgram(c.activeProgram);
#endif
    if (isWorldProgram) {
        if (c.main && farVerify.recording) {
            FarProjectionRecord projRec;
            projRec.projection = c.view.projection[0];
            projRec.fogScale = c.view.fogScale;
            projRec.fogOffset = c.view.fogOffset;
            FarAppend(FAR_RECORD_PROJECTION, projRec);
            if (farVerify.listActive && farVerify.recording) {
                c.projectionProgram = PROGRAM_WORLD;
                farVerify.projectionDirty = true;
            } else {
                SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
                c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_WORLD : PROGRAM_NONE;
                PortCountersUniforms(4);
            }
        } else {
            SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
            c.projectionProgram = (!c.direct.active || !c.direct.lost) ? PROGRAM_WORLD : PROGRAM_NONE;
            if (c.main)
                PortCountersUniforms(4);
        }
    } else if (c.projectionProgram == PROGRAM_WORLD) {
        c.projectionProgram = PROGRAM_NONE;
    }
}

void PortRenderSetObjectPacked(const RwMatrix *ltm, const float posOffset[3], const float posScale[3])
{
    if (!farVerify.recording) {
        SetObjectMatrixRw(mainContext, ltm, posOffset, posScale);
        return;
    }
    float model[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    float translation[3] = {-mainContext.view.origin.x, -mainContext.view.origin.y, -mainContext.view.origin.z};
    if (ltm) {
        const RwV3d *rows[3] = {&ltm->right, &ltm->up, &ltm->at};
        for (int j = 0; j < 3; j++) {
            model[j][0] = rows[j]->x;
            model[j][1] = rows[j]->y;
            model[j][2] = rows[j]->z;
        }
        translation[0] += ltm->pos.x;
        translation[1] += ltm->pos.y;
        translation[2] += ltm->pos.z;
    }
    SubmitFarOrMainObject(model, translation, posOffset, posScale);
}

void PortRenderSetObject(const RwMatrix *ltm)
{
    if (!farVerify.recording) {
        SetObjectMatrixRw(mainContext, ltm, NULL, NULL);
        return;
    }
    static const float offset[3] = {0.0f, 0.0f, 0.0f};
    static const float scale[3] = {1.0f, 1.0f, 1.0f};
    PortRenderSetObjectPacked(ltm, offset, scale);
}

// Upload 6 uniform rows per wheel (3 modelview, 3 normal) for batched wheel rendering
void PortRenderSetWheelSet(const RwMatrix *const *ltms, int count)
{
    if (count < 1 || count > PORT_MAX_WHEEL_SET || !PortRenderWheelSetsReady())
        return;
    FarBreak(FAR_BREAK_PLAIN);
    if (mainContext.main && frameActive)
        ReserveWorldCommands(mainContext);
    C3D_FVec rows[PORT_MAX_WHEEL_SET * 6];
    for (int k = 0; k < count; k++) {
        const RwMatrix *ltm = ltms[k];
        const RwV3d *axes[3] = {&ltm->right, &ltm->up, &ltm->at};
        float model[3][3];
        for (int j = 0; j < 3; j++) {
            model[j][0] = axes[j]->x;
            model[j][1] = axes[j]->y;
            model[j][2] = axes[j]->z;
        }
        float translation[3] = {-mainContext.view.origin.x + ltm->pos.x, -mainContext.view.origin.y + ltm->pos.y,
                                -mainContext.view.origin.z + ltm->pos.z};
        C3D_FVec *slot = rows + k * 6;
        for (int i = 0; i < 3; i++) {
            float m[4];
            for (int j = 0; j < 3; j++)
                m[j] = mainContext.view.rotation[i][0] * model[j][0] + mainContext.view.rotation[i][1] * model[j][1] +
                       mainContext.view.rotation[i][2] * model[j][2];
            m[3] = mainContext.view.rotation[i][0] * translation[0] + mainContext.view.rotation[i][1] * translation[1] +
                   mainContext.view.rotation[i][2] * translation[2];
            slot[i].x = m[0];
            slot[i].y = m[1];
            slot[i].z = m[2];
            slot[i].w = m[3];
            slot[3 + i].x = model[0][i];
            slot[3 + i].y = model[1][i];
            slot[3 + i].z = model[2][i];
            slot[3 + i].w = 0.0f;
        }
    }
    SetFloatUniforms(mainContext, worldUniforms.modelview, rows, 6);
    if (count > 1)
        SetFloatUniforms(mainContext, wheelRowsUniform, rows + 6, (count - 1) * 6);
    mainContext.objectValid = false;
    mainContext.objectLtmPtr = NULL;
    mainContext.objectModelViewValid = false;
    mainContext.objectModelViewUploaded = false;
    mainContext.objectMvpUploaded = false;
    mainContext.objectNormalsValid = true;
    mainContext.objectCameraNormalsValid = false;
    mainContext.worldUniformsCached = true;
    if (IsSkinProgram(mainContext.activeProgram) || skinCachePopulated)
        InvalidateSkinCache();
    if (mainContext.main)
        PortCountersUniforms(count * 6);
}

bool PortRenderWheelSetsReady()
{
    // Batched wheel sets cannot run when local lights require per-wheel normal transforms
    RpWorld *world = (RpWorld *)RWSRCGLOBAL(curWorld);
    if (world && rwLinkListGetFirstLLLink(&world->lightList) != rwLinkListGetTerminator(&world->lightList))
        return false;
    // The apart world shader reads per-draw matrices and has no wheelRows uniform
#ifdef GTASA_3DS_TEST_HARNESS
    return wheelRowsUniform >= 0 && gpuCost.world != WORLD_APART;
#else
    return wheelRowsUniform >= 0;
#endif
}

void PortRenderSetCameraRelative()
{
    static const float model[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    static const float translation[3] = {0.0f, 0.0f, 0.0f};
    static const float offset[3] = {0.0f, 0.0f, 0.0f};
    static const float scale[3] = {1.0f, 1.0f, 1.0f};
    SubmitFarOrMainObject(model, translation, offset, scale);
}

const RwV3d *PortRenderViewOrigin()
{
    return &mainContext.view.origin;
}

unsigned PortRenderViewSerial()
{
    return mainContext.viewSerial;
}

void PortRenderGetViewBasis(PortIm3DViewBasis *out)
{
    if (!out)
        return;
    memcpy(out->rotation, mainContext.view.rotation, sizeof(out->rotation));
    out->viewWindowX = mainContext.view.viewWindowX;
    out->viewWindowY = mainContext.view.viewWindowY;
    out->nearPlane = mainContext.view.nearPlane;
}

// Update GPU colour-channel write mask for moon phases
void PortRenderSetColorWriteMask(RwUInt32 mask)
{
    mainContext.state.colorWriteMask = (RwUInt8)(mask & GPU_WRITE_COLOR);
    mainContext.stateDirty |= STATE_DIRTY_DEPTH;
}

static void ApplyRenderLights(const PortWorldLights *lights, bool localsInCameraSpace)
{
    mainContext.globalLightsOnlyValid = false;
    PortWorldLights resolved;
    const PortWorldLights *effective = lights;
    if (lights) {
        mainContext.frameStats.locals += lights->locals;
        mainContext.frameStats.localsDropped += lights->localsDropped;
        mainContext.frameStats.directionalsDropped += lights->directionalsDropped;
        if (lights->locals > 0 && !localsInCameraSpace) {
            CopyActiveLights(resolved, *lights);
            float origin[3] = {mainContext.view.origin.x, mainContext.view.origin.y, mainContext.view.origin.z};
            for (int i = 0; i < resolved.locals; i++)
                PortLocalLightTransformCamera(mainContext.view.rotation, origin, resolved.local[i],
                                              &resolved.local[i]);
            effective = &resolved;
        }
    }
    if (RENDER_DEBUG && effective)
        CopyActiveLights(debugLights, *effective);
    if (farVerify.recording) {
        bool sameAsRecorded = false;
        if (farVerify.recordedLightsSynced) {
            if (!effective) {
                sameAsRecorded = !mainContext.lightsLit && mainContext.localCount == 0 &&
                                 !mainContext.currentLightsValid;
            } else if (mainContext.lightsLit && mainContext.currentLightsValid) {
                int count = effective->directionals < PORT_MAX_DIRECTIONALS ? effective->directionals
                                                                            : PORT_MAX_DIRECTIONALS;
                sameAsRecorded = SameLights(*effective, mainContext.currentLights, count);
            }
        }
        if (!sameAsRecorded) {
            FarAppendLights(effective);
            if (farVerify.recording)
                farVerify.recordedLightsSynced = true;
        }
        if (farVerify.listActive && farVerify.recording) {
            if (!sameAsRecorded) {
                mainContext.lightsLit = effective != NULL;
                mainContext.lightsDirectional = effective && effective->directionals > 0;
                mainContext.lightsLocal = effective && effective->locals > 0;
                mainContext.localCount = effective ? effective->locals : 0;
                mainContext.currentLightsValid = effective != NULL;
                if (effective) {
                    CopyActiveLights(mainContext.currentLights, *effective);
                    mainContext.currentLightsSerial++;
                }
            }
            return;
        }
    }
    SetWorldLights(mainContext, effective);
}

bool PortRenderGlobalLightsCurrent(uint32_t gen, RwUInt32 flag, bool *outLit)
{
    if (!RENDER_DEBUG && !farVerify.recording && mainContext.globalLightsOnlyValid &&
        mainContext.globalLightsGen == gen && mainContext.globalLightsFlag == flag) {
        if (outLit)
            *outLit = mainContext.globalLightsLit;
        return true;
    }
    return false;
}

void PortRenderSetGlobalLights(const PortWorldLights *lights, uint32_t gen, RwUInt32 flag)
{
    ApplyRenderLights(lights, true);
    if (!RENDER_DEBUG && !farVerify.recording && (!lights || lights->locals == 0)) {
        mainContext.globalLightsGen = gen;
        mainContext.globalLightsFlag = flag;
        mainContext.globalLightsLit = lights != NULL;
        mainContext.globalLightsOnlyValid = true;
    }
}

void PortRenderSetLights(const PortWorldLights *lights)
{
    ApplyRenderLights(lights, false);
}

void PortRenderSetLightsCamera(const PortWorldLights *lights)
{
    ApplyRenderLights(lights, true);
}

void PortRenderSetDayNight(RwReal balance)
{
    if (!memcmp(&balance, &mainContext.dayNightBalance, sizeof(balance)))
        return;
    FarAppend(FAR_RECORD_DAY_NIGHT, balance);
    SetDayNight(mainContext, balance);
}

void PortRenderSetPass(const PortRenderPass *pass)
{
    mainContext.renderPassSet = pass != NULL;
    mainContext.renderPass = pass;
}

void PortRenderEndPasses()
{
    mainContext.renderPassSet = false;
    // Keep pass TEV stages and unit 2 bound until the next draw updates them
}

void PortRenderSetOffscreenTile(RwCamera *camera, int x, int y, int width, int height)
{
    if (!frameActive || !mainContext.view.offscreenTarget || width <= 0 || height <= 0)
        return;
    ExitDirect(mainContext);
    C3D_SetViewport((u32)x, (u32)y, (u32)width, (u32)height);
    RecordHardwareScissorReset(mainContext);
    mainContext.view.offscreenTileActive = true;
    if (width > 2 && height > 2) {
        mainContext.view.offscreenScissorLeft = x + 1;
        mainContext.view.offscreenScissorTop = y + 1;
        mainContext.view.offscreenScissorRight = x + width - 1;
        mainContext.view.offscreenScissorBottom = y + height - 1;
    } else {
        mainContext.view.offscreenScissorLeft = x;
        mainContext.view.offscreenScissorTop = y;
        mainContext.view.offscreenScissorRight = x + width;
        mainContext.view.offscreenScissorBottom = y + height;
    }
    mainContext.native.scissorValid = false;
    mainContext.uniformCache.im2dFastValid = false;
    ApplyScissor(mainContext, false);
    if (camera)
        SetupView(mainContext, camera);
    InvalidateSkinCache();
}

void PortRenderSetOffscreenScissor(int left, int top, int right, int bottom)
{
    if (!frameActive || !mainContext.view.offscreenTarget)
        return;
    ExitDirect(mainContext);
    mainContext.view.offscreenTileActive = true;
    mainContext.view.offscreenScissorLeft = left;
    mainContext.view.offscreenScissorTop = top;
    mainContext.view.offscreenScissorRight = right;
    mainContext.view.offscreenScissorBottom = bottom;
    mainContext.native.scissorValid = false;
    mainContext.uniformCache.im2dFastValid = false;
    ApplyScissor(mainContext, false);
}

void PortRenderClearOffscreenTile()
{
    mainContext.view.offscreenTileActive = false;
    mainContext.native.scissorValid = false;
    mainContext.uniformCache.im2dFastValid = false;
    if (frameActive && mainContext.view.offscreenTarget && mainContext.view.offscreenWidth > 0 &&
        mainContext.view.offscreenHeight > 0) {
        ExitDirect(mainContext);
        C3D_SetViewport(0, 0, (u32)mainContext.view.offscreenWidth, (u32)mainContext.view.offscreenHeight);
        RecordHardwareScissorReset(mainContext);
        ApplyScissor(mainContext, false);
    }
}

bool PortRenderIsOffscreenPass()
{
    return mainContext.view.offscreenTarget != NULL;
}

void PortRenderBeginWaterDualLayer(RwTexture *waterTexture, float secondScale, float shiftSecondU, float shiftSecondV,
                                   uint32_t sparkleColor)
{
    static PortRenderPass waterPass;
    if (!waterTexture || !RwTextureGetRaster(waterTexture)) {
        PortRenderEndPasses();
        return;
    }
    float offU = 0.0f;
    float offV = 0.0f;
    Port3dsWaterSecondLayerUvOffset(mainContext.view.origin.x, mainContext.view.origin.y, secondScale, shiftSecondU,
                                    shiftSecondV, &offU, &offV);
    memset(&waterPass, 0, sizeof(waterPass));
    waterPass.envTexture = waterTexture;
    waterPass.dualTex = true;
    waterPass.envU[0] = secondScale;
    waterPass.envU[3] = offU;
    waterPass.envV[1] = secondScale;
    waterPass.envV[3] = offV;
    waterPass.envW[3] = 1.0f;
    waterPass.waterSparkleColor = sparkleColor;
    PortRenderSetPass(&waterPass);
}

void PortRenderEndWaterDualLayer()
{
    PortRenderEndPasses();
}

// Exit a lost direct pass and replay scissor, projection, and active lights on citro3d.
static void ExitLostDirectWorld(RenderContext &c)
{
    ExitDirect(c);
    ApplyScissor(c, false);
    SetMatrixUniform(c, projectionUniform, &c.view.projection[0], 4);
    c.projectionProgram = PROGRAM_WORLD;
    if (c.main)
        PortCountersUniforms(4);
    if (c.lightsLit && c.currentLightsValid) {
        PortWorldLights lightsCopy;
        CopyActiveLights(lightsCopy, c.currentLights);
        SetWorldLights(c, &lightsCopy);
    }
}

// The shared eye-aware draw helper
// - pipelines prepare transform, lights and material
// - one indexed buffered draw per eye
bool PortRenderDrawMesh(const PortWorldMesh &mesh)
{
    // Capture parts.count before UseProgram in case a break splits
    unsigned partsBefore = parts.count;
    if (bottomLeftBound) {
        ExitDirect(mainContext);
        EnsureTopTargetBound();
    }
    bool timing = mainContext.main && PortCountersTiming();
    unsigned long long stage = timing ? PortCountersNow() : 0;
    u32 commandStart = PortGpuWords(mainContext.writer);
    if (!PortRenderWorldReady() || !mesh.vertices || !mesh.indices || !mesh.numIndices) {
        PortRenderRejectMesh("world draw outside frame");
        return false;
    }
    if (!ReserveWorldCommands(mainContext)) {
        mainContext.frameStats.rejected++;
        return false;
    }
    RwRaster *sampled = mesh.stateTexture ? mainContext.state.texture
                                           : mesh.texture ? RwTextureGetRaster(mesh.texture) : NULL;
    bool isCameraTex = false;
    RasterData *sampledData = GetRootRasterData(sampled, &isCameraTex);
    if (isCameraTex && !CameraCopyLayoutData(sampledData) && !HasOffscreenTargetData(sampledData)) {
        mainContext.frameStats.cameraTextureDraws++;
        return false;
    }
    if ((RENDER_DEBUG == 6 && mesh.drawClass != PORT_DRAW_IM3D) ||
        (RENDER_DEBUG == 7 && mesh.drawClass != PORT_DRAW_BUILDING && mesh.drawClass != PORT_DRAW_BUILDING_DN) ||
        (RENDER_DEBUG == 8 && mesh.drawClass != PORT_DRAW_ATOMIC))
        return true;
#ifdef GTASA_3DS_TEST_HARNESS
    bool grass = mesh.grassBend && grassProgramReady;
#else
    bool grass = false;
#endif
    bool pedFrag = mesh.skinned && !grass && !mainContext.view.offscreenTarget && PortVfxGetFragLighting() &&
                   !PortRenderStereoActive() && pedProgramReady && pedLightReady && mesh.lit && mesh.directionals &&
                   mainContext.lightsLit && mainContext.currentLightsValid && !mainContext.renderPassSet &&
                   !RENDER_DEBUG;
    if (grass || pedFrag || mainContext.activeProgram != PROGRAM_WORLD || !mainContext.direct.active ||
        mainContext.direct.lost || mainContext.pedLightBound || mainContext.view.offscreenTarget || bottomPassActive ||
        !mainContext.native.scissorValid || mainContext.native.scissorMode != SCISSOR_OFF ||
        !mainContext.direct.frame || mainContext.view.eyes != 1) {
#ifdef GTASA_3DS_TEST_HARNESS
        UseProgram(mainContext, grass ? PROGRAM_GRASS : (pedFrag ? PROGRAM_PED : PROGRAM_WORLD));
#else
        UseProgram(mainContext, pedFrag ? PROGRAM_PED : PROGRAM_WORLD);
#endif
        if (!pedFrag)
            UnbindPedLightEnv(mainContext);
        // Direct command writes support mono world draws on topTarget without ped fragment lighting
        if (!pedFrag && !mainContext.direct.lost && !mainContext.view.offscreenTarget && mainContext.direct.frame &&
            mainContext.view.eyes == 1)
            EnterDirect(mainContext);
        else if (!pedFrag && !grass && mainContext.direct.active && mainContext.direct.lost &&
                 mainContext.activeProgram == PROGRAM_WORLD)
            ExitLostDirectWorld(mainContext);
        else
            ExitDirect(mainContext);
    }

    DrawTexture texture;
    texture.data = sampledData;
    if (mesh.stateTexture) {
        texture.filter = mainContext.state.filter;
        texture.addressU = mainContext.state.addressU;
        texture.addressV = mainContext.state.addressV;
    } else {
        texture.filter = mesh.texture ? RwTextureGetFilterMode(mesh.texture) : rwFILTERLINEAR;
        texture.addressU = mesh.texture ? RwTextureGetAddressingU(mesh.texture) : rwTEXTUREADDRESSWRAP;
        texture.addressV = mesh.texture ? RwTextureGetAddressingV(mesh.texture) : rwTEXTUREADDRESSWRAP;
        if (mesh.texture && !(texture.data && texture.data->allocated))
            mainContext.frameStats.whiteDraws++;
    }
    ResolvedDraw resolved;
    ResolveDraw(mainContext, mesh, texture, grass, resolved);
    bool listed = false;
    if (parts.count != partsBefore) {
        commandStart = PortGpuWords(mainContext.writer);
        partsBefore = parts.count;
    }
    if (farVerify.recording) {
        if (mesh.drawClass == PORT_DRAW_IM3D)
            FarBreak(FAR_BREAK_IM);
        else if (!resolved.plain)
            FarBreak(FAR_BREAK_PLAIN);
        else {
            bool stateChanged = !farVerify.lastRecordedStateValid;
            if (!stateChanged) {
                farVerify.lastRecordedState.vertexAlpha = mainContext.state.vertexAlpha;
                stateChanged = memcmp(&mainContext.state, &farVerify.lastRecordedState, sizeof(RenderState)) != 0;
            }
            if (stateChanged) {
                void *stateSlot = FarReserve(FAR_RECORD_STATE, sizeof(RenderState));
                if (stateSlot) {
                    memcpy(stateSlot, &mainContext.state, sizeof(RenderState));
                    memcpy(&farVerify.lastRecordedState, &mainContext.state, sizeof(RenderState));
                    farVerify.lastRecordedStateValid = true;
                }
            }
            FarDrawRecord *recordSlot = (FarDrawRecord *)FarReserve(FAR_RECORD_DRAW, sizeof(FarDrawRecord));
            if (recordSlot) {
                recordSlot->mesh = mesh;
                recordSlot->draw = resolved;
            }
            listed = farVerify.listMode && farVerify.recording;
        }
    }
    // Reset commandStart if FarBreak split the command buffer during recording
    if (parts.count != partsBefore)
        commandStart = PortGpuWords(mainContext.writer);
    if (resolved.plain) {
        if (timing)
            stage = PortCountersStage(PORT_STAGE_LOOKUP, stage);
        bool drawn = listed ? AccountListedDraw(mainContext, mesh, resolved) : WriteDraw(mainContext, mesh, resolved);
        PortVisibilityCull(mainContext.native.cullMode != GPU_CULL_NONE);
        if (timing) {
            stage = PortCountersStage(PORT_STAGE_STATE, stage);
            stage = PortCountersStage(PORT_STAGE_UNIFORMS, stage);
            stage = PortCountersStage(PORT_STAGE_PASS, stage);
        }
        if (!drawn) {
            if (!listed && mainContext.direct.lost) {
                ExitLostDirectWorld(mainContext);
            } else {
                mainContext.frameStats.rejected++;
                return false;
            }
        } else {
            if (timing) {
                PortCountersStage(PORT_STAGE_SUBMIT, stage);
                // Deferred far-list draws write into farBuffer rather than the main command buffer
                if (!listed) {
                    u32 commandEnd = PortGpuWords(mainContext.writer);
                    if (commandEnd >= commandStart)
                        PortCountersDrawCommands(*mainContext.writer.buffer + commandStart, commandEnd - commandStart);
                }
            }
            if (mesh.drawClass == PORT_DRAW_IM3D || mesh.drawClass == PORT_DRAW_SECTOR)
                PortVisibilityModelTriangles(mesh.primitive == GPU_TRIANGLES ? (int)mesh.numIndices / 3
                                                                             : (int)mesh.numIndices - 2);
            mainContext.frameStats.draws++;
            mainContext.frameStats.vertices += mesh.numVertices;
            mainContext.frameStats.indices += mesh.numIndices;
            if (mainContext.main) {
                PortCountersDraw(mainContext.submitted.primitive, mainContext.submitted.indices, mesh.numVertices, false);
                for (int repeat = 1; repeat < mainContext.submitted.repeats; repeat++)
                    PortCountersDraw(mainContext.submitted.primitive, mainContext.submitted.indices, 0, false);
            }
            NoteDraw(mainContext, mesh.primitive, mesh.numIndices, mesh.indices);
            return true;
        }
    }
    bool statsRecorded = resolved.plain;
    // Retry once on citro3d if direct command space runs out mid-draw.
    for (int attempt = 0; attempt < 2; attempt++) {
        // As _rwD3D9RenderStateVertexAlphaEnable
        mainContext.state.vertexAlpha = mesh.vertexAlpha;
        if (timing && !statsRecorded)
            stage = PortCountersStage(PORT_STAGE_LOOKUP, stage);
        ApplyRenderState(mainContext, texture, true, !pedFrag);
        // Override TEV stages and bind PICA200 light environment for per-fragment ped lighting
        if (pedFrag) {
            BindPedLightEnv(mainContext, mesh.color, mesh.surfaceAmbient, mesh.surfaceDiffuse);
            bool opaqueTex = texture.data && texture.data->cameraCopy && !texture.data->alpha;
            ApplyPedCombiner(mainContext, FogStage(mainContext), opaqueTex);
        }
        if (!statsRecorded)
            PortVisibilityCull(mainContext.native.cullMode != GPU_CULL_NONE);
        if (timing && !statsRecorded)
            stage = PortCountersStage(PORT_STAGE_STATE, stage);

        bool offscreenShadow = mainContext.view.offscreenTarget != NULL;
        bool lit = !offscreenShadow && mesh.lit && mainContext.lightsLit;
        bool drawDirectionals = lit && mesh.directionals && mainContext.lightsDirectional;
        bool drawLocals = lit && mesh.directionals && mainContext.lightsLocal;
        bool passMayUseCameraNormal =
            !offscreenShadow && !pedFrag && mainContext.renderPassSet && !mainContext.renderPass->dualTex;
        bool useMvp = CanUseWorldMvp(mainContext, grass, pedFrag, drawLocals, passMayUseCameraNormal, mesh.rows);
        SetBoolUniforms(mainContext, lit, drawDirectionals,
                        !offscreenShadow && mainContext.dayNightBalance >= 0.0f,
                        !offscreenShadow && mainContext.state.fog,
                        drawLocals,
                        !offscreenShadow && mesh.infinityDepth,
                        useMvp);
        SetMaterialColor(mainContext, mesh.color);
        SetUniform(mainContext, worldUniforms.surface, mainContext.uniformCache.surface,
                   mainContext.uniformCache.surfaceValid, mesh.surfaceAmbient, mesh.surfaceDiffuse, 0.0f, 0.0f);
        SetUniform(mainContext, worldUniforms.shading, mainContext.uniformCache.shading,
                   mainContext.uniformCache.shadingValid, mainContext.dayNightBalance, mainContext.view.fogScale,
                   mainContext.view.fogOffset, 0.0f);
        // Grass vertices carry raw float UVs and skip packed 16-bit UV scaling
        if (!grass)
            SetUvTransform(mainContext, mesh);
        EnsureObjectTransform(mainContext, useMvp, drawDirectionals, drawLocals || pedFrag);
        if (timing && !statsRecorded)
            stage = PortCountersStage(PORT_STAGE_UNIFORMS, stage);
        // Configure vehicle environment-map and specular state when not using per-fragment ped shading
        if (offscreenShadow)
            ApplyPlainPass(mainContext, false);
        else if (!pedFrag)
            ApplyPass(mainContext, lit && mesh.directionals, drawLocals && !mesh.rows);
#ifdef GTASA_3DS_TEST_HARNESS
        if (grass)
            SetFloatUniform(mainContext, grassBendUniform, mesh.bend, mesh.bend, 0.0f, 0.0f);
#endif
        if (RENDER_DEBUG) {
            SetBoolUniform(mainContext, worldUniforms.lightOnly, RENDER_DEBUG == 4);
            if (!statsRecorded) {
                DebugClass &record = debugClasses[mesh.drawClass];
                record.draws++;
                record.lit = lit;
                record.directionals = drawDirectionals;
                record.lights = debugLights;
                record.color = mesh.color;
                record.surfaceAmbient = mesh.surfaceAmbient;
                record.surfaceDiffuse = mesh.surfaceDiffuse;
                record.balance = mainContext.dayNightBalance;
                record.fog = mainContext.state.fog;
                record.vertexAlpha = mainContext.state.vertexAlpha;
                record.textureAlpha = texture.data && texture.data->alpha;
                record.textured = texture.data && texture.data->allocated;
                record.sourceBlend = mainContext.state.sourceBlend;
                record.destBlend = mainContext.state.destBlend;
                record.alphaFunction = mainContext.state.alphaFunction;
                record.alphaReference = mainContext.state.alphaReference;
                record.depthTest = mainContext.state.depthTest;
                record.depthWrite = mainContext.state.depthWrite;
                record.cullMode = mainContext.state.cullMode;
                if (debugDrawCount < DEBUG_DRAWS) {
                    DebugDraw &draw = debugDraws[debugDrawCount++];
                    draw.drawClass = mesh.drawClass;
                    draw.vertex = MeshVertexColor(mesh, mesh.indices[0]);
                    draw.material = mesh.color;
                    draw.ambient = lit ? debugLights.ambient.red : -1.0f;
                    draw.surfaceAmbient = mesh.surfaceAmbient;
                    draw.indices = mesh.numIndices;
                    draw.lit = lit;
                    draw.fog = mainContext.state.fog;
                    draw.vertexAlpha = mainContext.state.vertexAlpha;
                    draw.textured = record.textured;
                    draw.textureAlpha = record.textureAlpha;
                    draw.sourceBlend = mainContext.state.sourceBlend;
                    draw.destBlend = mainContext.state.destBlend;
                    draw.depthTest = mainContext.state.depthTest;
                    draw.depthWrite = mainContext.state.depthWrite;
                }
            }
        }

        if (timing && !statsRecorded)
            stage = PortCountersStage(PORT_STAGE_PASS, stage);
        statsRecorded = true;

        // Default submitted stats from the mesh; DrawDirect overrides them when diagnostic copies run
        mainContext.submitted.primitive = mesh.primitive;
        mainContext.submitted.indices = mesh.numIndices;
        mainContext.submitted.repeats = 1;
        if (mainContext.direct.active) {
            if (!DrawDirect(mainContext, mesh)) {
                if (!mainContext.direct.lost) {
                    mainContext.frameStats.rejected++;
                    return false;
                }
                ExitLostDirectWorld(mainContext);
                continue;
            }
        }
        break;
    }
    if (!mainContext.direct.active) {
        // Swap citro3d attribute info and stride whenever switching between float and packed layouts
        int drawLayout = PortWorldLayoutPacked(mesh.vertexLayout) ? mesh.vertexLayout : PORT_WORLD_LAYOUT_FLOAT_5;
        if (mainContext.native.vertexLayout != drawLayout) {
            if (PortWorldLayoutPacked(drawLayout)) {
                *C3D_GetAttrInfo() = directComponentLayouts[drawLayout];
                if (PortWorldLayoutFour(drawLayout))
                    C3D_FixedAttribSet(1, 0.0f, 0.0f, 127.0f, 0.0f);
            } else {
                SetWorldAttributes();
            }
            mainContext.native.vertexLayout = drawLayout;
            mainContext.native.bufferValid = false;
        }
        if (!mainContext.native.bufferValid || mainContext.native.vertexBuffer != mesh.vertices) {
            C3D_BufInfo *buffers = C3D_GetBufInfo();
            BufInfo_Init(buffers);
            u32 layout[2];
            u32 stride = sizeof(PortWorldVertex);
            if (PortWorldLayoutPacked(drawLayout))
                PortWorldLayoutBuffer(drawLayout, &layout[0], &layout[1], &stride, NULL);
            else {
#ifdef GTASA_3DS_TEST_HARNESS
                WorldBufferLayout(sizeof(PortWorldVertex), &layout[0], &layout[1]);
#else
                layout[0] = WORLD_BUFFER_PERMUTATION;
                layout[1] = WORLD_BUFFER_CONFIG;
#endif
            }
            BufInfo_Add(buffers, mesh.vertices, stride, layout[1] >> 28, layout[0]);
            mainContext.native.vertexBuffer = mesh.vertices;
            mainContext.native.bufferValid = true;
            // Mark direct buffer shadow dirty because citro3d will emit its own buffer registers
            mainContext.direct.bufferValid = false;
            if (mainContext.main)
                PortCountersChange(PORT_CHANGE_BUFFER);
        }
    }
    for (int eye = 0; !mainContext.direct.active && eye < mainContext.view.eyes; eye++) {
        if (mainContext.view.eyes > 1) {
            C3D_FrameDrawOn(mainContext.view.target[eye]);
            // Record that C3D_FrameDrawOn cleared the hardware scissor register
            RecordHardwareScissorReset(mainContext);
            ApplyViewSide();
            topBound = false;
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projectionUniform, &mainContext.view.projection[eye]);
        }
        C3D_DrawElements(mesh.primitive, (int)mesh.numIndices, C3D_UNSIGNED_SHORT, mesh.indices);
    }
    if (timing) {
        PortCountersStage(PORT_STAGE_SUBMIT, stage);
        u32 commandEnd = PortGpuWords(mainContext.writer);
        if (commandEnd >= commandStart)
            PortCountersDrawCommands(*mainContext.writer.buffer + commandStart, commandEnd - commandStart);
    }
    // Count primitive triangles for Im3D and sectors; atomics report via geometry visibility
    if (mesh.drawClass == PORT_DRAW_IM3D || mesh.drawClass == PORT_DRAW_SECTOR)
        PortVisibilityModelTriangles(mesh.primitive == GPU_TRIANGLES ? (int)mesh.numIndices / 3
                                                                     : (int)mesh.numIndices - 2);
    mainContext.frameStats.draws++;
    mainContext.frameStats.vertices += mesh.numVertices;
    mainContext.frameStats.indices += mesh.numIndices;
    if (mainContext.main) {
        PortCountersDraw(mainContext.submitted.primitive, mainContext.submitted.indices, mesh.numVertices, false);
        for (int repeat = 1; repeat < mainContext.submitted.repeats; repeat++)
            PortCountersDraw(mainContext.submitted.primitive, mainContext.submitted.indices, 0, false);
    }
    NoteDraw(mainContext, mesh.primitive, mesh.numIndices, mesh.indices);
    return true;
}

static bool DrawWorldBatchFallback(const PortWorldMesh &proto, const PortWorldBatchDraw *draws, int count)
{
    bool any = false;
    PortWorldMesh mesh = proto;
    for (int i = 0; i < count; i++) {
        const PortWorldBatchDraw &item = draws[i];
        mesh.indices = item.indices;
        mesh.indexPhysAddr = item.indexPhysAddr;
        mesh.numVertices = item.numVertices;
        mesh.numIndices = item.numIndices;
        mesh.primitive = item.primitive;
        mesh.texture = item.texture;
        mesh.color = item.color;
        mesh.surfaceAmbient = item.surfaceAmbient;
        mesh.surfaceDiffuse = item.surfaceDiffuse;
        mesh.vertexAlpha = item.vertexAlpha;
        any = PortRenderDrawMesh(mesh) || any;
    }
    return any;
}

// Emit consecutive plain mono direct world draws while hoisting shared setup once per batch.
bool PortRenderDrawWorldBatch(const PortWorldMesh &proto, const PortWorldBatchDraw *draws, int count)
{
    if (count <= 0 || !draws)
        return false;
    if (count == 1)
        return DrawWorldBatchFallback(proto, draws, 1);

    unsigned partsBefore = parts.count;
    if (bottomLeftBound) {
        ExitDirect(mainContext);
        EnsureTopTargetBound();
    }
    RenderContext &c = mainContext;
#ifdef GTASA_3DS_TEST_HARNESS
    const bool protoGrass = proto.grassBend;
#else
    const bool protoGrass = false;
#endif
    if (RENDER_DEBUG || farVerify.recording || !DefaultVertexPath() || !c.direct.frame || c.view.eyes != 1 ||
        c.view.offscreenTarget || bottomPassActive || c.renderPassSet || proto.stateTexture || protoGrass ||
        proto.skinned || proto.infinityDepth || !PortRenderWorldReady() || !proto.vertices) {
        return DrawWorldBatchFallback(proto, draws, count);
    }

    if (c.direct.lost)
        return DrawWorldBatchFallback(proto, draws, count);
    if (c.activeProgram != PROGRAM_WORLD || !c.direct.active || c.pedLightBound || !c.native.scissorValid ||
        c.native.scissorMode != SCISSOR_OFF) {
        UseProgram(c, PROGRAM_WORLD);
        UnbindPedLightEnv(c);
        EnterDirect(c);
    }
    if (!c.direct.active || c.direct.lost)
        return DrawWorldBatchFallback(proto, draws, count);

    const u32 vertexPhys = proto.vertexPhysAddr ? proto.vertexPhysAddr : osConvertVirtToPhys(proto.vertices);
    if (vertexPhys < BUFFER_BASE) {
        c.frameStats.rejected += (unsigned)count;
        return false;
    }

    const u32 roomNeeded = 256u + (u32)count * 128u;
    if (!PortGpuRoom(c.writer, roomNeeded))
        return DrawWorldBatchFallback(proto, draws, count);

    const bool timing = c.main && PortCountersTiming();
    unsigned long long stage = timing ? PortCountersNow() : 0;
    if (parts.count != partsBefore)
        partsBefore = parts.count;
    u32 commandStart = PortGpuWords(c.writer);

    const bool fogStage = c.state.fog && PortDrawPassOn(PORT_PASS_FOG);
    const bool blendPass = PortDrawPassOn(PORT_PASS_BLEND);
    const GPU_CULLMODE cull = CullMode(c.state.cullMode);
    const bool alphaTestEnabled = c.state.alphaFunction != rwALPHATESTFUNCTIONALWAYS;
    const GPU_TESTFUNC alphaFunc = alphaTestEnabled ? TestFunction(c.state.alphaFunction) : GPU_ALWAYS;
    const int alphaRef = (int)c.state.alphaReference;
    const bool lit = proto.lit && c.lightsLit;
    const bool drawDirectionals = lit && proto.directionals && c.lightsDirectional;
    const bool drawLocals = lit && proto.directionals && c.lightsLocal;
    const bool useMvp = CanUseWorldMvp(c, false, false, drawLocals, false, proto.rows);
    int layout = PORT_WORLD_LAYOUT_FLOAT_5;
    bool four = false;
    if (PortWorldLayoutPacked(proto.vertexLayout)) {
        layout = proto.vertexLayout;
        four = PortWorldLayoutFour(layout);
    } else {
#ifdef GTASA_3DS_TEST_HARNESS
        four = vpath.four && !drawDirectionals && !drawLocals && !proto.rows;
#else
        four = !drawDirectionals && !drawLocals && !proto.rows;
#endif
        layout = four ? PORT_WORLD_LAYOUT_FLOAT_4 : PORT_WORLD_LAYOUT_FLOAT_5;
    }
    const u32 perm = kLayoutPerm[layout];
    const u32 cfg = kLayoutCfg[layout];
    const u32 stride = kLayoutStride[layout];

    bool hoisted = false;
    bool curOpaqueTex = false;
    bool curAlphaOnly = false;
    bool curBlend = false;
    bool anyDrawn = false;
    for (int i = 0; i < count; i++) {
        const PortWorldBatchDraw &item = draws[i];
        if (!item.indices || !item.numIndices)
            continue;
        RwRaster *sampled = item.texture ? RwTextureGetRaster(item.texture) : NULL;
        bool isCameraTex = false;
        RasterData *data = GetRootRasterData(sampled, &isCameraTex);
        if (isCameraTex && !CameraCopyLayoutData(data) && !HasOffscreenTargetData(data)) {
            c.frameStats.cameraTextureDraws++;
            continue;
        }
        if (item.texture && !(data && data->allocated))
            c.frameStats.whiteDraws++;
        const u32 indexPhys = item.indexPhysAddr ? item.indexPhysAddr : osConvertVirtToPhys(item.indices);
        if (indexPhys < BUFFER_BASE) {
            c.frameStats.rejected++;
            continue;
        }
        if (c.main && frameActive)
            NoteVramTextureUse(data);
        DrawTexture srcTex;
        srcTex.data = data;
        if (item.texture) {
            srcTex.filter = RwTextureGetFilterMode(item.texture);
            srcTex.addressU = RwTextureGetAddressingU(item.texture);
            srcTex.addressV = RwTextureGetAddressingV(item.texture);
        } else {
            srcTex.filter = rwFILTERLINEAR;
            srcTex.addressU = rwTEXTUREADDRESSWRAP;
            srcTex.addressV = rwTEXTUREADDRESSWRAP;
        }
        ResolvedTexture tex;
        ResolveTexture(srcTex, tex);
        const bool blend = item.vertexAlpha || tex.alpha;
        if (!hoisted) {
            if (!DirectRoom(c, roomNeeded))
                return DrawWorldBatchFallback(proto, draws + i, count - i);
            c.state.vertexAlpha = item.vertexAlpha;
            ApplyStateBesideTexture(c, tex, true, fogStage, cull, blendPass, true);
            curOpaqueTex = tex.opaqueTex;
            curAlphaOnly = tex.alphaOnly;
            curBlend = blend;
            SetBoolUniforms(c, lit, drawDirectionals, c.dayNightBalance >= 0.0f, c.state.fog, drawLocals, false,
                            useMvp);
            SetUniform(c, worldUniforms.shading, c.uniformCache.shading, c.uniformCache.shadingValid,
                       c.dayNightBalance, c.view.fogScale, c.view.fogOffset, 0.0f);
            SetUvTransform(c, proto);
            ApplyPlainPass(c, fogStage);
            EnsureObjectTransform(c, useMvp, drawDirectionals, drawLocals);
            if (!c.direct.componentsValid || layout != c.direct.layout)
                WriteDirectComponents(c, layout);
            if (!c.direct.bufferValid) {
                u32 buffers[36] = {0};
                buffers[0] = vertexPhys - BUFFER_BASE;
                buffers[1] = perm;
                buffers[2] = cfg;
                Emit(c, GPUREG_ATTRIBBUFFERS_LOC, 0xF, BUFFER_BASE >> 3);
                EmitWrites(c, GPUREG_ATTRIBBUFFER0_OFFSET, true, buffers, 36);
                c.direct.bufferValid = true;
                c.direct.vertexBuffer = proto.vertices;
                c.direct.bufferStride = stride;
                if (c.main)
                    PortCountersChange(PORT_CHANGE_BUFFER);
            } else {
                if (c.direct.vertexBuffer != proto.vertices) {
                    PortGpuEmit(c.writer, GPUREG_ATTRIBBUFFER0_OFFSET, 0xF, vertexPhys - BUFFER_BASE);
                    c.direct.vertexBuffer = proto.vertices;
                    if (c.main)
                        PortCountersChange(PORT_CHANGE_BUFFER);
                }
                if (c.direct.bufferStride != stride) {
                    u32 cfgWords[2] = {perm, cfg};
                    PortGpuEmitWrites(c.writer, GPUREG_ATTRIBBUFFER0_CONFIG1, true, cfgWords, 2);
                    c.direct.bufferStride = stride;
                }
            }
            WriteDirectBools(c);
            if (timing)
                stage = PortCountersStage(PORT_STAGE_LOOKUP, stage);
            hoisted = true;
        } else {
            c.state.vertexAlpha = item.vertexAlpha;
            if (tex.opaqueTex != curOpaqueTex || tex.alphaOnly != curAlphaOnly) {
                if (!DirectRoom(c, 128u + (u32)(count - i) * 128u))
                    return DrawWorldBatchFallback(proto, draws + i, count - i) || anyDrawn;
                ApplyCombiner(c, fogStage, true, tex.opaqueTex, tex.alphaOnly);
                if (c.direct.lost)
                    return DrawWorldBatchFallback(proto, draws + i, count - i) || anyDrawn;
                curOpaqueTex = tex.opaqueTex;
                curAlphaOnly = tex.alphaOnly;
            }
            if (blend != curBlend) {
                const bool blended = blend && blendPass;
                if (blended != c.native.blended) {
                    const GPU_BLENDFACTOR srcFactor = blended ? BlendFactor(c.state.sourceBlend) : GPU_ONE;
                    const GPU_BLENDFACTOR dstFactor = blended ? BlendFactor(c.state.destBlend) : GPU_ZERO;
                    if (srcFactor != c.native.sourceBlend || dstFactor != c.native.destBlend) {
                        PortGpuEmit(c.writer, GPUREG_BLEND_FUNC, 0xF,
                                    GPU_BLEND_ADD | (GPU_BLEND_ADD << 8) | (srcFactor << 16) | (dstFactor << 20) |
                                        (srcFactor << 24) | ((u32)dstFactor << 28));
                        c.direct.effects |= EFFECT_BLEND;
                        c.native.sourceBlend = srcFactor;
                        c.native.destBlend = dstFactor;
                        if (c.main)
                            PortCountersChange(PORT_CHANGE_BLEND);
                    }
                    c.native.blended = blended;
                }
                const bool alphaTest = alphaTestEnabled && blend;
                if (alphaTest != c.native.alphaTest) {
                    PortGpuEmit(c.writer, GPUREG_FRAGOP_ALPHA_TEST, 0xF,
                                (alphaTest ? 1u : 0u) | (((u32)alphaFunc & 7u) << 4) | ((u32)alphaRef << 8));
                    c.direct.effects |= EFFECT_ALPHA;
                    c.native.alphaTest = alphaTest;
                    c.native.alphaFunction = alphaFunc;
                    c.native.alphaReference = alphaRef;
                    if (c.main)
                        PortCountersChange(PORT_CHANGE_ALPHA);
                }
                curBlend = blend;
            }
        }

        if (!c.native.textureValid || tex.texture != c.native.texture || tex.param != c.native.textureParam) {
            u32 values[5] = {tex.border, tex.dim, tex.param, tex.lodParam, tex.address >> 3};
            PortGpuEmitWrites(c.writer, GPUREG_TEXUNIT0_BORDER_COLOR, true, values, 5);
            PortGpuEmit(c.writer, GPUREG_TEXUNIT0_TYPE, 0xF, tex.fmt & 0xF);
            c.direct.unitTexture[0] = tex.texture;
            c.direct.changedUnits |= (u8)BIT(0);
            c.direct.cachePending = true;
            c.boundUnits |= (u8)BIT(0);
            c.native.texture = tex.texture;
            c.native.textureParam = tex.param;
            c.native.textureValid = true;
            if (c.main)
                PortCountersChange(PORT_CHANGE_TEXTURE);
        }

#ifdef GTASA_3DS_TEST_HARNESS
        u8 units = gpuCost.unitOff ? (u8)(c.boundUnits & ~BIT(1)) : c.boundUnits;
#else
        u8 units = c.boundUnits;
#endif
        if (c.direct.cachePending || c.direct.units != units) {
            if (c.direct.units != units) {
                PortGpuEmit(c.writer, GPUREG_TEXUNIT_CONFIG, 0x1, units);
                c.direct.units = units;
            }
            PortGpuEmit(c.writer, GPUREG_TEXUNIT_CONFIG, 0x4, BIT(16));
            c.direct.cachePending = false;
        }

        u32 rgba;
        memcpy(&rgba, &item.color, sizeof(rgba));
        if (!c.uniformCache.materialValid || c.uniformCache.materialRgba != rgba) {
            C3D_FVec value;
            value.x = BYTE_TO_FLOAT[item.color.red];
            value.y = BYTE_TO_FLOAT[item.color.green];
            value.z = BYTE_TO_FLOAT[item.color.blue];
            value.w = BYTE_TO_FLOAT[item.color.alpha];
            c.floatUniforms[worldUniforms.materialColor] = value;
            PortGpuEmit(c.writer, GPUREG_VSH_FLOATUNIFORM_CONFIG, 0xF,
                        0x80000000u | (u32)worldUniforms.materialColor);
            PortGpuEmitWrites(c.writer, GPUREG_VSH_FLOATUNIFORM_DATA, false, (const u32 *)&value, 4);
            c.uniformCache.material = value;
            c.uniformCache.materialRgba = rgba;
            c.uniformCache.materialValid = true;
            c.worldUniformsCached = true;
            if (c.main)
                PortCountersUniforms(1);
        }

        C3D_FVec surface;
        surface.x = item.surfaceAmbient;
        surface.y = item.surfaceDiffuse;
        surface.z = 0.0f;
        surface.w = 0.0f;
        if (!c.uniformCache.surfaceValid || memcmp(&surface, &c.uniformCache.surface, sizeof(surface)) != 0) {
            c.floatUniforms[worldUniforms.surface] = surface;
            PortGpuEmit(c.writer, GPUREG_VSH_FLOATUNIFORM_CONFIG, 0xF, 0x80000000u | (u32)worldUniforms.surface);
            PortGpuEmitWrites(c.writer, GPUREG_VSH_FLOATUNIFORM_DATA, false, (const u32 *)&surface, 4);
            c.uniformCache.surface = surface;
            c.uniformCache.surfaceValid = true;
            c.worldUniformsCached = true;
            if (c.main)
                PortCountersUniforms(1);
        }

        const bool triangles = item.primitive == GPU_TRIANGLES;
        PortGpuEmit(c.writer, GPUREG_PRIMITIVE_CONFIG, 0x2, triangles ? GPU_GEOMETRY_PRIM : item.primitive);
        PortGpuEmit(c.writer, GPUREG_RESTART_PRIMITIVE, 0xF, 1);
        PortGpuEmit(c.writer, GPUREG_INDEXBUFFER_CONFIG, 0xF,
                    (indexPhys - BUFFER_BASE) | ((u32)C3D_UNSIGNED_SHORT << 31));
        PortGpuEmit(c.writer, GPUREG_NUMVERTICES, 0xF, item.numIndices);
        PortGpuEmit(c.writer, GPUREG_VERTEX_OFFSET, 0xF, 0);
        if (triangles) {
            PortGpuEmit(c.writer, GPUREG_GEOSTAGE_CONFIG, 0x2, 0x100);
            PortGpuEmit(c.writer, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0x100);
        }
        PortGpuEmit(c.writer, GPUREG_START_DRAW_FUNC0, 0x1, 0);
        PortGpuEmit(c.writer, GPUREG_DRAWELEMENTS, 0xF, 1);
        PortGpuEmit(c.writer, GPUREG_START_DRAW_FUNC0, 0x1, 1);
        if (triangles) {
            PortGpuEmit(c.writer, GPUREG_GEOSTAGE_CONFIG, 0x2, 0);
            PortGpuEmit(c.writer, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0);
        }
        PortGpuEmit(c.writer, GPUREG_VTX_FUNC, 0xF, 1);
        PortGpuEmit(c.writer, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
        PortGpuEmit(c.writer, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);

        c.submitted.primitive = item.primitive;
        c.submitted.indices = item.numIndices;
        c.submitted.repeats = 1;
#ifdef GTASA_3DS_TEST_HARNESS
        c.pathFigures.draws++;
        c.pathFigures.vertices += item.numVertices;
        c.pathFigures.fetched += (unsigned long long)item.numVertices * stride;
        c.pathFigures.footprint += (unsigned long long)item.numVertices * stride;
        c.pathFigures.indices += (unsigned long long)item.numIndices * 2u;
#endif
        c.direct.drawn = true;
        if (c.main) {
            if (four) {
                c.components.fourDraws++;
                c.components.fourVertices += item.numVertices;
            } else {
                c.components.fiveDraws++;
                c.components.fiveVertices += item.numVertices;
            }
            PortCountersDirectDraw();
            PortVisibilityCull(cull != GPU_CULL_NONE);
            PortCountersDraw(item.primitive, item.numIndices, item.numVertices, false);
        }
        if (proto.drawClass == PORT_DRAW_SECTOR)
            PortVisibilityModelTriangles(triangles ? (int)item.numIndices / 3 : (int)item.numIndices - 2);
        c.frameStats.draws++;
        c.frameStats.vertices += item.numVertices;
        c.frameStats.indices += item.numIndices;
        NoteDraw(c, item.primitive, item.numIndices, item.indices);
        anyDrawn = true;
    }

    if (anyDrawn && timing) {
        stage = PortCountersStage(PORT_STAGE_STATE, stage);
        stage = PortCountersStage(PORT_STAGE_UNIFORMS, stage);
        stage = PortCountersStage(PORT_STAGE_PASS, stage);
        PortCountersStage(PORT_STAGE_SUBMIT, stage);
        PortCountersDrawCommands(*c.writer.buffer + commandStart, PortGpuWords(c.writer) - commandStart);
    }
    return anyDrawn;
}

bool PortRenderSkinReady()
{
    return graphicsOpen && skinWorldProgramReady;
}

void PortRenderGetViewRotation(float out[3][3])
{
    memcpy(out, mainContext.view.rotation, sizeof(mainContext.view.rotation));
}

static void ApplySkinLights(const PortWorldLights *lights, bool localsInCameraSpace)
{
    mainContext.globalLightsOnlyValid = false;
    mainContext.lightsLit = lights != NULL;
    mainContext.lightsDirectional = lights && lights->directionals > 0;
    mainContext.lightsLocal = lights && lights->locals > 0;
    mainContext.localCount = lights ? lights->locals : 0;
    mainContext.uniformCache.lightsValid = false;
    if (!lights) {
        mainContext.currentLightsValid = false;
        return;
    }
    mainContext.frameStats.locals += lights->locals;
    mainContext.frameStats.localsDropped += lights->localsDropped;
    mainContext.frameStats.directionalsDropped += lights->directionalsDropped;
    PortWorldLights transformed;
    const PortWorldLights *effective = lights;
    if (lights->locals > 0 && !localsInCameraSpace) {
        CopyActiveLights(transformed, *lights);
        float origin[3] = {mainContext.view.origin.x, mainContext.view.origin.y, mainContext.view.origin.z};
        for (int i = 0; i < transformed.locals; i++)
            PortLocalLightTransformCamera(mainContext.view.rotation, origin, transformed.local[i],
                                          &transformed.local[i]);
        effective = &transformed;
    }
    int count = effective->directionals < PORT_MAX_DIRECTIONALS ? effective->directionals : PORT_MAX_DIRECTIONALS;
    if (!mainContext.currentLightsValid || !SameLights(*effective, mainContext.currentLights, count)) {
        CopyActiveLights(mainContext.currentLights, *effective);
        mainContext.currentLightsValid = true;
        mainContext.currentLightsSerial++;
    }
}

void PortRenderSetSkinLights(const PortWorldLights *lights)
{
    ApplySkinLights(lights, false);
}

void PortRenderSetSkinLightsCamera(const PortWorldLights *lights)
{
    ApplySkinLights(lights, true);
}

static unsigned UploadSkinUniforms(const PortSkinMesh &mesh, bool pedFrag)
{
    // Upload only changed skin uniforms across consecutive submeshes (c5..c93)
    unsigned uniformCount = 0;
    u32 materialRgba;
    memcpy(&materialRgba, &mesh.color, sizeof(materialRgba));
    if (!skinCache.materialValid || skinCache.materialRgba != materialRgba) {
        SetFloatUniform(mainContext, skinUniforms.materialColor, BYTE_TO_FLOAT[mesh.color.red],
                        BYTE_TO_FLOAT[mesh.color.green], BYTE_TO_FLOAT[mesh.color.blue],
                        BYTE_TO_FLOAT[mesh.color.alpha]);
        skinCache.materialRgba = materialRgba;
        skinCache.materialValid = true;
        skinCachePopulated = true;
        uniformCount++;
    }
    if (!skinCache.shadingValid ||
        memcmp(&skinCache.fogScale, &mainContext.view.fogScale, sizeof(float)) != 0 ||
        memcmp(&skinCache.fogOffset, &mainContext.view.fogOffset, sizeof(float)) != 0) {
        SetFloatUniform(mainContext, skinUniforms.shading, 0.0f, mainContext.view.fogScale,
                        mainContext.view.fogOffset, 0.0f);
        skinCache.fogScale = mainContext.view.fogScale;
        skinCache.fogOffset = mainContext.view.fogOffset;
        skinCache.shadingValid = true;
        uniformCount++;
    }
    bool offscreenShadow = mainContext.view.offscreenTarget != NULL;
    bool fogOn = !offscreenShadow && mainContext.state.fog;
    if (!skinCache.fogValid || skinCache.fog != fogOn) {
        SetBoolUniform(mainContext, skinUniforms.fog, fogOn);
        skinCache.fog = fogOn;
        skinCache.fogValid = true;
    }
    if (!pedFrag) {
        bool lit = !offscreenShadow && mesh.lit && mainContext.lightsLit && mainContext.currentLightsValid;
        const PortWorldLights &lights = mainContext.currentLights;
        int dirCount = lit ? (lights.directionals < PORT_SKIN_MAX_DIRECTIONALS ? lights.directionals
                                                                               : PORT_SKIN_MAX_DIRECTIONALS)
                           : 0;
        int locCount = lit ? (lights.locals < PORT_MAX_LOCALS ? lights.locals : PORT_MAX_LOCALS) : 0;
        u8 worldBools = (u8)((lit ? 1 : 0) | ((dirCount > 0) ? 2 : 0) | ((locCount > 0) ? 4 : 0));
        if (!skinCache.worldBoolsValid || skinCache.worldBools != worldBools) {
            SetBoolUniform(mainContext, skinUniforms.lit, lit);
            SetBoolUniform(mainContext, skinUniforms.directionals, dirCount > 0);
            SetBoolUniform(mainContext, skinUniforms.locals, locCount > 0);
            skinCache.worldBools = worldBools;
            skinCache.worldBoolsValid = true;
            uniformCount++;
        }
        if (lit) {
            if (!skinCache.surfaceValid ||
                memcmp(&skinCache.surfaceAmbient, &mesh.surfaceAmbient, sizeof(float)) != 0 ||
                memcmp(&skinCache.surfaceDiffuse, &mesh.surfaceDiffuse, sizeof(float)) != 0) {
                SetFloatUniform(mainContext, skinUniforms.surface, mesh.surfaceAmbient, mesh.surfaceDiffuse, 0.0f,
                                0.0f);
                skinCache.surfaceAmbient = mesh.surfaceAmbient;
                skinCache.surfaceDiffuse = mesh.surfaceDiffuse;
                skinCache.surfaceValid = true;
                uniformCount++;
            }
            if (!skinCache.lightsValid || skinCache.lightsSerial != mainContext.currentLightsSerial ||
                skinCache.viewSerial != mainContext.viewSerial) {
                SetFloatUniform(mainContext, skinUniforms.ambient, lights.ambient.red, lights.ambient.green,
                                lights.ambient.blue, 0.0f);
                uniformCount++;
                if (dirCount > 0) {
                    C3D_FVec directions[PORT_SKIN_MAX_DIRECTIONALS];
                    C3D_FVec colors[PORT_SKIN_MAX_DIRECTIONALS];
                    for (int i = 0; i < dirCount; i++) {
                        const RwV3d &d = lights.direction[i];
                        float lx = mainContext.view.rotation[0][0] * d.x + mainContext.view.rotation[0][1] * d.y +
                                   mainContext.view.rotation[0][2] * d.z;
                        float ly = mainContext.view.rotation[1][0] * d.x + mainContext.view.rotation[1][1] * d.y +
                                   mainContext.view.rotation[1][2] * d.z;
                        float lz = mainContext.view.rotation[2][0] * d.x + mainContext.view.rotation[2][1] * d.y +
                                   mainContext.view.rotation[2][2] * d.z;
                        directions[i] = FVec4_New(lx, ly, lz, 0.0f);
                        colors[i] = FVec4_New(lights.color[i].red, lights.color[i].green, lights.color[i].blue, 0.0f);
                    }
                    SetFloatUniforms(mainContext, skinUniforms.lightDirection, directions, dirCount);
                    SetFloatUniforms(mainContext, skinUniforms.lightColor, colors, dirCount);
                    SetIntUniform(mainContext, skinUniforms.lightLoop, dirCount - 1, 0, 1, 0);
                    uniformCount += (unsigned)(2 * dirCount + 1);
                }
                if (locCount > 0) {
                    C3D_FVec positions[PORT_MAX_LOCALS];
                    C3D_FVec localDirections[PORT_MAX_LOCALS];
                    C3D_FVec localColors[PORT_MAX_LOCALS];
                    for (int i = 0; i < locCount; i++) {
                        positions[i] = FVec4_New(lights.local[i].position[0], lights.local[i].position[1],
                                                 lights.local[i].position[2], lights.local[i].position[3]);
                        localDirections[i] = FVec4_New(lights.local[i].direction[0], lights.local[i].direction[1],
                                                       lights.local[i].direction[2], lights.local[i].direction[3]);
                        localColors[i] = FVec4_New(lights.local[i].color[0], lights.local[i].color[1],
                                                   lights.local[i].color[2], lights.local[i].color[3]);
                    }
                    SetFloatUniforms(mainContext, skinUniforms.localPosition, positions, locCount);
                    SetFloatUniforms(mainContext, skinUniforms.localDirection, localDirections, locCount);
                    SetFloatUniforms(mainContext, skinUniforms.localColor, localColors, locCount);
                    SetIntUniform(mainContext, skinUniforms.localLoop, locCount - 1, 0, 1, 0);
                    uniformCount += (unsigned)(3 * locCount + 1);
                }
                skinCache.lightsSerial = mainContext.currentLightsSerial;
                skinCache.viewSerial = mainContext.viewSerial;
                skinCache.lightsValid = true;
            }
        }
    }
    if (mesh.boneRows && mesh.boneCount > 0) {
        int clamped = mesh.boneCount < PORT_SKIN_MAX_PALETTE_BONES ? mesh.boneCount : PORT_SKIN_MAX_PALETTE_BONES;
        int rows = clamped * 3;
        uint32_t boneGen = mesh.boneGen ? mesh.boneGen : PortSkinBatchBonesGen();
        if (!skinCache.bonePaletteValid || skinCache.boneCount != clamped ||
            skinCache.boneRowsPtr != mesh.boneRows || skinCache.boneGen != boneGen) {
            SetFloatUniforms(mainContext, skinUniforms.boneMatrices, mesh.boneRows, rows);
            skinCache.boneRowsPtr = mesh.boneRows;
            skinCache.boneGen = boneGen;
            skinCache.boneCount = clamped;
            skinCache.bonePaletteValid = true;
            uniformCount += (unsigned)rows;
        }
    }
    return uniformCount;
}

bool PortRenderDrawSkinMesh(const PortSkinMesh &mesh)
{
    if (bottomLeftBound) {
        ExitDirect(mainContext);
        EnsureTopTargetBound();
    }
    bool timing = mainContext.main && PortCountersTiming();
    unsigned long long stage = timing ? PortCountersNow() : 0;
    u32 commandStart = PortGpuWords(mainContext.writer);
    if (!PortRenderWorldReady() || !skinWorldProgramReady || !mesh.vertices || !mesh.indices || !mesh.numIndices) {
        PortRenderRejectMesh("skin draw outside frame");
        return false;
    }
    if (!ReserveSkinCommands(mainContext)) {
        mainContext.frameStats.rejected++;
        return false;
    }
    RwRaster *sampled = mesh.texture ? RwTextureGetRaster(mesh.texture) : NULL;
    bool isCameraTex = false;
    RasterData *sampledData = GetRootRasterData(sampled, &isCameraTex);
    if (isCameraTex && !CameraCopyLayoutData(sampledData) && !HasOffscreenTargetData(sampledData)) {
        mainContext.frameStats.cameraTextureDraws++;
        return false;
    }
    if ((RENDER_DEBUG == 6 && mesh.drawClass != PORT_DRAW_IM3D) ||
        (RENDER_DEBUG == 7 && mesh.drawClass != PORT_DRAW_BUILDING && mesh.drawClass != PORT_DRAW_BUILDING_DN) ||
        (RENDER_DEBUG == 8 && mesh.drawClass != PORT_DRAW_ATOMIC))
        return true;

    bool pedFrag = !mainContext.view.offscreenTarget && PortVfxGetFragLighting() &&
                   !PortRenderStereoActive() && skinPedProgramReady &&
                   pedLightReady && mesh.lit && mainContext.lightsLit && mainContext.currentLightsValid &&
                   !mainContext.renderPassSet && !RENDER_DEBUG;
    const bool wantDirectSkin = !pedFrag && mainContext.direct.frame && !mainContext.direct.lost &&
                                !stereoOutputActive && mainContext.view.eyes == 1 &&
                                !mainContext.view.offscreenTarget && !bottomPassActive && !RENDER_DEBUG &&
                                mainContext.native.scissorValid && mainContext.native.scissorMode == SCISSOR_OFF;
    if (wantDirectSkin) {
        if (mainContext.activeProgram != PROGRAM_SKIN_WORLD || !mainContext.direct.active ||
            mainContext.pedLightBound) {
            UseProgram(mainContext, PROGRAM_SKIN_WORLD);
            UnbindPedLightEnv(mainContext);
            EnterDirectProgram(mainContext, PROGRAM_SKIN_WORLD);
            if (!ReserveSkinCommands(mainContext)) {
                ExitDirect(mainContext);
                mainContext.frameStats.rejected++;
                return false;
            }
        }
    } else {
        UseProgram(mainContext, pedFrag ? PROGRAM_SKIN_PED : PROGRAM_SKIN_WORLD);
        if (!pedFrag)
            UnbindPedLightEnv(mainContext);
        ExitDirect(mainContext);
    }

    DrawTexture texture;
    texture.data = sampledData;
    texture.filter = mesh.texture ? RwTextureGetFilterMode(mesh.texture) : rwFILTERLINEAR;
    texture.addressU = mesh.texture ? RwTextureGetAddressingU(mesh.texture) : rwTEXTUREADDRESSWRAP;
    texture.addressV = mesh.texture ? RwTextureGetAddressingV(mesh.texture) : rwTEXTUREADDRESSWRAP;
    if (mesh.texture && !(texture.data && texture.data->allocated))
        mainContext.frameStats.whiteDraws++;

    mainContext.state.vertexAlpha = mesh.vertexAlpha;
    if (timing)
        stage = PortCountersStage(PORT_STAGE_LOOKUP, stage);
    ApplyRenderState(mainContext, texture, true, !pedFrag);
    if (pedFrag) {
        BindPedLightEnv(mainContext, mesh.color, mesh.surfaceAmbient, mesh.surfaceDiffuse);
        bool opaqueTex = texture.data && texture.data->cameraCopy && !texture.data->alpha;
        ApplyPedCombiner(mainContext, FogStage(mainContext), opaqueTex);
    }
    PortVisibilityCull(mainContext.native.cullMode != GPU_CULL_NONE);
    if (timing)
        stage = PortCountersStage(PORT_STAGE_STATE, stage);

    unsigned uniformCount = UploadSkinUniforms(mesh, pedFrag);
    if (mainContext.main && uniformCount > 0)
        PortCountersUniforms(uniformCount);
    if (timing)
        stage = PortCountersStage(PORT_STAGE_UNIFORMS, stage);
    if (timing)
        stage = PortCountersStage(PORT_STAGE_PASS, stage);

    mainContext.submitted.primitive = GPU_TRIANGLES;
    mainContext.submitted.indices = mesh.numIndices;
    mainContext.submitted.repeats = 1;
    bool directDrawn = false;
    if (mainContext.direct.active) {
        const u32 indexPhys = osConvertVirtToPhys(mesh.indices);
        const bool needVert = !mainContext.direct.bufferValid || mainContext.direct.vertexBuffer != mesh.vertices;
        const u32 vertPhys = needVert ? osConvertVirtToPhys(mesh.vertices) : BUFFER_BASE;
        if (!mainContext.direct.lost && DirectRoom(mainContext, 96) && indexPhys >= BUFFER_BASE &&
            vertPhys >= BUFFER_BASE) {
            if (!mainContext.direct.bufferValid) {
                u32 buffers[36] = {0};
                buffers[0] = vertPhys - BUFFER_BASE;
                buffers[1] = SKIN_BUFFER_PERMUTATION;
                buffers[2] = SKIN_BUFFER_CONFIG;
                Emit(mainContext, GPUREG_ATTRIBBUFFERS_LOC, 0xF, BUFFER_BASE >> 3);
                EmitWrites(mainContext, GPUREG_ATTRIBBUFFER0_OFFSET, true, buffers, 36);
                mainContext.direct.bufferValid = true;
                mainContext.direct.vertexBuffer = mesh.vertices;
                mainContext.direct.bufferStride = sizeof(PortSkinGpuVertex);
                if (mainContext.main)
                    PortCountersChange(PORT_CHANGE_BUFFER);
            } else if (needVert) {
                Emit(mainContext, GPUREG_ATTRIBBUFFER0_OFFSET, 0xF, vertPhys - BUFFER_BASE);
                mainContext.direct.vertexBuffer = mesh.vertices;
                if (mainContext.direct.bufferStride != sizeof(PortSkinGpuVertex)) {
                    u32 layout[2] = {SKIN_BUFFER_PERMUTATION, SKIN_BUFFER_CONFIG};
                    EmitWrites(mainContext, GPUREG_ATTRIBBUFFER0_CONFIG1, true, layout, 2);
                    mainContext.direct.bufferStride = sizeof(PortSkinGpuVertex);
                }
                if (mainContext.main)
                    PortCountersChange(PORT_CHANGE_BUFFER);
            }
            mainContext.native.bufferValid = false;
#ifdef GTASA_3DS_TEST_HARNESS
            u8 units = gpuCost.unitOff ? (u8)(mainContext.boundUnits & ~BIT(1)) : mainContext.boundUnits;
#else
            u8 units = mainContext.boundUnits;
#endif
            if (mainContext.direct.cachePending || mainContext.direct.units != units) {
                if (mainContext.direct.units != units) {
                    Emit(mainContext, GPUREG_TEXUNIT_CONFIG, 0x1, units);
                    mainContext.direct.units = units;
                }
                Emit(mainContext, GPUREG_TEXUNIT_CONFIG, 0x4, BIT(16));
                mainContext.direct.cachePending = false;
            }
            WriteDirectBools(mainContext);
            Emit(mainContext, GPUREG_PRIMITIVE_CONFIG, 0x2, GPU_GEOMETRY_PRIM);
            Emit(mainContext, GPUREG_RESTART_PRIMITIVE, 0xF, 1);
            Emit(mainContext, GPUREG_INDEXBUFFER_CONFIG, 0xF,
                 (indexPhys - BUFFER_BASE) | ((u32)C3D_UNSIGNED_SHORT << 31));
            Emit(mainContext, GPUREG_NUMVERTICES, 0xF, mesh.numIndices);
            Emit(mainContext, GPUREG_VERTEX_OFFSET, 0xF, 0);
            Emit(mainContext, GPUREG_GEOSTAGE_CONFIG, 0x2, 0x100);
            Emit(mainContext, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0x100);
            Emit(mainContext, GPUREG_START_DRAW_FUNC0, 0x1, 0);
            Emit(mainContext, GPUREG_DRAWELEMENTS, 0xF, 1);
            Emit(mainContext, GPUREG_START_DRAW_FUNC0, 0x1, 1);
            Emit(mainContext, GPUREG_GEOSTAGE_CONFIG, 0x2, 0);
            Emit(mainContext, GPUREG_GEOSTAGE_CONFIG2, 0x2, 0);
            Emit(mainContext, GPUREG_VTX_FUNC, 0xF, 1);
            Emit(mainContext, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
            Emit(mainContext, GPUREG_PRIMITIVE_CONFIG, 0x8, 0);
            mainContext.direct.drawn = true;
            if (mainContext.main)
                PortCountersDirectDraw();
            directDrawn = true;
        } else {
            const bool wasLost = mainContext.direct.lost;
            ExitDirect(mainContext);
            if (wasLost) {
                // Re-apply render state and skin uniforms through citro3d after dropped direct writes.
                ApplyRenderState(mainContext, texture, true, !pedFrag);
                UploadSkinUniforms(mesh, pedFrag);
            }
        }
    }
    if (!directDrawn) {
        if (mainContext.native.vertexLayout != VERTEX_LAYOUT_SKIN) {
            SetSkinAttributes();
            mainContext.native.vertexLayout = VERTEX_LAYOUT_SKIN;
            mainContext.native.bufferValid = false;
        }
        if (!mainContext.native.bufferValid || mainContext.native.vertexBuffer != mesh.vertices) {
            C3D_BufInfo *buffers = C3D_GetBufInfo();
            BufInfo_Init(buffers);
            BufInfo_Add(buffers, mesh.vertices, sizeof(PortSkinGpuVertex), 5, 0x43210);
            mainContext.native.vertexBuffer = mesh.vertices;
            mainContext.native.bufferValid = true;
            mainContext.direct.bufferValid = false;
            if (mainContext.main)
                PortCountersChange(PORT_CHANGE_BUFFER);
        }
        for (int eye = 0; eye < mainContext.view.eyes; eye++) {
            if (mainContext.view.eyes > 1) {
                C3D_FrameDrawOn(mainContext.view.target[eye]);
                RecordHardwareScissorReset(mainContext);
                ApplyViewSide();
                topBound = false;
                C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projectionUniform, &mainContext.view.projection[eye]);
            }
            C3D_DrawElements(GPU_TRIANGLES, (int)mesh.numIndices, C3D_UNSIGNED_SHORT, mesh.indices);
        }
    }

    // Invalidate cached world uniforms without resetting the active skin shader cache
    if (mainContext.worldUniformsCached)
        InvalidateWorldUniformCache(mainContext);
    mainContext.globalLightsOnlyValid = false;
    mainContext.objectValid = false;
    mainContext.objectLtmPtr = NULL;
    mainContext.objectModelViewValid = false;
    mainContext.passUniforms = true;

    if (timing) {
        PortCountersStage(PORT_STAGE_SUBMIT, stage);
        u32 commandEnd = PortGpuWords(mainContext.writer);
        if (commandEnd >= commandStart)
            PortCountersDrawCommands(*mainContext.writer.buffer + commandStart, commandEnd - commandStart);
    }
    mainContext.frameStats.draws++;
    mainContext.frameStats.vertices += mesh.numVertices;
    mainContext.frameStats.indices += mesh.numIndices;
    if (mainContext.main)
        PortCountersDraw(GPU_TRIANGLES, mesh.numIndices, mesh.numVertices, false);
    NoteDraw(mainContext, GPU_TRIANGLES, mesh.numIndices, mesh.indices);
    return true;
}

void PortRenderRejectMesh(const char *reason)
{
    if (!mainContext.frameStats.rejected && !mainContext.sceneTotals.rejected)
        PortDiagFailure(reason, NULL, 0);
    mainContext.frameStats.rejected++;
}

void *PortRenderTransientAlloc(size_t bytes, size_t keep)
{
    // 16-byte steps keep attributes aligned
    size_t aligned = (bytes + 15) & ~(size_t)15;
    size_t room = transientBytes - transientUsed;
    if (!transientBuffer || !frameActive || keep > room || aligned > room - keep)
        return NULL;
    void *memory = transientBuffer + transientUsed;
    transientUsed += aligned;
    if (transientUsed > transientPeak)
        transientPeak = transientUsed;
    return memory;
}

void PortRenderGeometryAlloc(size_t bytes)
{
    geometryBytes += bytes;
    if (geometryBytes > geometryPeak)
        geometryPeak = geometryBytes;
    if (bytes > largestMesh)
        largestMesh = bytes;
    frameMeshBytes += bytes;
    if (frameMeshBytes > frameMeshPeak)
        frameMeshPeak = frameMeshBytes;
}

void PortRenderGeometryFree(size_t bytes)
{
    geometryBytes -= bytes;
}
