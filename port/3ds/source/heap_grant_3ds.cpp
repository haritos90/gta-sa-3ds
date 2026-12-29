#include <3ds.h>
#include <3ds/allocator/mappable.h>

#include <stdio.h>
#include <string.h>

#include "ctru_abi_3ds.h"
#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "diagnostics_screen_3ds.h"
#include "early_screen_3ds.h"
#include "heap_split_3ds.h"
#include "paths_3ds.h"

// Compile-time check ensuring port sources are built with 32-bit enums.
PORT_ABI_CHECK(port_enum_view, __ARM_SIZEOF_MINIMAL_ENUM == 4);

extern "C" {
extern char *fake_heap_start;
extern char *fake_heap_end;
extern u32 __ctru_heap;
extern u32 __ctru_heap_size;
extern u32 __ctru_linear_heap;
extern u32 __ctru_linear_heap_size;
}

namespace {

struct GrantRecord {
    u32 limit;
    u32 effectiveLimit;
    u32 current;
    u32 granted;
    u32 forced;
    PortHeapSplit split;
};

GrantRecord grant;

unsigned long Kib(u32 bytes)
{
    return (unsigned long)(bytes / 1024);
}

double Mib(u32 bytes)
{
    return (double)bytes / (1024.0 * 1024.0);
}

}  // namespace

// Replaces libctru's weak split, which panics on a small grant.
extern "C" void __system_allocateHeaps(void)
{
    Handle limitHandle = 0;
    if (R_FAILED(svcGetResourceLimit(&limitHandle, CUR_PROCESS_HANDLE)))
        svcBreak(USERBREAK_PANIC);

    s64 maxCommit = 0, currentCommit = 0;
    ResourceLimitType commitName = RESLIMIT_COMMIT;
    svcGetResourceLimitLimitValues(&maxCommit, limitHandle, &commitName, 1);
    svcGetResourceLimitCurrentValues(&currentCommit, limitHandle, &commitName, 1);
    svcCloseHandle(limitHandle);

    grant.limit = (u32)maxCommit;
    grant.effectiveLimit = grant.limit;
    grant.current = (u32)currentCommit;
    u32 granted = maxCommit > currentCommit ? (u32)(maxCommit - currentCommit) : 0;
#ifdef GTASA_3DS_TEST_GRANT_BYTES
    // Test builds pretend the grant is smaller.
    if (granted > GTASA_3DS_TEST_GRANT_BYTES) {
        grant.forced = GTASA_3DS_TEST_GRANT_BYTES;
        granted = GTASA_3DS_TEST_GRANT_BYTES;
        grant.effectiveLimit = grant.current + granted;
    }
#endif
    grant.split = PortHeapSplitForGrant(granted);
    grant.granted = grant.split.granted;
    if (grant.split.mode == PORT_HEAP_TOO_SMALL)
        svcBreak(USERBREAK_PANIC);

    __ctru_heap_size = grant.split.heap;
    __ctru_linear_heap_size = grant.split.linear;
    if (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0x0, __ctru_heap_size, MEMOP_ALLOC,
                                  (MemPerm)(MEMPERM_READ | MEMPERM_WRITE))))
        svcBreak(USERBREAK_PANIC);
    if (R_FAILED(svcControlMemory(&__ctru_linear_heap, 0x0, 0x0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR,
                                  (MemPerm)(MEMPERM_READ | MEMPERM_WRITE))))
        svcBreak(USERBREAK_PANIC);

    mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
    fake_heap_start = (char *)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}

bool PortHeapGrantParseMemoryCaps(const char *text, unsigned int *texOut, unsigned int *streamOut)
{
    if (!text || !texOut || !streamOut)
        return false;
    // Reject negative signs before sscanf because %u wraps them modulo 2^32.
    if (strchr(text, '-') != NULL)
        return false;
    unsigned int texture = 0u, streaming = 0u;
    char trailing = '\0';
    if (sscanf(text, "%u %u %c", &texture, &streaming, &trailing) != 2 || texture < 1u || texture > 64u ||
        streaming < 1u || streaming > 64u) {
        return false;
    }
    *texOut = texture;
    *streamOut = streaming;
    return true;
}

namespace {

// Parse custom texture and streaming caps (1 to 64 MiB each) from the test file.
void ApplyMemoryCaps(bool isPs2)
{
    char text[128];
    unsigned int texture = 0u, streaming = 0u;
    if (PortReadMemoryCapsFile(text, sizeof(text)) < 0)
        return;
    if (!PortHeapGrantParseMemoryCaps(text, &texture, &streaming)) {
        PortDiagEvent("test switch", "memory caps ignored");
        return;
    }
    PortHeapSplitSetCapsForDataSet(&grant.split, texture * 1024u * 1024u, streaming * 1024u * 1024u, isPs2);
    char detail[96];
    snprintf(detail, sizeof(detail), "memory caps texture=%lu KiB streaming=%lu KiB", Kib(grant.split.texture),
             Kib(grant.split.streaming));
    PortDiagEvent("test switch", detail);
}

}  // namespace

