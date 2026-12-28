// Host unit tests for bounded save-slot metadata caching, LRU eviction, and invalidation
#include "save_slot_cache_3ds.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static void CheckHitAndMissByStat()
{
    PortSaveSlotCache cache;
    PortSaveSlotCacheInit(&cache);

    CHECK(sizeof(cache) <= 32768u);
    CHECK(!PortSaveSlotCacheMatches(&cache, 0, true, 202752ULL, 1700000000LL));

    unsigned short saveTime[PORT_SAVE_SLOT_SAVE_TIME_WORDS] = {2026, 12, 6, 12, 10, 15, 30, 0};
    PortSaveSlotCacheStore(&cache, 0, true, 202752ULL, 1700000000LL, 0, "Big Smoke", "", saveTime, true, false);

    // Matching file existence, size, and mtime produces a header-only cache hit.
    CHECK(PortSaveSlotCacheMatches(&cache, 0, true, 202752ULL, 1700000000LL));

    int slotState = -1;
    char slotName[PORT_SAVE_SLOT_MAX_NAME_LEN];
    char slotDate[PORT_SAVE_SLOT_MAX_DATE_LEN];
    unsigned short outTime[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
    bool headerValid = false;
    bool checked = true;
    memset(slotName, 0x5A, sizeof(slotName));
    memset(slotDate, 0x5A, sizeof(slotDate));
    memset(outTime, 0x5A, sizeof(outTime));
    CHECK(PortSaveSlotCacheLoad(&cache, 0, &slotState, slotName, sizeof(slotName), slotDate, sizeof(slotDate), outTime,
                                &headerValid, &checked));
    CHECK(slotState == 0);
    CHECK(headerValid);
    CHECK(!checked);
    CHECK(strcmp(slotName, "Big Smoke") == 0);
    CHECK(strcmp(slotDate, "") == 0);
    CHECK(memcmp(outTime, saveTime, sizeof(saveTime)) == 0);

    // Upgrading an existing slot entry to checked updates it in place.
    PortSaveSlotCacheStore(&cache, 0, true, 202752ULL, 1700000000LL, 0, "Big Smoke", "12 Dec 2026 10:15:30", saveTime,
                           true, true);
    CHECK(PortSaveSlotCacheLoad(&cache, 0, &slotState, slotName, sizeof(slotName), slotDate, sizeof(slotDate), outTime,
                                &headerValid, &checked));
    CHECK(headerValid);
    CHECK(checked);
    CHECK(strcmp(slotDate, "12 Dec 2026 10:15:30") == 0);

    // Changed file size or mtime or missing file triggers a cache miss.
    CHECK(!PortSaveSlotCacheMatches(&cache, 0, true, 202753ULL, 1700000000LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 0, true, 202752ULL, 1700000001LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 0, false, 202752ULL, 1700000000LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 1, true, 202752ULL, 1700000000LL));
}

static void CheckArbitrarySlotsAndInvalidation()
{
    PortSaveSlotCache cache;
    PortSaveSlotCacheInit(&cache);

    PortSaveSlotCacheStore(&cache, 2, true, 198656ULL, 1700000100LL, 0, "Sweet & Kendl", "13 Dec 2026 09:00:00", NULL,
                           true, true);
    PortSaveSlotCacheStore(&cache, 8, true, 198656ULL, 1700000200LL, 0, "Slot Nine", "13 Dec 2026 09:05:00", NULL, true,
                           true);
    PortSaveSlotCacheStore(&cache, 14, true, 198656ULL, 1700000300LL, 0, "Slot Fifteen", "13 Dec 2026 09:10:00", NULL,
                           true, true);
    PortSaveSlotCacheStore(&cache, 999, true, 198656ULL, 1700000400LL, 0, "Slot Thousand", "13 Dec 2026 09:15:00",
                           NULL, true, true);

    CHECK(PortSaveSlotCacheMatches(&cache, 2, true, 198656ULL, 1700000100LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 8, true, 198656ULL, 1700000200LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 14, true, 198656ULL, 1700000300LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 999, true, 198656ULL, 1700000400LL));

    // Invalidating one high slot leaves other cached slots intact.
    PortSaveSlotCacheInvalidate(&cache, 14);
    CHECK(!PortSaveSlotCacheMatches(&cache, 14, true, 198656ULL, 1700000300LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 8, true, 198656ULL, 1700000200LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 999, true, 198656ULL, 1700000400LL));

    // Invalidating all clears every remaining valid cache entry.
    PortSaveSlotCacheInvalidateAll(&cache);
    CHECK(!PortSaveSlotCacheMatches(&cache, 2, true, 198656ULL, 1700000100LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 8, true, 198656ULL, 1700000200LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 999, true, 198656ULL, 1700000400LL));
}

static void CheckLruEviction()
{
    PortSaveSlotCache cache;
    PortSaveSlotCacheInit(&cache);

    for (int slot = 0; slot < PORT_SAVE_SLOT_CACHE_CAPACITY; slot++)
    {
        char name[32];
        snprintf(name, sizeof(name), "Save %d", slot);
        PortSaveSlotCacheStore(&cache, slot, true, 200000ULL + (unsigned long long)slot, 1700000000LL + slot, 0, name,
                               "14 Dec 2026 12:00:00", NULL, true, true);
    }

    // Touch slot 0 so slot 1 becomes the least-recently-used entry.
    CHECK(PortSaveSlotCacheMatches(&cache, 0, true, 200000ULL, 1700000000LL));

    // Inserting one more slot evicts slot 1 while keeping slot 0 and slots 2..63.
    PortSaveSlotCacheStore(&cache, 100, true, 300000ULL, 1700001000LL, 0, "Save 100", "14 Dec 2026 12:05:00", NULL,
                           true, true);
    CHECK(PortSaveSlotCacheMatches(&cache, 0, true, 200000ULL, 1700000000LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 1, true, 200001ULL, 1700000001LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 2, true, 200002ULL, 1700000002LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 100, true, 300000ULL, 1700001000LL));

    // Invalidating an entry frees its table slot so the next insert evicts nothing else.
    PortSaveSlotCacheInvalidate(&cache, 2);
    PortSaveSlotCacheStore(&cache, 101, true, 300001ULL, 1700001001LL, 0, "Save 101", "14 Dec 2026 12:06:00", NULL,
                           true, true);
    CHECK(PortSaveSlotCacheMatches(&cache, 0, true, 200000ULL, 1700000000LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 3, true, 200003ULL, 1700000003LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 101, true, 300001ULL, 1700001001LL));

    // Flooding with 200 entries retains the most recently inserted 64 slots.
    PortSaveSlotCacheInit(&cache);
    for (int slot = 0; slot < 200; slot++)
    {
        PortSaveSlotCacheStore(&cache, slot, true, 1000ULL + (unsigned long long)slot, 5000LL + slot, 0, "Flood", "",
                               NULL, true, false);
    }
    int retained = 0;
    for (int slot = 0; slot < 200; slot++)
    {
        if (PortSaveSlotCacheMatches(&cache, slot, true, 1000ULL + (unsigned long long)slot, 5000LL + slot))
            retained++;
    }
    CHECK(retained == PORT_SAVE_SLOT_CACHE_CAPACITY);
    CHECK(!PortSaveSlotCacheMatches(&cache, 0, true, 1000ULL, 5000LL));
    CHECK(PortSaveSlotCacheMatches(&cache, 199, true, 1199ULL, 5199LL));
}

static void CheckBoundsAndBufferClamping()
{
    PortSaveSlotCache cache;
    PortSaveSlotCacheInit(&cache);

    // Negative slots and null cache pointers never crash or read memory.
    PortSaveSlotCacheInit(NULL);
    PortSaveSlotCacheInvalidate(NULL, 0);
    PortSaveSlotCacheInvalidate(&cache, -1);
    PortSaveSlotCacheInvalidate(&cache, 5000);
    PortSaveSlotCacheInvalidateAll(NULL);
    PortSaveSlotCacheStore(NULL, 0, true, 10ULL, 20LL, 0, "A", "B", NULL, true, true);
    PortSaveSlotCacheStore(&cache, -1, true, 10ULL, 20LL, 0, "A", "B", NULL, true, true);
    CHECK(!PortSaveSlotCacheMatches(NULL, 0, true, 10ULL, 20LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, -1, true, 10ULL, 20LL));

    int slotState = -1;
    char smallName[8];
    char smallDate[8];
    CHECK(!PortSaveSlotCacheLoad(NULL, 0, &slotState, smallName, sizeof(smallName), smallDate, sizeof(smallDate), NULL,
                                 NULL, NULL));
    CHECK(!PortSaveSlotCacheLoad(&cache, -1, &slotState, smallName, sizeof(smallName), smallDate, sizeof(smallDate),
                                 NULL, NULL, NULL));

    // Oversized inputs and short caller buffers remain NUL-terminated without overflow.
    char longName[PORT_SAVE_SLOT_MAX_NAME_LEN + 32];
    char longDate[PORT_SAVE_SLOT_MAX_DATE_LEN + 32];
    memset(longName, 'N', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';
    memset(longDate, 'D', sizeof(longDate) - 1);
    longDate[sizeof(longDate) - 1] = '\0';

    PortSaveSlotCacheStore(&cache, 25, true, 4096ULL, 99LL, 2, longName, longDate, NULL, true, true);
    CHECK(PortSaveSlotCacheMatches(&cache, 25, true, 4096ULL, 99LL));
    CHECK(PortSaveSlotCacheLoad(&cache, 25, &slotState, smallName, sizeof(smallName), smallDate, sizeof(smallDate), NULL,
                                NULL, NULL));
    CHECK(slotState == 2);
    CHECK(strcmp(smallName, "NNNNNNN") == 0);
    CHECK(strcmp(smallDate, "DDDDDDD") == 0);

    // Missing-slot entry matches only when queried with exists set to false.
    PortSaveSlotCacheStore(&cache, 3, false, 999ULL, 888LL, 1, NULL, NULL, NULL, false, false);
    CHECK(PortSaveSlotCacheMatches(&cache, 3, false, 0ULL, 0LL));
    CHECK(!PortSaveSlotCacheMatches(&cache, 3, true, 0ULL, 0LL));
}

int main()
{
    CheckHitAndMissByStat();
    CheckArbitrarySlotsAndInvalidation();
    CheckLruEviction();
    CheckBoundsAndBufferClamping();
    return failures != 0 ? 1 : 0;
}
