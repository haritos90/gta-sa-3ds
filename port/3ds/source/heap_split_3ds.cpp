#include "heap_split_3ds.h"

namespace {

const unsigned int PAGE_MASK = 0xFFF;
const unsigned int COMPACT_TEXTURE_FLOOR = GTASA_3DS_REDUCED_LINEAR_TARGET - GTASA_3DS_COMPACT_LINEAR_RESERVE;
const unsigned int FULL_STREAMING_FLOOR =
    GTASA_3DS_FULL_HEAP_MIN - GTASA_3DS_MAIN_STACK_SIZE - GTASA_3DS_HEAP_RESERVE;

// What remains after the reserve, capped
unsigned int Pool(unsigned int size, unsigned int reserve, unsigned int cap)
{
    if (size <= reserve)
        return 0;
    return size - reserve < cap ? size - reserve : cap;
}

}  // namespace

unsigned int PortHeapLinearReserve(unsigned int linear)
{
    // Ramp smoothly from compact (12 MiB) to full (18 MiB) without shrinking texture room.
    if (linear <= GTASA_3DS_REDUCED_LINEAR_TARGET)
        return GTASA_3DS_COMPACT_LINEAR_RESERVE;
    if (linear >= GTASA_3DS_LINEAR_RESERVE + COMPACT_TEXTURE_FLOOR)
        return GTASA_3DS_LINEAR_RESERVE;
    return linear - COMPACT_TEXTURE_FLOOR;
}

unsigned int PortHeapHeapReserve(unsigned int heap)
{
    // Ramp smoothly from compact (25 MiB) to full (28 MiB) without shrinking streaming room.
    const unsigned int compactRampStart =
        GTASA_3DS_MAIN_STACK_SIZE + GTASA_3DS_COMPACT_HEAP_RESERVE + FULL_STREAMING_FLOOR;
    if (heap <= compactRampStart)
        return GTASA_3DS_COMPACT_HEAP_RESERVE;
    if (heap >= GTASA_3DS_FULL_HEAP_MIN)
        return GTASA_3DS_HEAP_RESERVE;
    return heap - GTASA_3DS_MAIN_STACK_SIZE - FULL_STREAMING_FLOOR;
}

PortHeapSplit PortHeapSplitForGrant(unsigned int granted)
{
    PortHeapSplit split;
    granted &= ~PAGE_MASK;
    split.granted = granted;
    split.required = GTASA_3DS_HEAP_MIN + GTASA_3DS_LINEAR_MIN;
    split.heap = 0;
    split.linear = 0;
    split.mode = PORT_HEAP_TOO_SMALL;

    if (granted >= GTASA_3DS_FULL_HEAP_MIN + GTASA_3DS_LINEAR_HEAP_SIZE) {
        // full: fixed linear, heap takes the rest
        split.mode = PORT_HEAP_FULL;
        split.linear = GTASA_3DS_LINEAR_HEAP_SIZE;
        split.heap = granted - split.linear;
    } else if (granted >= GTASA_3DS_FULL_HEAP_MIN + GTASA_3DS_REDUCED_LINEAR_TARGET) {
        // upper reduced: full heap minimum, linear takes the rest
        split.mode = PORT_HEAP_REDUCED;
        split.heap = GTASA_3DS_FULL_HEAP_MIN;
        split.linear = granted - split.heap;
    } else if (granted >= GTASA_3DS_HEAP_MIN + GTASA_3DS_REDUCED_LINEAR_TARGET) {
        // mid reduced: hold reduced linear target, heap takes the rest
        split.mode = PORT_HEAP_REDUCED;
        split.linear = GTASA_3DS_REDUCED_LINEAR_TARGET;
        split.heap = granted - split.linear;
    } else if (granted >= split.required) {
        // compact reduced: minimum heap, linear takes the rest
        split.mode = PORT_HEAP_REDUCED;
        split.heap = GTASA_3DS_HEAP_MIN;
        split.linear = granted - split.heap;
    } else if (granted >= GTASA_3DS_SCREEN_HEAP + GTASA_3DS_SCREEN_LINEAR) {
        split.mode = PORT_HEAP_INSUFFICIENT;
        split.heap = GTASA_3DS_SCREEN_HEAP;
        split.linear = GTASA_3DS_SCREEN_LINEAR;
    }
    PortHeapSplitSetCaps(&split, GTASA_3DS_TEXTURE_BUDGET, GTASA_3DS_STREAMING_MEMORY_BUDGET);
    return split;
}

void PortHeapSplitSetCapsForDataSet(PortHeapSplit *split, unsigned int textureCap, unsigned int streamingCap,
                                    bool isPs2)
{
    if (!split)
        return;
    split->texture = 0;
    split->streaming = 0;
    if (split->mode == PORT_HEAP_FULL || split->mode == PORT_HEAP_REDUCED) {
        const unsigned int heapReserve =
            (isPs2 && split->mode == PORT_HEAP_FULL) ? GTASA_3DS_PS2_HEAP_RESERVE : PortHeapHeapReserve(split->heap);
        split->texture = Pool(split->linear, PortHeapLinearReserve(split->linear), textureCap);
        split->streaming = Pool(split->heap, GTASA_3DS_MAIN_STACK_SIZE + heapReserve, streamingCap);
    }
}

void PortHeapSplitSetCaps(PortHeapSplit *split, unsigned int textureCap, unsigned int streamingCap)
{
    if (!split)
        return;
    PortHeapSplitSetCapsForDataSet(split, textureCap, streamingCap, false);
}

void PortHeapSplitApplyPs2FullGrant(PortHeapSplit *split)
{
    if (!split || split->mode != PORT_HEAP_FULL)
        return;
    PortHeapSplitSetCapsForDataSet(split, GTASA_3DS_PS2_TEXTURE_BUDGET, GTASA_3DS_PS2_STREAMING_MEMORY_BUDGET, true);
}

const char *PortHeapModeName(PortHeapMode mode)
{
    switch (mode) {
    case PORT_HEAP_FULL:
        return "full";
    case PORT_HEAP_REDUCED:
        return "reduced";
    case PORT_HEAP_INSUFFICIENT:
        return "insufficient";
    default:
        return "too small";
    }
}
