#ifndef GTASA_3DS_SAVE_SLOT_CACHE_H
#define GTASA_3DS_SAVE_SLOT_CACHE_H

#include <stddef.h>
#include <string.h>

enum {
    PORT_SAVE_SLOT_CACHE_CAPACITY = 64,
    PORT_SAVE_SLOT_MAX_NAME_LEN = 260,
    PORT_SAVE_SLOT_MAX_DATE_LEN = 70,
    PORT_SAVE_SLOT_SAVE_TIME_WORDS = 8
};

// Cached metadata and display fields for a single save slot file.
struct PortSaveSlotCacheEntry {
    unsigned long long sizeBytes;
    long long mtimeSec;
    mutable unsigned long long lastUsed;
    int slot;
    int slotState;
    unsigned short saveTime[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
    char name[PORT_SAVE_SLOT_MAX_NAME_LEN];
    char date[PORT_SAVE_SLOT_MAX_DATE_LEN];
    bool valid;
    bool exists;
    bool headerValid;
    bool checked;
};

// Fixed-capacity LRU cache of save slot metadata keyed by arbitrary slot index.
struct PortSaveSlotCache {
    mutable unsigned long long accessSeq;
    PortSaveSlotCacheEntry entries[PORT_SAVE_SLOT_CACHE_CAPACITY];
};

// Copies a bounded C string into dst and guarantees NUL termination.
inline void PortSaveSlotCacheCopyIn(char *dst, size_t dstCap, const char *src)
{
    if (!dst || dstCap == 0)
        return;
    size_t len = 0;
    if (src)
    {
        while (len + 1 < dstCap && src[len] != '\0')
            len++;
        if (len > 0)
            memcpy(dst, src, len);
    }
    dst[len] = '\0';
}

// Copies a bounded cached string into a caller buffer and guarantees NUL termination.
inline void PortSaveSlotCacheCopyOut(char *dst, size_t dstCap, const char *src, size_t srcCap)
{
    if (!dst || dstCap == 0)
        return;
    size_t copyBytes = dstCap < srcCap ? dstCap : srcCap;
    memcpy(dst, src, copyBytes);
    dst[copyBytes - 1] = '\0';
}

// Returns the table index holding slot, or -1 if no valid entry matches.
inline int PortSaveSlotCacheFindIndex(const PortSaveSlotCache *cache, int slot)
{
    if (!cache || slot < 0)
        return -1;
    for (int i = 0; i < PORT_SAVE_SLOT_CACHE_CAPACITY; i++)
    {
        if (cache->entries[i].valid && cache->entries[i].slot == slot)
            return i;
    }
    return -1;
}

// Picks an unused entry or the least-recently-used entry for insertion.
inline int PortSaveSlotCacheSelectVictim(const PortSaveSlotCache *cache)
{
    int victim = 0;
    unsigned long long oldest = 0;
    bool haveOldest = false;
    for (int i = 0; i < PORT_SAVE_SLOT_CACHE_CAPACITY; i++)
    {
        if (!cache->entries[i].valid)
            return i;
        if (!haveOldest || cache->entries[i].lastUsed < oldest)
        {
            oldest = cache->entries[i].lastUsed;
            victim = i;
            haveOldest = true;
        }
    }
    return victim;
}

// Clears all cached save slot entries to an unpopulated state.
inline void PortSaveSlotCacheInit(PortSaveSlotCache *cache)
{
    if (!cache)
        return;
    memset(cache, 0, sizeof(*cache));
}

// Invalidates the entry matching slot while ignoring missing or negative indices.
inline void PortSaveSlotCacheInvalidate(PortSaveSlotCache *cache, int slot)
{
    int idx = PortSaveSlotCacheFindIndex(cache, slot);
    if (idx < 0)
        return;
    memset(&cache->entries[idx], 0, sizeof(cache->entries[idx]));
}

// Invalidates every cached save slot entry.
inline void PortSaveSlotCacheInvalidateAll(PortSaveSlotCache *cache)
{
    PortSaveSlotCacheInit(cache);
}

// Returns true when cached metadata for slot matches the current file stat values.
inline bool PortSaveSlotCacheMatches(const PortSaveSlotCache *cache, int slot, bool exists,
                                     unsigned long long sizeBytes, long long mtimeSec)
{
    int idx = PortSaveSlotCacheFindIndex(cache, slot);
    if (idx < 0)
        return false;
    const PortSaveSlotCacheEntry &entry = cache->entries[idx];
    if (entry.exists != exists)
        return false;
    if (exists && (entry.sizeBytes != sizeBytes || entry.mtimeSec != mtimeSec))
        return false;
    entry.lastUsed = ++cache->accessSeq;
    return true;
}

// Stores bounded slot metadata, display fields, raw save time, and validity flags.
inline void PortSaveSlotCacheStore(PortSaveSlotCache *cache, int slot, bool exists, unsigned long long sizeBytes,
                                   long long mtimeSec, int slotState, const char *slotName, const char *slotDate,
                                   const unsigned short saveTime[PORT_SAVE_SLOT_SAVE_TIME_WORDS], bool headerValid,
                                   bool checked)
{
    if (!cache || slot < 0)
        return;
    int idx = PortSaveSlotCacheFindIndex(cache, slot);
    if (idx < 0)
        idx = PortSaveSlotCacheSelectVictim(cache);
    PortSaveSlotCacheEntry &entry = cache->entries[idx];
    memset(&entry, 0, sizeof(entry));
    entry.slot = slot;
    entry.valid = true;
    entry.exists = exists;
    entry.headerValid = headerValid;
    entry.checked = checked;
    entry.sizeBytes = exists ? sizeBytes : 0;
    entry.mtimeSec = exists ? mtimeSec : 0;
    entry.slotState = slotState;
    entry.lastUsed = ++cache->accessSeq;
    if (saveTime)
        memcpy(entry.saveTime, saveTime, sizeof(entry.saveTime));
    PortSaveSlotCacheCopyIn(entry.name, PORT_SAVE_SLOT_MAX_NAME_LEN, slotName);
    PortSaveSlotCacheCopyIn(entry.date, PORT_SAVE_SLOT_MAX_DATE_LEN, slotDate);
}

// Copies cached slot fields into non-null caller outputs when slot is present.
inline bool PortSaveSlotCacheLoad(const PortSaveSlotCache *cache, int slot, int *slotState, char *slotName,
                                  size_t slotNameCap, char *slotDate, size_t slotDateCap,
                                  unsigned short saveTimeOut[PORT_SAVE_SLOT_SAVE_TIME_WORDS], bool *headerValidOut,
                                  bool *checkedOut)
{
    int idx = PortSaveSlotCacheFindIndex(cache, slot);
    if (idx < 0)
        return false;
    const PortSaveSlotCacheEntry &entry = cache->entries[idx];
    entry.lastUsed = ++cache->accessSeq;
    if (slotState)
        *slotState = entry.slotState;
    PortSaveSlotCacheCopyOut(slotName, slotNameCap, entry.name, (size_t)PORT_SAVE_SLOT_MAX_NAME_LEN);
    PortSaveSlotCacheCopyOut(slotDate, slotDateCap, entry.date, (size_t)PORT_SAVE_SLOT_MAX_DATE_LEN);
    if (saveTimeOut)
        memcpy(saveTimeOut, entry.saveTime, sizeof(entry.saveTime));
    if (headerValidOut)
        *headerValidOut = entry.headerValid;
    if (checkedOut)
        *checkedOut = entry.checked;
    return true;
}

#endif
