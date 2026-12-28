#ifndef GTASA_3DS_RENDER_HARDENING_H
#define GTASA_3DS_RENDER_HARDENING_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// Minimum command-buffer words required before target, program, or pass setup writes.
const uint32_t PORT_CMD_PART_MIN_ROOM_WORDS = 4096u;
// Extra command words reserved on 2D draws to cover state and program switches.
const uint32_t PORT_CMD_IM2D_OVERHEAD_WORDS = 1024u;

// GPU queue wait step duration (1 s) and consecutive timeout limit (5 s) for stall detection.
const int64_t PORT_GPU_WAIT_STEP_NS = 1000000000LL;
const int PORT_GPU_WAIT_MAX_STEPS = 5;

// Overflow-safe check that offset + needed + reserve fits within command buffer size.
inline bool PortCmdBufferHasRoom(uint32_t offset, uint32_t size, uint32_t needed, uint32_t reserve)
{
    if (offset > size)
        return false;
    uint32_t avail = size - offset;
    if (reserve > avail)
        return false;
    return needed <= avail - reserve;
}

struct PortTopClearPlan {
    bool clearColor;
    bool clearDepth;
    uint32_t color;
};

// Resolve top-screen clear flags and colour, preserving frame-begin clears after offscreen passes.
inline PortTopClearPlan PortResolveTopClear(bool topNeedsBeginClear, bool modeImage, bool modeDepthOrStencil,
                                            uint32_t callerColor, uint32_t beginClearColor)
{
    PortTopClearPlan plan;
    if (!modeImage) {
        plan.clearColor = false;
        plan.clearDepth = true;
    } else if (!modeDepthOrStencil) {
        plan.clearColor = true;
        plan.clearDepth = false;
    } else {
        plan.clearColor = true;
        plan.clearDepth = true;
    }
    plan.color = callerColor;
    if (topNeedsBeginClear) {
        plan.clearColor = true;
        plan.clearDepth = true;
        if (!modeImage)
            plan.color = beginClearColor;
    }
    return plan;
}

// Return true only when stereo output has a valid primary and right-eye target.
inline bool PortStereoOutputReady(bool sliderActive, bool normalTop2dMode, bool hasTopTarget, bool hasRightTarget)
{
    return sliderActive && normalTop2dMode && hasTopTarget && hasRightTarget;
}

enum PortGpuWaitOutcome {
    PORT_GPU_WAIT_DONE = 0,
    PORT_GPU_WAIT_ABORTED = 1,
    PORT_GPU_WAIT_STALLED = 2
};

// Wait for GPU queue completion in bounded steps so a hardware stall never hangs indefinitely.
inline PortGpuWaitOutcome PortWaitGpuQueueBounded(bool (*waitStep)(int64_t timeoutNs, void *user),
                                                  bool (*canContinue)(void *user), void *user,
                                                  int maxSteps = PORT_GPU_WAIT_MAX_STEPS,
                                                  int64_t stepNs = PORT_GPU_WAIT_STEP_NS)
{
    if (!waitStep || maxSteps <= 0)
        return PORT_GPU_WAIT_ABORTED;
    for (int step = 0; step < maxSteps; step++) {
        if (canContinue && !canContinue(user))
            return PORT_GPU_WAIT_ABORTED;
        if (waitStep(stepNs, user))
            return PORT_GPU_WAIT_DONE;
    }
    if (canContinue && !canContinue(user))
        return PORT_GPU_WAIT_ABORTED;
    return PORT_GPU_WAIT_STALLED;
}

// Fixed-capacity fast queue with dynamic overflow list so no retired render target leaks.
struct PortRtDeleteEntry {
    void *target;
    void *colorVram;
    size_t rtBytes;
};

struct PortRtDeleteOverflowNode {
    PortRtDeleteEntry entry;
    PortRtDeleteOverflowNode *next;
};

struct PortRtDeleteQueue {
    static const int INLINE_CAPACITY = 32;
    PortRtDeleteEntry inlineEntries[INLINE_CAPACITY];
    int inlineCount;
    PortRtDeleteOverflowNode *overflowHead;
    PortRtDeleteOverflowNode *overflowTail;
    int overflowCount;

    void Init()
    {
        inlineCount = 0;
        overflowHead = NULL;
        overflowTail = NULL;
        overflowCount = 0;
    }

    int Count() const { return inlineCount + overflowCount; }

    bool Push(void *target, void *colorVram, size_t rtBytes)
    {
        if (!target && !colorVram)
            return true;
        if (inlineCount < INLINE_CAPACITY) {
            PortRtDeleteEntry &entry = inlineEntries[inlineCount++];
            entry.target = target;
            entry.colorVram = colorVram;
            entry.rtBytes = rtBytes;
            return true;
        }
        PortRtDeleteOverflowNode *node = (PortRtDeleteOverflowNode *)malloc(sizeof(PortRtDeleteOverflowNode));
        if (!node)
            return false;
        node->entry.target = target;
        node->entry.colorVram = colorVram;
        node->entry.rtBytes = rtBytes;
        node->next = NULL;
        if (overflowTail)
            overflowTail->next = node;
        else
            overflowHead = node;
        overflowTail = node;
        overflowCount++;
        return true;
    }

