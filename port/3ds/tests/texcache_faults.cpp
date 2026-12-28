#include "texcache_faults.h"

#undef fread
#undef malloc
#undef calloc
#undef realloc

bool (*texCacheReadFault)(size_t bytes);
bool (*texCacheMemoryFault)(size_t bytes);

size_t TexCacheTestRead(void *data, size_t size, size_t count, FILE *file)
{
    return texCacheReadFault && texCacheReadFault(size * count) ? 0 : fread(data, size, count, file);
}

void *TexCacheTestMalloc(size_t bytes)
{
    return texCacheMemoryFault && texCacheMemoryFault(bytes) ? NULL : malloc(bytes);
}

void *TexCacheTestCalloc(size_t count, size_t size)
{
    return texCacheMemoryFault && texCacheMemoryFault(count * size) ? NULL : calloc(count, size);
}

void *TexCacheTestRealloc(void *memory, size_t bytes)
{
    return texCacheMemoryFault && texCacheMemoryFault(bytes) ? NULL : realloc(memory, bytes);
}