void PortHeapGrantRebalancePs2Full()
{
    if (grant.split.mode != PORT_HEAP_FULL)
        return;
    PortHeapSplitApplyPs2FullGrant(&grant.split);
    ApplyMemoryCaps(true);
    PortMemorySetBudgets(grant.split.texture, grant.split.streaming);
    char detail[96];
    snprintf(detail, sizeof(detail), "ps2 detected texturePool=%lu KiB streaming=%lu KiB",
             Kib(grant.split.texture), Kib(grant.split.streaming));
    PortDiagEvent("memory budget", detail);
}

bool PortHeapGrantReport()
{
    const bool isPs2 = PortDataIsPs2();
    if (isPs2)
        PortHeapSplitApplyPs2FullGrant(&grant.split);
    ApplyMemoryCaps(isPs2);
    if (grant.split.mode == PORT_HEAP_FULL || grant.split.mode == PORT_HEAP_REDUCED)
        PortMemorySetBudgets(grant.split.texture, grant.split.streaming);
    char detail[320];
    snprintf(detail, sizeof(detail),
             "limit=%lu KiB used=%lu KiB granted=%lu KiB memtype=%lu region=%lu KiB mode=%s required=%lu KiB "
             "heap=%lu KiB linear=%lu KiB forced=%lu KiB texturePool=%lu KiB streaming=%lu KiB",
             Kib(grant.limit), Kib(grant.current), Kib(grant.granted), (unsigned long)osGetApplicationMemType(),
             Kib(osGetMemRegionSize(MEMREGION_APPLICATION)), PortHeapModeName(grant.split.mode),
             Kib(grant.split.required), Kib(__ctru_heap_size), Kib(__ctru_linear_heap_size), Kib(grant.forced),
             Kib(grant.split.texture), Kib(grant.split.streaming));
    PortDiagEvent("memory grant", detail);

    char line[128];
    snprintf(line, sizeof(line), "grant %lu of %lu KiB (%s)\nheap %lu KiB, linear %lu KiB\nmemtype %lu, region %lu KiB",
             Kib(grant.granted), Kib(grant.limit), PortHeapModeName(grant.split.mode), Kib(__ctru_heap_size),
             Kib(__ctru_linear_heap_size), (unsigned long)osGetApplicationMemType(),
             Kib(osGetMemRegionSize(MEMREGION_APPLICATION)));
    PortDiagScreenGrant(line);
    return grant.split.mode == PORT_HEAP_FULL || grant.split.mode == PORT_HEAP_REDUCED;
}

void PortHeapGrantHalt()
{
    char granted[64], required[64];
    snprintf(granted, sizeof(granted), "Granted:  %.1f MiB (%lu KiB)", Mib(grant.granted), Kib(grant.granted));
    snprintf(required, sizeof(required), "Required: %.1f MiB (%lu KiB)", Mib(grant.split.required),
             Kib(grant.split.required));
    const char *lines[] = {
        "Not enough application memory was granted to start GTA San Andreas.",
        "",
        granted,
        required,
        "",
        "Install the .cia build, or launch via an extended-memory title.",
    };
#ifdef GTASA_3DS_TEST_GRANT_BYTES
    const uint64_t timeoutMs = 8000;
#else
    const uint64_t timeoutMs = 0;
#endif
    PortDiagEvent("memory grant halt", "waiting for a button");
    PortEarlyErrorScreen("Not Enough Memory", lines, (int)(sizeof(lines) / sizeof(lines[0])),
                         "Press any button to exit.", timeoutMs);
    PortDiagEvent("memory grant halt", "button pressed");
    gfxExit();
}

unsigned int PortHeapGrantLimitBytes()
{
    return (unsigned int)grant.effectiveLimit;
}

unsigned int PortHeapGrantLimitMib()
{
    return (unsigned int)((grant.effectiveLimit + (512u * 1024u)) / (1024u * 1024u));
}

unsigned int PortHeapGrantGrantedKib()
{
    return (unsigned int)(grant.granted / 1024u);
}

unsigned int PortHeapGrantHeapKib()
{
    return (unsigned int)(grant.split.heap / 1024u);
}

unsigned int PortHeapGrantLinearKib()
{
    return (unsigned int)(grant.split.linear / 1024u);
}

PortHeapMode PortHeapGrantMode()
{
    return grant.split.mode;
}
