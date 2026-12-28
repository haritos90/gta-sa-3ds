#ifndef GTASA_3DS_TESTS_TEXCACHE_FAULTS_H
#define GTASA_3DS_TESTS_TEXCACHE_FAULTS_H

// Included ahead of the cache generator, so that a test can fail its reads and allocations:
// - the system headers come first, because <cstdio> and <cstdlib> remove macros of these names
#include <cstdio>
#include <cstdlib>
#include <stdio.h>
#include <stdlib.h>

// Asked before each call; true makes it fail
extern bool (*texCacheReadFault)(size_t bytes);
extern bool (*texCacheMemoryFault)(size_t bytes);

size_t TexCacheTestRead(void *data, size_t size, size_t count, FILE *file);
void *TexCacheTestMalloc(size_t bytes);
void *TexCacheTestCalloc(size_t count, size_t size);
void *TexCacheTestRealloc(void *memory, size_t bytes);

#ifdef TEXCACHE_FAULTS_REPLACE
#define fread TexCacheTestRead
#define malloc TexCacheTestMalloc
#define calloc TexCacheTestCalloc
#define realloc TexCacheTestRealloc
#endif

#endif
