#include "texcache_faults.h"

#undef fread
#undef malloc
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

void *TexCacheTestRealloc(void *memory, size_t bytes)
{
    return texCacheMemoryFault && texCacheMemoryFault(bytes) ? NULL : realloc(memory, bytes);
}