    void Drain(void (*freeFn)(void *target, void *colorVram, size_t rtBytes, void *user), void *user)
    {
        for (int i = 0; i < inlineCount; i++) {
            if (freeFn)
                freeFn(inlineEntries[i].target, inlineEntries[i].colorVram, inlineEntries[i].rtBytes, user);
        }
        inlineCount = 0;
        PortRtDeleteOverflowNode *node = overflowHead;
        overflowHead = NULL;
        overflowTail = NULL;
        overflowCount = 0;
        while (node) {
            PortRtDeleteOverflowNode *next = node->next;
            if (freeFn)
                freeFn(node->entry.target, node->entry.colorVram, node->entry.rtBytes, user);
            free(node);
            node = next;
        }
    }
};

// Track citro3d's active-frame invariant when GPU access drops before RasterShow completes.
struct PortFrameNoGpuState {
    bool frameActive;
    bool c3dInFrame;
    bool deferredNoGpu;

    void Reset()
    {
        frameActive = false;
        c3dInFrame = false;
        deferredNoGpu = false;
    }

    bool Begin(bool hasGpu)
    {
        if (!hasGpu)
            return false;
        if (frameActive && deferredNoGpu)
            FinishDeferred(hasGpu);
        if (frameActive)
            return true;
        if (c3dInFrame)
            return false;
        c3dInFrame = true;
        frameActive = true;
        deferredNoGpu = false;
        return true;
    }

    // Drop queued commands without ending citro3d's frame when GPU rights vanished mid-frame.
    bool Show(bool hasGpu)
    {
        if (!frameActive)
            return true;
        if (!hasGpu) {
            deferredNoGpu = true;
            return false;
        }
        c3dInFrame = false;
        frameActive = false;
        deferredNoGpu = false;
        return true;
    }

    bool FinishDeferred(bool hasGpu)
    {
        if (!frameActive || !deferredNoGpu || !hasGpu)
            return false;
        c3dInFrame = false;
        frameActive = false;
        deferredNoGpu = false;
        return true;
    }
};

// Convert RenderWare 32-bit RGBA, 24-bit RGB, or palettised image pixels into BGRA lock buffers.
inline bool PortConvertRwImageToBgra(const uint8_t *srcPixels, int width, int height, int stride, int depth,
                                     const uint8_t *paletteRgba, uint8_t *dstBgra)
{
    if (!srcPixels || !dstBgra || width <= 0 || height <= 0 || stride < 0)
        return false;
    if (depth != 32 && depth != 24 && !((depth == 8 || depth == 4) && paletteRgba))
        return false;
    for (int y = 0; y < height; y++) {
        const uint8_t *source = srcPixels + (size_t)y * (size_t)stride;
        for (int x = 0; x < width; x++) {
            uint8_t *dest = dstBgra + ((size_t)y * (size_t)width + (size_t)x) * 4u;
            if (depth == 32) {
                const uint8_t *pixel = source + (size_t)x * 4u;
                dest[0] = pixel[2];
                dest[1] = pixel[1];
                dest[2] = pixel[0];
                dest[3] = pixel[3];
            } else if (depth == 24) {
                const uint8_t *pixel = source + (size_t)x * 3u;
                dest[0] = pixel[2];
                dest[1] = pixel[1];
                dest[2] = pixel[0];
                dest[3] = 255u;
            } else {
                uint8_t index = depth == 8 ? source[x] : (uint8_t)((source[x / 2] >> ((x & 1) * 4)) & 15u);
                const uint8_t *color = paletteRgba + (size_t)index * 4u;
                dest[0] = color[2];
                dest[1] = color[1];
                dest[2] = color[0];
                dest[3] = color[3];
            }
        }
    }
    return true;
}

// Validate whether a GPU texture raster can be locked for CPU readback and writeback.
enum PortLockFormatKind {
    PORT_LOCK_FMT_RGBA_OR_RGB16 = 0,
    PORT_LOCK_FMT_ETC = 1,
    PORT_LOCK_FMT_UNSUPPORTED = 2
};

inline bool PortRasterLockPrepare(bool allocated, PortLockFormatKind formatKind, bool inVram, bool vramGameTex,
                                  bool cameraCopy, bool (*demoteFn)(void *user), void *user, bool *demotedOut,
                                  bool *etcRejectedOut)
{
    if (demotedOut)
        *demotedOut = false;
    if (etcRejectedOut)
        *etcRejectedOut = false;
    if (!allocated)
        return true;
    if (formatKind == PORT_LOCK_FMT_ETC) {
        if (etcRejectedOut)
            *etcRejectedOut = true;
        return false;
    }
    if (formatKind != PORT_LOCK_FMT_RGBA_OR_RGB16)
        return false;
    if (cameraCopy)
        return false;
    if (inVram) {
        if (!vramGameTex || !demoteFn || !demoteFn(user))
            return false;
        if (demotedOut)
            *demotedOut = true;
    }
    return true;
}

// Clear a stored raster pointer if it or any ancestor matches the destroyed raster.
template <typename RasterT>
inline bool PortForgetRasterSlot(RasterT **slot, const RasterT *destroyed)
{
    if (!slot || !*slot || !destroyed)
        return false;
    RasterT *cur = *slot;
    while (cur) {
        if (cur == destroyed) {
            *slot = NULL;
            return true;
        }
        if (!cur->parent || cur->parent == cur)
            break;
        cur = cur->parent;
    }
    return false;
}

#endif
