// Built with -fshort-enums, as libctru is
#include "ctru_abi_3ds.h"

#include <stdlib.h>

typedef struct {
    gxCmdQueue_s gxQueue;
} PortC3dContextGxHead;

extern PortC3dContextGxHead __C3D_Context;

// Compile-time check failing if the required -fshort-enums ABI flag is lost.
PORT_ABI_CHECK(lib_enum_view, __ARM_SIZEOF_MINIMAL_ENUM == 1);

DVLE_s *PortShaderEntry(DVLB_s *dvlb, unsigned index)
{
    if (!dvlb || index >= dvlb->numDVLE)
        return NULL;
    return &dvlb->DVLE[index];
}

// Read vertex shader DVLE register fields under libctru's short-enum ABI.
bool PortCtruGetDirectShaderDesc(const shaderProgram_s *prog, PortDirectShaderDesc *out)
{
    if (!prog || !out || !prog->vertexShader || !prog->vertexShader->dvle)
        return false;
    const DVLE_s *dvle = prog->vertexShader->dvle;
    if (dvle->outmapData[0] == 0u)
        return false;
    out->mainOffset = dvle->mainOffset & 0xFFFFu;
    out->outmapMask = dvle->outmapMask;
    for (int i = 0; i < 8; i++)
        out->outmapData[i] = dvle->outmapData[i];
    out->outmapMode = dvle->outmapMode;
    out->outmapClock = dvle->outmapClock;
    return true;
}

// Create an RGBA8 right-eye render target sharing the primary target's depth buffer.
C3D_RenderTarget *PortRenderTargetCreateSharedDepth(C3D_RenderTarget *primary)
{
    if (!primary || !primary->frameBuf.depthBuf)
        return NULL;
    C3D_RenderTarget *target =
        C3D_RenderTargetCreate(primary->frameBuf.width, primary->frameBuf.height,
                               primary->frameBuf.colorFmt, -1);
    if (!target)
        return NULL;
    C3D_FrameBufDepth(&target->frameBuf, primary->frameBuf.depthBuf, primary->frameBuf.depthFmt);
    target->ownsDepth = false;
    return target;
}

// Create an offscreen render target backed by a VRAM texture with optional depth.
C3D_RenderTarget *PortRenderTargetCreateFromTex(C3D_Tex *tex, int depth16)
{
    if (!tex || !tex->data)
        return NULL;
    if (depth16)
        return C3D_RenderTargetCreateFromTex(tex, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH16);
    return C3D_RenderTargetCreateFromTex(tex, GPU_TEXFACE_2D, 0, -1);
}

// Grow citro3d's GX command queue capacity while idle so stereo replay never stalls.
bool PortC3dGrowGxQueue(unsigned int newMaxEntries)
{
    gxCmdQueue_s *queue = &__C3D_Context.gxQueue;
    if (newMaxEntries == 0 || newMaxEntries > 0xffffu)
        return false;
    if (newMaxEntries <= queue->maxEntries)
        return true;
    if (queue->numEntries != 0 || !queue->entries)
        return false;
    gxCmdEntry_s *grown = (gxCmdEntry_s *)realloc(queue->entries, (size_t)newMaxEntries * sizeof(gxCmdEntry_s));
    if (!grown)
        return false;
    queue->entries = grown;
    queue->maxEntries = (u16)newMaxEntries;
    return true;
}

// Configure New 3DS CPU clock and L2 cache across libctru's short-enum ABI.
void PortCtruConfigureCpuClock(int oldMode, int *outNew3dsKnown, int *outIsNew3ds, int32_t *outPtmInitResult,
                               int32_t *outPtmConfigResult)
{
    bool isNew3ds = false;
    Result new3dsRes = APT_CheckNew3DS(&isNew3ds);
    const int new3dsKnown = R_SUCCEEDED(new3dsRes) ? 1 : 0;
    const bool enableSpeedup = !oldMode && (!new3dsKnown || isNew3ds);

    if (outNew3dsKnown)
        *outNew3dsKnown = new3dsKnown;
    if (outIsNew3ds)
        *outIsNew3ds = (new3dsKnown && isNew3ds) ? 1 : 0;

    // Keep libctru's saved speedup flag in sync across HOME Menu and sleep resumes.
    osSetSpeedupEnable(enableSpeedup);

    // Physical Old 3DS hardware runs at fixed 268 MHz without New 3DS PTM speedup.
    if (new3dsKnown && !isNew3ds) {
        if (outPtmInitResult)
            *outPtmInitResult = 0;
        if (outPtmConfigResult)
            *outPtmConfigResult = 0;
        return;
    }

    Result initRes = ptmSysmInit();
    Result cfgRes = initRes;
    if (R_SUCCEEDED(initRes)) {
        // Bit 0 enables 804 MHz ARM11 clock; bit 1 enables the L2 cache.
        cfgRes = PTMSYSM_ConfigureNew3DSCPU(enableSpeedup ? 3u : 0u);
        ptmSysmExit();
    }
    if (outPtmInitResult)
        *outPtmInitResult = (int32_t)initRes;
    if (outPtmConfigResult)
        *outPtmConfigResult = (int32_t)cfgRes;
}

static const uint32_t CPU_PROBE_CYCLES_PER_ITER = 32u;
static const uint32_t CPU_PROBE_WARMUP_ITERS = 16u;
static const int CPU_PROBE_SAMPLES = 3;

static __attribute__((noinline)) uint32_t RunArm11CycleLoop(uint32_t iterations)
{
    if (iterations == 0u)
        return 0u;
    uint32_t acc = 1u;
    uint32_t count = iterations;
    __asm__ volatile(
        "1:\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "add %0, %0, #1\n\t"
        "subs %1, %1, #1\n\t"
        "bne 1b\n\t"
        : "+r"(acc), "+r"(count)
        :
        : "cc", "memory");
    return acc;
}

// Measure minimum elapsed 268.11 MHz system ticks across three deterministic ALU loops.
uint64_t PortCtruProbeCpuTicks(uint32_t iterations, uint32_t *outCycles)
{
    if (outCycles)
        *outCycles = iterations * CPU_PROBE_CYCLES_PER_ITER;
    if (iterations == 0u)
        return 0u;

    // Warm the instruction cache and branch predictor before sampling.
    volatile uint32_t sink = RunArm11CycleLoop(CPU_PROBE_WARMUP_ITERS);
    (void)sink;

    // Measure back-to-back svcGetSystemTick overhead to remove kernel entry bias.
    uint64_t overhead = ~(uint64_t)0;
    for (int i = 0; i < CPU_PROBE_SAMPLES; i++) {
        u64 t0 = svcGetSystemTick();
        u64 t1 = svcGetSystemTick();
        uint64_t diff = t1 >= t0 ? (uint64_t)(t1 - t0) : 0u;
        if (diff < overhead)
            overhead = diff;
    }

    uint64_t bestTicks = ~(uint64_t)0;
    for (int i = 0; i < CPU_PROBE_SAMPLES; i++) {
        u64 t0 = svcGetSystemTick();
        uint32_t out = RunArm11CycleLoop(iterations);
        u64 t1 = svcGetSystemTick();
        sink = out;
        if (t1 > t0) {
            uint64_t diff = (uint64_t)(t1 - t0);
            if (diff < bestTicks)
                bestTicks = diff;
        }
    }

    if (bestTicks == ~(uint64_t)0)
        return 0u;
    if (overhead < bestTicks && overhead < bestTicks / 4u)
        bestTicks -= overhead;
    return bestTicks;
}
